#include "networker.h"

#include <QNetworkProxy>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

NetWorker::NetWorker(const WorkerConfig& cfg, QObject* parent)
    : QObject(parent), m_cfg(cfg)
{
}

void NetWorker::requestAbort()
{
    m_abort.store(true);
}

void NetWorker::abort()
{
    m_abort.store(true);
    if (m_reply)
        m_reply->abort();
}

void NetWorker::setupNam()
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

void NetWorker::start()
{
    setupNam();

    QUrl url(m_cfg.url);
    if (!url.isValid() || url.scheme().isEmpty()) {
        const QString err = QStringLiteral("无效的 URL");
        if (m_cfg.mode == WorkerConfig::Probe)
            emit probeDone(false, -1, false, QString(), QString(), QString(), err,
                           QByteArray(), QByteArray(), QByteArray());
        else
            emit done(false, false, err);
        return;
    }

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(10);

    bool hasAccept = false, hasEncoding = false, hasUA = false, hasAcceptLang = false;
    for (const auto& h : m_cfg.headers) {
        const QString name = h.first;
        if (name.compare(QLatin1String("Content-Length"), Qt::CaseInsensitive) == 0)
            continue; // 由 Qt 计算
        if (name.compare(QLatin1String("Range"), Qt::CaseInsensitive) == 0)
            continue; // 由下面统一设置
        if (name.compare(QLatin1String("Accept"), Qt::CaseInsensitive) == 0)
            hasAccept = true;
        if (name.compare(QLatin1String("Accept-Encoding"), Qt::CaseInsensitive) == 0)
            hasEncoding = true;
        if (name.compare(QLatin1String("User-Agent"), Qt::CaseInsensitive) == 0)
            hasUA = true;
        if (name.compare(QLatin1String("Accept-Language"), Qt::CaseInsensitive) == 0)
            hasAcceptLang = true;
        req.setRawHeader(name.toUtf8(), h.second.toUtf8());
    }
    if (!hasAccept)
        req.setRawHeader("Accept", "*/*");
    if (!hasEncoding)
        req.setRawHeader("Accept-Encoding", "identity");
    if (!hasUA)
        req.setRawHeader("User-Agent", "LDM/3.0");
    if (!hasAcceptLang)
        req.setRawHeader("Accept-Language", "zh-CN,zh;q=0.9,en;q=0.8");

    if (m_cfg.mode == WorkerConfig::Probe) {
        req.setRawHeader("Range", "bytes=0-0");
        // 探测阶段设置 30 秒无数据超时，避免 TLS 握手或响应卡死时任务一直停在“获取信息…”
        req.setTransferTimeout(30000);
    } else if (m_cfg.mode == WorkerConfig::RangeGet) {
        QByteArray range = "bytes=" + QByteArray::number(m_cfg.rangeStart) + '-';
        if (m_cfg.rangeEnd >= 0)
            range += QByteArray::number(m_cfg.rangeEnd);
        req.setRawHeader("Range", range);
    }

    if (m_cfg.mode == WorkerConfig::Post) {
        req.setHeader(QNetworkRequest::ContentTypeHeader,
                      QByteArray("application/x-www-form-urlencoded"));
        m_reply = m_nam->post(req, m_cfg.postData);
    } else {
        m_reply = m_nam->get(req);
    }

    connect(m_reply, &QNetworkReply::metaDataChanged, this, &NetWorker::onMetaDataChanged);
    connect(m_reply, &QNetworkReply::readyRead, this, &NetWorker::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &NetWorker::onFinished);
}

static QString replyErrorText(const QNetworkReply* reply)
{
    const QString err = reply->errorString();
    if (err == QLatin1String("TLS initialization failed")) {
#ifdef Q_OS_WIN
        return QStringLiteral(
            "TLS 初始化失败：缺少 OpenSSL 1.1 运行库（libssl-1_1-x64.dll / libcrypto-1_1-x64.dll），"
            "请将这两个 DLL 放到 ldm.exe 所在目录，或使用包含 OpenSSL 的完整安装包");
#else
        return QStringLiteral("TLS 初始化失败：OpenSSL 运行库不可用，请确认系统已安装 OpenSSL");
#endif
    }
    return err;
}

static qint64 parseContentRangeTotal(const QByteArray& cr)
{
    // 形如 "bytes 0-0/12345" 或 "bytes 0-0/*"
    const int slash = cr.lastIndexOf('/');
    if (slash < 0)
        return -1;
    const QByteArray tail = cr.mid(slash + 1).trimmed();
    if (tail == "*")
        return -1;
    bool ok = false;
    const qint64 v = tail.toLongLong(&ok);
    return ok ? v : -1;
}

void NetWorker::handleProbeHeaders()
{
    if (m_probeEmitted || !m_reply)
        return;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 0)
        return; // 还没有响应头
    if (status >= 300 && status < 400)
        return; // 重定向中间响应，等待最终响应

    m_probeEmitted = true;
    const QString ct = QString::fromLatin1(m_reply->rawHeader("Content-Type"));
    const QString cd = QString::fromLatin1(m_reply->rawHeader("Content-Disposition"));
    const QString finalUrl = m_reply->url().toString();

    if (status == 206) {
        qint64 size = parseContentRangeTotal(m_reply->rawHeader("Content-Range"));
        if (size < 0)
            size = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        const bool resumable = size > 0;
        // 206 响应不提供摘要
        emit probeDone(true, size, resumable, ct, cd, finalUrl, QString(),
                       QByteArray(), QByteArray(), QByteArray());
    } else if (status == 200) {
        qint64 size = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (size < 0)
            size = -1;
        // 服务器忽略 Range，回退为单连接下载；200 响应可携带摘要头
        emit probeDone(true, size, false, ct, cd, finalUrl, QString(),
                       m_reply->rawHeader("Content-MD5"), m_reply->rawHeader("Digest"),
                       m_reply->rawHeader("Repr-Digest"));
    } else if (status == 416) {
        // Range Not Satisfiable：可能是 0 字节文件，或不支持 Range
        emit probeDone(true, 0, false, ct, cd, finalUrl, QString(),
                       QByteArray(), QByteArray(), QByteArray());
    } else {
        const QString reason =
            m_reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        emit probeDone(false, -1, false, ct, cd, finalUrl,
                       QStringLiteral("HTTP %1 %2").arg(status).arg(reason),
                       QByteArray(), QByteArray(), QByteArray());
    }
    // 只需要响应头
    QTimer::singleShot(0, m_reply, &QNetworkReply::abort);
}

void NetWorker::onMetaDataChanged()
{
    if (m_cfg.mode == WorkerConfig::Probe) {
        handleProbeHeaders();
        return;
    }
    if (m_metaHandled || !m_reply)
        return;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 0)
        return;
    if (status >= 300 && status < 400)
        return; // 重定向中间响应
    m_metaHandled = true;

    if (status >= 400) {
        const QString reason =
            m_reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        emit done(false, false, QStringLiteral("HTTP %1 %2").arg(status).arg(reason));
        m_reply->abort();
        return;
    }
    if (m_cfg.mode == WorkerConfig::RangeGet && status == 200) {
        // 服务器忽略了 Range
        emit done(false, false, QStringLiteral("服务器不支持分段下载（返回 200）"));
        m_reply->abort();
        return;
    }
    if (status != 200 && status != 206) {
        emit done(false, false, QStringLiteral("意外的 HTTP 状态码 %1").arg(status));
        m_reply->abort();
        return;
    }
    // 仅 200 全量响应提供摘要头（RangeGet 返回 200 已在上方按错误处理）
    if (status == 200) {
        emit digestHeaders(m_reply->rawHeader("Content-MD5"), m_reply->rawHeader("Digest"),
                           m_reply->rawHeader("Repr-Digest"));
    }
    // 实际响应头优先：探测阶段的 size 提示可能与真实响应长度不一致
    const qint64 cl = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    if (cl >= 0)
        m_expectedThis = cl;
    else if (m_cfg.expectedBytes >= 0)
        m_expectedThis = m_cfg.expectedBytes;
}

void NetWorker::onReadyRead()
{
    if (!m_reply)
        return;
    if (m_cfg.mode == WorkerConfig::Probe) {
        handleProbeHeaders();
        m_reply->readAll();
        return;
    }
    if (!m_metaHandled)
        onMetaDataChanged();
    if (m_abort.load())
        return;

    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty())
        return;

    if (!m_fileOpened) {
        m_file.setFileName(m_cfg.filePath);
        if (!m_file.open(QIODevice::ReadWrite)) {
            emit done(false, false, QStringLiteral("无法打开临时文件：%1").arg(m_file.errorString()));
            m_reply->abort();
            return;
        }
        if (!m_file.seek(m_cfg.writeOffset)) {
            emit done(false, false, QStringLiteral("无法定位临时文件偏移"));
            m_reply->abort();
            return;
        }
        m_fileOpened = true;
    }

    const qint64 n = m_file.write(chunk);
    if (n != chunk.size()) {
        emit done(false, false, QStringLiteral("写入临时文件失败：%1").arg(m_file.errorString()));
        m_reply->abort();
        return;
    }
    m_written += n;
    emit progress(n);

    if (m_cfg.limiter)
        m_cfg.limiter->acquire(n, &m_abort);
}

void NetWorker::onFinished()
{
    if (m_cfg.mode == WorkerConfig::Probe) {
        if (!m_probeEmitted) {
            QString err;
            if (m_reply->error() != QNetworkReply::NoError)
                err = replyErrorText(m_reply);
            else
                err = QStringLiteral("未收到响应");
            m_probeEmitted = true;
            emit probeDone(false, -1, false, QString(), QString(), QString(), err,
                           QByteArray(), QByteArray(), QByteArray());
        }
        cleanup();
        return;
    }

    const bool aborted = m_abort.load()
                         || m_reply->error() == QNetworkReply::OperationCanceledError;
    if (aborted) {
        cleanup();
        emit done(false, true, QString());
        return;
    }
    if (m_reply->error() != QNetworkReply::NoError) {
        const QString err = replyErrorText(m_reply);
        cleanup();
        emit done(false, false, err);
        return;
    }
    if (m_expectedThis >= 0 && m_written != m_expectedThis) {
        const QString err = QStringLiteral("连接提前结束（收到 %1 / %2 字节）")
                                .arg(m_written).arg(m_expectedThis);
        cleanup();
        emit done(false, false, err);
        return;
    }
    cleanup();
    emit done(true, false, QString());
}

void NetWorker::cleanup()
{
    if (m_file.isOpen()) {
        m_file.flush();
        m_file.close();
    }
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_nam) {
        m_nam->deleteLater();
        m_nam = nullptr;
    }
}
