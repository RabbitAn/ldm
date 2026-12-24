#include "hlsrunner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include <openssl/evp.h>

namespace {

constexpr int kMaxPartRetries = 5;
constexpr int kMaxKeyRetries = 3;
constexpr int kRetryDelayMs = 1000;
constexpr qint64 kMergeBufferSize = 1024 * 1024;

// 将媒体序号编码为 16 字节大端 IV
QByteArray bigEndian16(qint64 seq)
{
    QByteArray iv(16, '\0');
    quint64 v = static_cast<quint64>(seq);
    for (int i = 0; i < 8; ++i) {
        iv[15 - i] = static_cast<char>(v & 0xff);
        v >>= 8;
    }
    return iv;
}

// 解析形如 METHOD=AES-128,URI="key.bin",IV=0x... 的属性列表（逗号分隔，值可带引号）
void parseAttrs(const QString& s, QHash<QString, QString>& out)
{
    QStringList items;
    QString cur;
    bool inQuote = false;
    for (const QChar ch : s) {
        if (ch == QLatin1Char('"')) {
            inQuote = !inQuote;
            cur.append(ch);
        } else if (ch == QLatin1Char(',') && !inQuote) {
            items.append(cur);
            cur.clear();
        } else {
            cur.append(ch);
        }
    }
    if (!cur.isEmpty())
        items.append(cur);
    for (const QString& item : items) {
        const int eq = item.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString name = item.left(eq).trimmed().toUpper();
        QString val = item.mid(eq + 1).trimmed();
        if (val.size() >= 2 && val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"')))
            val = val.mid(1, val.size() - 2);
        out.insert(name, val);
    }
}

// 解析 "n[@o]"
bool parseByteRange(const QString& s, qint64& len, bool& hasOff, qint64& off)
{
    const QString t = s.trimmed();
    const int at = t.indexOf(QLatin1Char('@'));
    bool ok = false;
    if (at >= 0) {
        len = t.left(at).trimmed().toLongLong(&ok);
        if (!ok || len <= 0)
            return false;
        off = t.mid(at + 1).trimmed().toLongLong(&ok);
        if (!ok || off < 0)
            return false;
        hasOff = true;
    } else {
        len = t.toLongLong(&ok);
        if (!ok || len <= 0)
            return false;
        off = 0;
        hasOff = false;
    }
    return true;
}

QByteArray parseIvHex(const QString& s)
{
    QString h = s.trimmed();
    if (h.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
        h = h.mid(2);
    while (h.size() < 32)
        h.prepend(QLatin1Char('0'));
    if (h.size() > 32)
        h = h.right(32);
    const QByteArray b = QByteArray::fromHex(h.toLatin1());
    return b.size() == 16 ? b : QByteArray();
}

// 从主播放列表中选择 BANDWIDTH 最大的变体 URI
bool pickBestVariant(const QString& text, QString& bestUri)
{
    qint64 bestBw = -1;
    bool pending = false;
    qint64 pendingBw = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QLatin1String("#EXT-X-STREAM-INF:"))) {
            QHash<QString, QString> attrs;
            parseAttrs(line.mid(line.indexOf(QLatin1Char(':')) + 1), attrs);
            bool ok = false;
            const qint64 bw = attrs.value(QStringLiteral("BANDWIDTH")).toLongLong(&ok);
            pending = true;
            pendingBw = ok ? bw : 0;
            continue;
        }
        if (line.startsWith(QLatin1Char('#')))
            continue;
        if (pending) {
            if (pendingBw > bestBw) {
                bestBw = pendingBw;
                bestUri = line;
            }
            pending = false;
        }
    }
    return !bestUri.isEmpty();
}

} // namespace

HlsRunner::HlsRunner(const HlsConfig& cfg, QObject* parent)
    : QObject(parent), m_cfg(cfg)
{
}

void HlsRunner::requestAbort()
{
    m_abort.store(true);
}

void HlsRunner::setupNam()
{
    m_nam = new QNetworkAccessManager(this);
    m_nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    if (m_cfg.proxyType == 1 || m_cfg.proxyType == 2) {
        QNetworkProxy proxy;
        proxy.setType(m_cfg.proxyType == 1 ? QNetworkProxy::HttpProxy
                                           : QNetworkProxy::Socks5Proxy);
        proxy.setHostName(m_cfg.proxyHost);
        proxy.setPort(static_cast<quint16>(m_cfg.proxyPort));
        if (!m_cfg.proxyUser.isEmpty()) {
            proxy.setUser(m_cfg.proxyUser);
            proxy.setPassword(m_cfg.proxyPassword);
        }
        m_nam->setProxy(proxy);
    }
}

void HlsRunner::applyHeaders(QNetworkRequest& req) const
{
    bool hasAccept = false;
    for (const auto& h : m_cfg.headers) {
        const QString name = h.first;
        if (name.compare(QLatin1String("Content-Length"), Qt::CaseInsensitive) == 0)
            continue;
        if (name.compare(QLatin1String("Range"), Qt::CaseInsensitive) == 0)
            continue;
        // QNetworkAccessManager 不会自动解压，浏览器扩展转发的压缩编码会使播放列表/分片损坏
        if (name.compare(QLatin1String("Accept-Encoding"), Qt::CaseInsensitive) == 0)
            continue;
        if (name.compare(QLatin1String("Accept"), Qt::CaseInsensitive) == 0)
            hasAccept = true;
        req.setRawHeader(name.toUtf8(), h.second.toUtf8());
    }
    if (!hasAccept)
        req.setRawHeader("Accept", "*/*");
    req.setRawHeader("Accept-Encoding", "identity");
}

void HlsRunner::finishOnce(bool ok, const QString& err)
{
    if (m_finished)
        return;
    m_finished = true;
    emit finished(ok, err);
}

QString HlsRunner::segName(int index) const
{
    if (index >= 0 && index < m_parts.size() && m_parts.at(index).init)
        return QStringLiteral("init");
    return QStringLiteral("seg-%1").arg(index, 5, 10, QChar('0'));
}

QString HlsRunner::segPath(int index) const
{
    return m_cfg.partsDir + QLatin1Char('/') + segName(index);
}

void HlsRunner::start()
{
    if (m_abort.load()) {
        finishOnce(false, QStringLiteral("aborted"));
        return;
    }
    setupNam();

    if (!m_cfg.existingParts.isEmpty()) {
        // 续传：跳过播放列表解析
        m_parts = m_cfg.existingParts;
        m_fmp4 = m_cfg.existingFmp4;
        emit playlistReady(true, m_parts, m_fmp4, QString(), QString());
        beginDownload();
        return;
    }

    fetchPlaylist(m_cfg.url, 1);
}

void HlsRunner::fetchPlaylist(const QString& url, int stage)
{
    const QUrl u(url);
    if (!u.isValid() || u.scheme().isEmpty()) {
        finishOnce(false, QStringLiteral("无效的播放列表 URL"));
        return;
    }
    m_playlistUrl = u.toString();
    m_playlistStage = stage;

    QNetworkRequest req(u);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(10);
    applyHeaders(req);

    QNetworkReply* reply = m_nam->get(req);
    m_playlistReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onPlaylistFinished(reply);
    });
}

void HlsRunner::onPlaylistFinished(QNetworkReply* reply)
{
    if (reply != m_playlistReply) {
        reply->deleteLater();
        return;
    }
    m_playlistReply = nullptr;
    reply->deleteLater();

    if (m_abort.load()) {
        finishOnce(false, QStringLiteral("aborted"));
        return;
    }
    if (m_finished)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
        QString err;
        if (status >= 400) {
            const QString reason =
                reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
            err = QStringLiteral("HTTP %1 %2").arg(status).arg(reason).trimmed();
        } else if (reply->error() != QNetworkReply::NoError) {
            err = reply->errorString();
        } else {
            err = QStringLiteral("HTTP %1").arg(status);
        }
        finishOnce(false, err);
        return;
    }

    QString text = QString::fromUtf8(reply->readAll());
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);

    if (m_playlistStage == 1 && text.contains(QLatin1String("#EXT-X-STREAM-INF"))) {
        // 主播放列表：选择码率最高的变体
        QString variant;
        if (!pickBestVariant(text, variant)) {
            finishOnce(false, QStringLiteral("无法从主播放列表选择变体"));
            return;
        }
        const QString next = QUrl(m_playlistUrl).resolved(QUrl(variant)).toString();
        fetchPlaylist(next, 2);
        return;
    }

    QList<HlsPart> parts;
    bool fmp4 = false;
    QString err;
    if (!parseMediaPlaylist(text, m_playlistUrl, parts, fmp4, err)) {
        finishOnce(false, err.isEmpty() ? QStringLiteral("播放列表解析失败") : err);
        return;
    }

    m_parts = parts;
    m_fmp4 = fmp4;
    const QString baseName = suggestBaseName();
    emit playlistReady(true, m_parts, m_fmp4, baseName, QString());
    beginDownload();
}

bool HlsRunner::parseMediaPlaylist(const QString& text, const QString& playlistUrl,
                                   QList<HlsPart>& parts, bool& fmp4, QString& err) const
{
    QString cleaned = text;
    if (cleaned.startsWith(QChar(0xFEFF)))
        cleaned.remove(0, 1);
    const QUrl base(playlistUrl);

    QString keyUri;
    QByteArray keyIv;
    bool hasPendingRange = false;
    bool pendingHasOffset = false;
    qint64 pendingLen = 0;
    qint64 pendingOffset = 0;
    qint64 prevRangeEnd = -1;
    qint64 mediaSeq = 0;
    qint64 mediaIndex = 0;
    QList<HlsPart> initParts;
    QList<HlsPart> mediaParts;

    const QStringList lines = cleaned.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        line = line.trimmed();
        if (line.isEmpty())
            continue;

        if (line.startsWith(QLatin1String("#EXT-X-KEY:"))) {
            QHash<QString, QString> attrs;
            parseAttrs(line.mid(line.indexOf(QLatin1Char(':')) + 1), attrs);
            const QString method = attrs.value(QStringLiteral("METHOD")).toUpper();
            if (method == QLatin1String("NONE")) {
                keyUri.clear();
                keyIv.clear();
            } else if (method == QLatin1String("AES-128")) {
                const QString uri = attrs.value(QStringLiteral("URI"));
                keyUri = uri.isEmpty() ? QString() : base.resolved(QUrl(uri)).toString();
                const QString ivStr = attrs.value(QStringLiteral("IV"));
                keyIv = ivStr.isEmpty() ? QByteArray() : parseIvHex(ivStr);
            } else {
                keyUri.clear();
                keyIv.clear();
            }
            continue;
        }
        if (line.startsWith(QLatin1String("#EXT-X-MAP:"))) {
            QHash<QString, QString> attrs;
            parseAttrs(line.mid(line.indexOf(QLatin1Char(':')) + 1), attrs);
            const QString uri = attrs.value(QStringLiteral("URI"));
            if (!uri.isEmpty()) {
                HlsPart p;
                p.init = true;
                p.url = base.resolved(QUrl(uri)).toString();
                p.keyUri = keyUri;
                p.iv = keyIv;
                p.seq = 0;
                const QString br = attrs.value(QStringLiteral("BYTERANGE"));
                if (!br.isEmpty()) {
                    qint64 len = 0;
                    qint64 off = 0;
                    bool hasOff = false;
                    if (parseByteRange(br, len, hasOff, off)) {
                        p.rangeStart = hasOff ? off : 0;
                        p.rangeEnd = p.rangeStart + len - 1;
                    }
                }
                initParts.append(p);
            }
            continue;
        }
        if (line.startsWith(QLatin1String("#EXT-X-BYTERANGE:"))) {
            const QString v = line.mid(line.indexOf(QLatin1Char(':')) + 1);
            if (parseByteRange(v, pendingLen, pendingHasOffset, pendingOffset))
                hasPendingRange = true;
            continue;
        }
        if (line.startsWith(QLatin1String("#EXT-X-MEDIA-SEQUENCE:"))) {
            bool ok = false;
            const qint64 v = line.mid(line.indexOf(QLatin1Char(':')) + 1).trimmed().toLongLong(&ok);
            mediaSeq = ok ? v : 0;
            continue;
        }
        if (line.startsWith(QLatin1Char('#')))
            continue;

        HlsPart p;
        p.url = base.resolved(QUrl(line)).toString();
        p.keyUri = keyUri;
        p.iv = keyIv;
        p.seq = mediaSeq + mediaIndex;
        if (hasPendingRange) {
            const qint64 start = pendingHasOffset ? pendingOffset
                                                  : (prevRangeEnd >= 0 ? prevRangeEnd + 1 : 0);
            p.rangeStart = start;
            p.rangeEnd = start + pendingLen - 1;
            prevRangeEnd = p.rangeEnd;
            hasPendingRange = false;
        }
        mediaParts.append(p);
        ++mediaIndex;
    }

    parts = initParts + mediaParts;
    fmp4 = !initParts.isEmpty();
    if (parts.isEmpty()) {
        err = QStringLiteral("播放列表中没有分片");
        return false;
    }
    return true;
}

QString HlsRunner::suggestBaseName() const
{
    QString name = QFileInfo(QUrl(m_cfg.url).path()).fileName();
    if (name.endsWith(QLatin1String(".m3u8"), Qt::CaseInsensitive))
        name.chop(5);

    static const QSet<QString> generic = {
        QStringLiteral("master"), QStringLiteral("index"), QStringLiteral("playlist"),
        QStringLiteral("chunklist"), QStringLiteral("manifest"), QStringLiteral("video")
    };
    if (name.isEmpty() || generic.contains(name.toLower())) {
        QString desc;
        for (const QChar ch : m_cfg.description) {
            if (ch == QLatin1Char('/') || ch == QLatin1Char('\\'))
                continue;
            if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
                continue;
            desc.append(ch);
        }
        name = desc.trimmed();
        if (name.isEmpty())
            name = QStringLiteral("video");
    }
    return name;
}

void HlsRunner::beginDownload()
{
    if (m_abort.load()) {
        finishOnce(false, QStringLiteral("aborted"));
        return;
    }
    QDir().mkpath(m_cfg.partsDir);
    m_completed.clear();
    m_active.clear();
    m_pending.clear();
    for (int i = 0; i < m_parts.size(); ++i) {
        if (QFileInfo::exists(segPath(i) + QStringLiteral(".done")))
            m_completed.insert(i);
        else
            m_pending.append(i);
    }
    if (m_pending.isEmpty()) {
        merge();
        return;
    }
    launchNext();
}

void HlsRunner::launchNext()
{
    if (m_finished || m_abort.load())
        return;
    const int maxC = qMax(1, m_cfg.maxConcurrency);
    while (m_active.size() < maxC && !m_pending.isEmpty()) {
        const int idx = m_pending.takeFirst();
        startPart(idx);
    }
}

void HlsRunner::startPart(int index)
{
    if (m_finished || m_abort.load())
        return;
    if (index < 0 || index >= m_parts.size())
        return;

    const HlsPart& part = m_parts.at(index);
    const QUrl url(part.url);
    if (!url.isValid() || url.scheme().isEmpty()) {
        handlePartFailure(index, QStringLiteral("无效的分片 URL"));
        return;
    }

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(10);
    applyHeaders(req);
    if (part.rangeStart >= 0) {
        QByteArray range = "bytes=" + QByteArray::number(part.rangeStart) + '-';
        if (part.rangeEnd >= 0)
            range += QByteArray::number(part.rangeEnd);
        req.setRawHeader("Range", range);
    }

    QNetworkReply* reply = m_nam->get(req);
    ActivePart ap;
    ap.index = index;
    ap.reply = reply;
    m_active.insert(index, ap);

    connect(reply, &QNetworkReply::readyRead, this, [this, index, reply]() {
        onPartReadyRead(index, reply);
    });
    connect(reply, &QNetworkReply::finished, this, [this, index, reply]() {
        onPartFinished(index, reply);
    });
}

void HlsRunner::onPartReadyRead(int index, QNetworkReply* reply)
{
    if (m_abort.load())
        return;
    auto it = m_active.find(index);
    if (it == m_active.end() || it->reply != reply)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200 && status != 206)
        return; // 重定向中间响应或错误响应，交给 finished 处理

    const QByteArray chunk = reply->readAll();
    if (chunk.isEmpty())
        return;

    if (!it->file) {
        it->file = new QFile(segPath(index));
        if (!it->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            it->error = QStringLiteral("无法打开分片文件：%1").arg(it->file->errorString());
            delete it->file;
            it->file = nullptr;
            reply->abort();
            return;
        }
    }

    const qint64 n = it->file->write(chunk);
    if (n != chunk.size()) {
        it->error = QStringLiteral("写入分片文件失败：%1").arg(it->file->errorString());
        reply->abort();
        return;
    }
    it->written += n;
    emit progress(n);

    if (m_cfg.limiter)
        m_cfg.limiter->acquire(n, &m_abort);
}

void HlsRunner::onPartFinished(int index, QNetworkReply* reply)
{
    auto it = m_active.find(index);
    if (it == m_active.end() || it->reply != reply) {
        reply->deleteLater();
        return;
    }
    ActivePart ap = *it;
    m_active.erase(it);

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
    const QNetworkReply::NetworkError netErr = reply->error();
    const QString netErrStr = reply->errorString();
    const QByteArray contentRange = reply->rawHeader("Content-Range");
    reply->disconnect(this);
    reply->deleteLater();

    if (ap.file) {
        ap.file->flush();
        ap.file->close();
        delete ap.file;
        ap.file = nullptr;
    }

    if (m_abort.load()) {
        QFile::remove(segPath(index));
        finishOnce(false, QStringLiteral("aborted"));
        return;
    }
    if (m_finished) {
        QFile::remove(segPath(index));
        return;
    }

    QString err = ap.error;
    if (err.isEmpty()) {
        if (netErr != QNetworkReply::NoError) {
            if (status >= 400)
                err = QStringLiteral("HTTP %1 %2").arg(status).arg(reason).trimmed();
            else
                err = netErrStr;
        } else if (status < 200 || status >= 300) {
            err = QStringLiteral("HTTP %1 %2").arg(status).arg(reason).trimmed();
        } else if (m_parts.at(index).rangeStart >= 0 && m_parts.at(index).rangeEnd >= m_parts.at(index).rangeStart) {
            const HlsPart& part = m_parts.at(index);
            const qint64 expected = part.rangeEnd - part.rangeStart + 1;
            // 按 Range 请求的分片必须是 206，且 Content-Range 起始偏移与请求一致，否则数据属于错误区间
            bool rangeOk = status == 206 && ap.written == expected;
            if (rangeOk && !contentRange.isEmpty()) {
                const int dash = contentRange.indexOf('-');
                rangeOk = dash > 6 && contentRange.mid(6, dash - 6).trimmed() == QByteArray::number(part.rangeStart);
            }
            if (!rangeOk) {
                if (ap.written != expected)
                    err = QStringLiteral("分片长度不符（收到 %1 / %2 字节）")
                              .arg(ap.written).arg(expected);
                else
                    err = QStringLiteral("分片 Range 响应无效（HTTP %1，Content-Range: %2）")
                              .arg(status).arg(QString::fromLatin1(contentRange), QStringLiteral("无"));
            }
        }
    }

    if (!err.isEmpty()) {
        QFile::remove(segPath(index));
        handlePartFailure(index, err);
        return;
    }

    QFile done(segPath(index) + QStringLiteral(".done"));
    if (done.open(QIODevice::WriteOnly))
        done.close();
    m_completed.insert(index);
    emit partDone(index, ap.written);

    if (m_completed.size() >= m_parts.size())
        merge();
    else
        launchNext();
}

void HlsRunner::handlePartFailure(int index, const QString& err)
{
    if (m_abort.load() || m_finished)
        return;
    int& cnt = m_retries[index];
    ++cnt;
    if (cnt <= kMaxPartRetries) {
        QTimer* timer = new QTimer(this);
        timer->setSingleShot(true);
        m_retryTimers.append(timer);
        connect(timer, &QTimer::timeout, this, [this, timer, index]() {
            m_retryTimers.removeOne(timer);
            timer->deleteLater();
            if (m_abort.load() || m_finished)
                return;
            m_pending.append(index);
            launchNext();
        });
        timer->start(kRetryDelayMs);
        launchNext(); // 让其他分片占用空闲并发槽
        return;
    }
    failAll(err);
}

void HlsRunner::failAll(const QString& err)
{
    if (m_finished)
        return;
    m_finished = true;
    for (QTimer* t : m_retryTimers) {
        t->stop();
        t->deleteLater();
    }
    m_retryTimers.clear();
    m_pending.clear();

    const QHash<int, ActivePart> active = m_active;
    m_active.clear();
    for (auto it = active.constBegin(); it != active.constEnd(); ++it) {
        const ActivePart& ap = it.value();
        if (ap.reply) {
            ap.reply->disconnect(this);
            ap.reply->abort();
            ap.reply->deleteLater();
        }
        if (ap.file) {
            ap.file->close();
            delete ap.file;
        }
        QFile::remove(segPath(it.key()));
    }
    emit finished(false, err);
}

bool HlsRunner::fetchKey(const QString& keyUri, QByteArray& keyOut)
{
    const QUrl url(keyUri);
    if (!url.isValid() || url.scheme().isEmpty())
        return false;
    for (int attempt = 0; attempt <= kMaxKeyRetries; ++attempt) {
        if (m_abort.load() || m_finished)
            return false;
        if (attempt > 0) {
            // 重试前短暂等待；每 100ms 检查一次中止标志，保证 abort() 能及时打断
            QElapsedTimer waited;
            waited.start();
            while (waited.elapsed() < kRetryDelayMs) {
                if (m_abort.load() || m_finished)
                    return false;
                QEventLoop wait;
                QTimer timer;
                timer.setSingleShot(true);
                connect(&timer, &QTimer::timeout, &wait, &QEventLoop::quit);
                timer.start(qMin<qint64>(100, kRetryDelayMs - waited.elapsed()));
                wait.exec();
            }
            if (m_abort.load() || m_finished)
                return false;
        }

        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setMaximumRedirectsAllowed(10);
        applyHeaders(req);

        QNetworkReply* reply = m_nam->get(req);
        m_keyReply = reply;

        QEventLoop loop;
        QTimer poll;
        poll.setInterval(100);
        connect(&poll, &QTimer::timeout, &loop, [this, &loop]() {
            if (m_abort.load() || m_finished)
                loop.quit();
        });
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        poll.start();
        if (!reply->isFinished())
            loop.exec();
        poll.stop();

        if (m_abort.load() || m_finished) {
            // 嵌套事件循环期间 abort() 可能已中止并安排删除该 reply，避免悬空解引用
            if (m_keyReply == reply) {
                m_keyReply = nullptr;
                reply->disconnect(this);
                reply->deleteLater();
            }
            return false;
        }
        if (m_keyReply == reply)
            m_keyReply = nullptr;
        reply->disconnect(this);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool netOk = reply->error() == QNetworkReply::NoError;
        const QByteArray data = reply->readAll();
        reply->deleteLater();
        if (netOk && status >= 200 && status < 300 && data.size() == 16) {
            keyOut = data;
            return true;
        }
    }
    return false;
}

bool HlsRunner::decryptFile(QFile& in, QFile& out, const QByteArray& key, const QByteArray& iv)
{
    if (key.size() != 16 || iv.size() != 16)
        return false;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return false;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr,
                                 reinterpret_cast<const unsigned char*>(key.constData()),
                                 reinterpret_cast<const unsigned char*>(iv.constData())) == 1;
    QByteArray inBuf;
    inBuf.resize(kMergeBufferSize);
    QByteArray outBuf;
    outBuf.resize(kMergeBufferSize + 16);
    while (ok && !in.atEnd()) {
        if (m_abort.load()) {
            ok = false;
            break;
        }
        const qint64 n = in.read(inBuf.data(), inBuf.size());
        if (n <= 0) {
            ok = false;
            break;
        }
        int outLen = 0;
        if (EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(outBuf.data()), &outLen,
                              reinterpret_cast<const unsigned char*>(inBuf.constData()),
                              static_cast<int>(n)) != 1) {
            ok = false;
            break;
        }
        if (outLen > 0 && out.write(outBuf.constData(), outLen) != outLen) {
            ok = false;
            break;
        }
    }
    int finalLen = 0;
    if (ok && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(outBuf.data()), &finalLen) != 1)
        ok = false;
    if (ok && finalLen > 0 && out.write(outBuf.constData(), finalLen) != finalLen)
        ok = false;
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

void HlsRunner::discardDonePart(int index)
{
    QFile::remove(segPath(index) + QStringLiteral(".done"));
    QFile::remove(segPath(index));
}

void HlsRunner::merge()
{
    if (m_finished)
        return;
    if (m_abort.load()) {
        finishOnce(false, QStringLiteral("aborted"));
        return;
    }

    // 合并前收集密钥：按 URI 缓存，失败重试
    for (const HlsPart& part : m_parts) {
        if (part.keyUri.isEmpty() || m_keyCache.contains(part.keyUri))
            continue;
        QByteArray key;
        if (!fetchKey(part.keyUri, key)) {
            if (m_abort.load() || m_finished) {
                finishOnce(false, QStringLiteral("aborted"));
                return;
            }
            // 密钥不可用（常见于令牌过期）：丢弃引用该密钥的分片，使重试时重新下载
            for (int i = 0; i < m_parts.size(); ++i) {
                if (m_parts.at(i).keyUri == part.keyUri)
                    discardDonePart(i);
            }
            finishOnce(false, QStringLiteral("AES 解密失败"));
            return;
        }
        m_keyCache.insert(part.keyUri, key);
    }

    QDir().mkpath(QFileInfo(m_cfg.outputPath).absolutePath());
    QFile out(m_cfg.outputPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishOnce(false, QStringLiteral("无法创建输出文件：%1").arg(out.errorString()));
        return;
    }

    QByteArray buf;
    buf.resize(kMergeBufferSize);
    for (int i = 0; i < m_parts.size(); ++i) {
        const HlsPart& part = m_parts.at(i);
        QFile in(segPath(i));
        if (!in.open(QIODevice::ReadOnly)) {
            out.close();
            finishOnce(false, QStringLiteral("无法读取分片文件：%1").arg(in.fileName()));
            return;
        }
        if (!part.keyUri.isEmpty()) {
            const QByteArray key = m_keyCache.value(part.keyUri);
            const QByteArray iv = part.iv.isEmpty() ? bigEndian16(part.seq) : part.iv;
            if (key.size() != 16 || iv.size() != 16 || !decryptFile(in, out, key, iv)) {
                in.close();
                out.close();
                if (m_abort.load()) {
                    finishOnce(false, QStringLiteral("aborted"));
                } else {
                    // 分片内容与密钥不匹配：丢弃该分片，使重试时重新下载
                    discardDonePart(i);
                    finishOnce(false, QStringLiteral("AES 解密失败"));
                }
                return;
            }
            in.close();
            continue;
        }
        while (!in.atEnd()) {
            if (m_abort.load()) {
                in.close();
                out.close();
                finishOnce(false, QStringLiteral("aborted"));
                return;
            }
            const qint64 n = in.read(buf.data(), buf.size());
            if (n < 0) {
                const QString err = in.errorString();
                in.close();
                out.close();
                finishOnce(false, QStringLiteral("读取分片失败：%1").arg(err));
                return;
            }
            if (n == 0)
                break;
            if (out.write(buf.constData(), n) != n) {
                const QString err = out.errorString();
                in.close();
                out.close();
                finishOnce(false, QStringLiteral("写入输出文件失败：%1").arg(err));
                return;
            }
        }
        in.close();
    }
    out.close();
    finishOnce(true, QString());
}

void HlsRunner::abort()
{
    abortInternal();
    finishOnce(false, QStringLiteral("aborted"));
}

void HlsRunner::abortInternal()
{
    m_abort.store(true);

    if (m_playlistReply) {
        QNetworkReply* r = m_playlistReply;
        m_playlistReply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }

    if (m_keyReply) {
        QNetworkReply* r = m_keyReply;
        m_keyReply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }

    const QHash<int, ActivePart> active = m_active;
    m_active.clear();
    for (auto it = active.constBegin(); it != active.constEnd(); ++it) {
        const ActivePart& ap = it.value();
        if (ap.reply) {
            ap.reply->disconnect(this);
            ap.reply->abort();
            ap.reply->deleteLater();
        }
        if (ap.file) {
            ap.file->close();
            delete ap.file;
        }
        QFile::remove(segPath(it.key()));
    }

    for (QTimer* t : m_retryTimers) {
        t->stop();
        t->deleteLater();
    }
    m_retryTimers.clear();
    m_pending.clear();
}
