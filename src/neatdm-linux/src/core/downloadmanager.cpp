#include "downloadmanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QUrl>
#include <QtConcurrent>

#include "hashutils.h"
#include "hlsrunner.h"
#include "settings.h"
#include "urlutils.h"

namespace {
constexpr int kMaxRetries = 5;
constexpr int kMaxProbeRetries = 3;
constexpr qint64 kMinSegmentSize = 256 * 1024; // 小于该值不再分段

// 探测失败是否值得重试：网络层错误（连接被关闭、超时、握手失败等）以及 5xx 视为瞬时错误；
// 4xx 和非法 URL 直接失败。
bool isTransientProbeError(const QString& err)
{
    if (err == QLatin1String("无效的 URL"))
        return false;
    if (err.startsWith(QLatin1String("HTTP "))) {
        bool ok = false;
        const int code = err.mid(5, 3).toInt(&ok);
        return ok && code >= 500 && code < 600;
    }
    return true;
}
} // namespace

DownloadManager::DownloadManager(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<QList<HlsPart>>("QList<HlsPart>");
    m_tick = new QTimer(this);
    m_tick->setInterval(500);
    connect(m_tick, &QTimer::timeout, this, &DownloadManager::onTick);
    m_tick->start();
    m_globalLimiter.setRate(Settings::instance().bandwidthLimit);
}

DownloadManager::~DownloadManager()
{
    // 先取消并等待后台哈希计算，避免退出时全局线程池长时间等待大文件哈希
    cancelVerification();
    // 中止所有工作线程并等待其退出，避免线程仍在运行时对象被销毁
    for (Runner* r : m_runners) {
        r->failing = true;
        for (NetWorker* w : r->workers) {
            w->requestAbort();
            QMetaObject::invokeMethod(w, "abort", Qt::QueuedConnection);
        }
        if (r->hls) {
            r->hls->requestAbort();
            QMetaObject::invokeMethod(r->hls, "abort", Qt::QueuedConnection);
        }
    }
    const auto threads = findChildren<QThread*>();
    for (QThread* th : threads)
        th->quit();
    for (QThread* th : threads)
        th->wait(3000);
    qDeleteAll(m_runners);
    m_runners.clear();
}

QString DownloadManager::stateFilePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/tasks.json");
}

int DownloadManager::indexOf(const QString& id) const
{
    for (int i = 0; i < m_tasks.size(); ++i)
        if (m_tasks.at(i).id == id)
            return i;
    return -1;
}

DownloadTask* DownloadManager::findTask(const QString& id)
{
    const int i = indexOf(id);
    return i >= 0 ? &m_tasks[i] : nullptr;
}

const DownloadTask* DownloadManager::findTask(const QString& id) const
{
    const int i = indexOf(id);
    return i >= 0 ? &m_tasks.at(i) : nullptr;
}

void DownloadManager::loadState()
{
    QFile f(stateFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isArray())
        return;
    m_tasks.clear();
    for (const QJsonValue& v : doc.array()) {
        DownloadTask t = DownloadTask::fromJson(v.toObject());
        if (t.id.isEmpty() || t.url.isEmpty())
            continue;
        // 崩溃恢复：上次运行中未完成的任务重新排队
        if (t.status == TaskStatus::Probing || t.status == TaskStatus::Downloading)
            t.status = TaskStatus::Queued;
        t.speed = 0;
        t.lastTickBytes = t.downloaded;
        m_tasks.append(t);
    }
    // 恢复上次未完成的校验；非完成任务的陈旧 computing 状态清除
    QList<QString> verifyIds;
    for (DownloadTask& t : m_tasks) {
        if (t.status == TaskStatus::Completed && t.hashState == QLatin1String("computing")) {
            t.statusDetail = QStringLiteral("正在校验 MD5 / SHA-256…");
            verifyIds.append(t.id);
        } else if (t.status != TaskStatus::Completed
                   && t.hashState == QLatin1String("computing")) {
            t.hashState.clear();
        }
    }
    emit tasksChanged();
    schedule();
    for (const QString& id : verifyIds)
        startVerify(id);
}

void DownloadManager::saveState()
{
    QJsonArray arr;
    for (const DownloadTask& t : m_tasks)
        arr.append(t.toJson());
    QSaveFile f(stateFilePath());
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    f.commit();
    m_dirty = false;
}

QString DownloadManager::addRequest(const DownloadRequest& req)
{
    if (req.url.trimmed().isEmpty())
        return QString();

    const Settings& st = Settings::instance();
    DownloadTask t;
    t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    t.url = req.url.trimmed();
    t.method = req.method.isEmpty() ? QStringLiteral("GET") : req.method.toUpper();
    t.postData = req.postData;
    t.headers = req.headers;
    t.description = req.description;
    t.type = req.type;
    t.origin = req.origin;
    t.connections = qBound(1, req.connections > 0 ? req.connections : st.maxConnections, 32);
    t.contentType = req.contentTypeHint;
    t.contentDisposition = req.contentDispositionHint;
    t.size = req.sizeHint > 0 ? req.sizeHint : -1;
    t.addedTime = QDateTime::currentSecsSinceEpoch();

    // 解析用户填写的期望校验值（32 位 MD5 / 64 位 SHA-256）
    const ParsedHash expected = parseExpectedHash(req.expectedHash);
    if (!expected.value.isEmpty()) {
        t.expectedHash = expected.value;
        t.hashAlgorithm = expected.algorithm;
        t.expectedHashFromServer = false;
    }

    // 文件名：用户指定 > Content-Disposition > URL 路径；无扩展名时按 Content-Type 补
    QString fileName;
    if (!req.fileNameHint.trimmed().isEmpty()) {
        fileName = UrlUtils::sanitizeFilename(req.fileNameHint.trimmed());
        t.fileNameLocked = !fileName.isEmpty();
    }
    if (fileName.isEmpty()) {
        fileName = UrlUtils::chooseFileName(t.contentDisposition, t.url, t.contentType);
        t.fileNameLocked = false;
    }
    t.fileName = fileName;

    QString dir = req.directory.trimmed();
    if (dir.isEmpty())
        dir = st.downloadDirectory;
    QDir().mkpath(dir);
    t.targetPath = UrlUtils::uniquePath(dir, t.fileName);

    QDir().mkpath(st.tempDirectory);
    t.tempPath = QDir(st.tempDirectory).filePath(t.id + QStringLiteral(".part"));

    t.status = TaskStatus::Queued;
    m_tasks.append(t);
    saveState();
    emit tasksChanged();
    schedule();
    emit taskAdded(t.id);
    return t.id;
}

void DownloadManager::schedule()
{
    int active = 0;
    for (const DownloadTask& t : m_tasks) {
        if (t.status == TaskStatus::Probing || t.status == TaskStatus::Downloading)
            ++active;
    }
    const int maxActive = qMax(1, Settings::instance().connectionsAtOnce);
    for (int i = 0; i < m_tasks.size() && active < maxActive; ++i) {
        if (m_tasks[i].status == TaskStatus::Queued) {
            const QString id = m_tasks[i].id;
            startTask(id);
            ++active;
        }
    }
}

void DownloadManager::startTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t || t->status != TaskStatus::Queued)
        return;

    if (t->type == QLatin1String("hls")) {
        startHls(id);
        return;
    }

    if (t->method.compare(QLatin1String("POST"), Qt::CaseInsensitive) == 0) {
        startSingleStream(id, WorkerConfig::Post);
        return;
    }
    if (!t->probed) {
        startProbe(id);
        return;
    }
    if (t->resumable && t->size > 0) {
        // 断点续传：校验分段与临时文件
        bool valid = !t->segments.isEmpty();
        if (valid) {
            qint64 total = 0;
            for (const Segment& s : t->segments)
                total += s.length();
            if (total != t->size)
                valid = false;
        }
        QFileInfo fi(t->tempPath);
        if (!fi.exists() || fi.size() != t->size) {
            // 临时文件丢失：重置进度并重建
            for (Segment& s : t->segments)
                s.done = 0;
            t->downloaded = 0;
            QDir().mkpath(Settings::instance().tempDirectory);
            QFile f(t->tempPath);
            if (f.open(QIODevice::WriteOnly)) {
                f.resize(t->size);
                f.close();
            }
        }
        if (!valid) {
            // 分段信息损坏：重新探测重建
            t->probed = false;
            startProbe(id);
            return;
        }
        t->status = TaskStatus::Downloading;
        t->errorText.clear();
        t->statusDetail = QStringLiteral("%1 个分段").arg(t->segments.size());
        Runner* r = m_runners.value(id);
        if (!r) {
            r = new Runner;
            m_runners.insert(id, r);
        }
        r->pausing = false;
        r->failing = false;
        r->retries = 0;
        launchSegmentWorkers(id);
        emit tasksChanged();
        return;
    }
    // 不支持分段：单连接从头下载
    startSingleStream(id, WorkerConfig::FullGet);
}

QString DownloadManager::partsDirFor(const DownloadTask& t) const
{
    return QFileInfo(t.tempPath).absolutePath() + QLatin1Char('/') + t.id
           + QStringLiteral(".parts");
}

void DownloadManager::startHls(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    Runner* r = m_runners.value(id);
    if (!r) {
        r = new Runner;
        m_runners.insert(id, r);
    }
    r->pausing = false;
    r->failing = false;
    r->retries = 0;

    t->status = TaskStatus::Probing;
    t->statusDetail = QStringLiteral("解析 HLS…");
    t->speed = 0;
    emit tasksChanged();

    const Settings& st = Settings::instance();
    WorkerConfig base = baseConfig(*t);
    HlsConfig hcfg;
    hcfg.url = t->url;
    hcfg.headers = base.headers;
    hcfg.partsDir = partsDirFor(*t);
    hcfg.outputPath = t->tempPath;
    hcfg.description = t->description;
    hcfg.maxConcurrency = qMin(t->connections, 8);
    hcfg.proxyType = st.proxyType;
    hcfg.proxyHost = st.proxyAddress;
    hcfg.proxyPort = st.proxyPort;
    hcfg.proxyUser = st.proxyUser;
    hcfg.proxyPassword = st.proxyPassword;
    if (t->bandwidthLimit > 0) {
        r->taskLimiter.setRate(t->bandwidthLimit);
        hcfg.limiter = &r->taskLimiter;
    } else {
        hcfg.limiter = &m_globalLimiter;
    }
    hcfg.existingParts = t->hlsParsed ? t->hlsParts : QList<HlsPart>();
    hcfg.existingFmp4 = t->hlsFmp4;
    r->hlsResumed = t->hlsParsed;

    // 上一轮 runner 尚未退出（如暂停后立即续传）：先中止旧 runner，再替换指针
    if (r->hls) {
        r->hls->requestAbort();
        QMetaObject::invokeMethod(r->hls, "abort", Qt::QueuedConnection);
    }

    QThread* th = new QThread(this);
    HlsRunner* runner = new HlsRunner(hcfg);
    runner->moveToThread(th);
    r->hls = runner;
    // 信号只在其来源仍是当前 runner 时处理，避免旧 runner 的迟到信号影响新任务
    const auto isCurrent = [this, id, r, runner]() {
        return m_runners.value(id) == r && r->hls == runner;
    };
    connect(th, &QThread::started, runner, &HlsRunner::start);
    connect(runner, &HlsRunner::playlistReady, this,
            [this, id, isCurrent](bool ok, const QList<HlsPart>& parts, bool fmp4,
                                  const QString& baseName, const QString& err) {
                if (!isCurrent())
                    return;
                onHlsPlaylist(id, ok, parts, fmp4, baseName, err);
            });
    connect(runner, &HlsRunner::progress, this,
            [this, id, isCurrent](qint64 delta) {
                if (isCurrent())
                    onHlsProgress(id, delta);
            });
    connect(runner, &HlsRunner::partDone, this,
            [this, id, isCurrent](int index, qint64 bytes) {
                if (isCurrent())
                    onHlsPartDone(id, index, bytes);
            });
    connect(runner, &HlsRunner::finished, this,
            [this, id, isCurrent](bool ok, const QString& err) {
                if (isCurrent())
                    onHlsFinished(id, ok, err);
            });
    connect(runner, &HlsRunner::finished, th, &QThread::quit);
    connect(th, &QThread::finished, runner, &QObject::deleteLater);
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    th->start();
}

void DownloadManager::onHlsPlaylist(const QString& id, bool ok, const QList<HlsPart>& parts,
                                    bool fmp4, const QString& baseName, const QString& err)
{
    Runner* r = m_runners.value(id);
    if (!ok) {
        if (r)
            r->hls = nullptr;
        failTask(id, err.isEmpty() ? QStringLiteral("HLS 解析失败") : err);
        cleanupRunnerIfIdle(id);
        return;
    }
    DownloadTask* t = findTask(id);
    if (!t || !r
        || (t->status != TaskStatus::Probing && t->status != TaskStatus::Downloading)) {
        cleanupRunnerIfIdle(id);
        return;
    }

    t->hlsParts = parts;
    t->hlsFmp4 = fmp4;
    t->hlsParsed = true;
    t->hlsPlaylistUrl = t->url;
    t->probed = true;
    if (!t->fileNameLocked && !baseName.isEmpty()) {
        const QString name = baseName + (fmp4 ? QStringLiteral(".mp4") : QStringLiteral(".ts"));
        t->fileName = name;
        t->targetPath = UrlUtils::uniquePath(QFileInfo(t->targetPath).absolutePath(), name);
    }
    t->status = TaskStatus::Downloading;
    t->errorText.clear();
    t->statusDetail = QStringLiteral("HLS %1 个分片").arg(parts.size());

    t->hlsPartsDone = 0;
    if (r->hlsResumed) {
        // 续传：已完成分片以磁盘 .done 标记为准（本轮 runner 会跳过它们，不再发 partDone），
        // 已下载字节数按这些分片记录的大小重算，丢弃上轮被丢弃的残缺数据
        const QString pdir = partsDirFor(*t);
        qint64 doneBytes = 0;
        for (int i = 0; i < parts.size(); ++i) {
            const QString seg = parts.at(i).init
                                    ? QStringLiteral("init")
                                    : QStringLiteral("seg-%1").arg(i, 5, 10, QChar('0'));
            const QString path = pdir + QLatin1Char('/') + seg;
            if (!QFileInfo::exists(path + QStringLiteral(".done")))
                continue;
            ++t->hlsPartsDone;
            qint64 sz = t->hlsParts.at(i).size;
            if (sz < 0)
                sz = QFileInfo(path).size();
            doneBytes += qMax<qint64>(0, sz);
        }
        t->downloaded = doneBytes;
        t->lastTickBytes = doneBytes;
    }
    saveState();
    emit tasksChanged();
}

void DownloadManager::onHlsProgress(const QString& id, qint64 delta)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    t->downloaded += delta;
    m_dirty = true;
}

void DownloadManager::onHlsPartDone(const QString& id, int index, qint64 bytes)
{
    DownloadTask* t = findTask(id);
    if (!t || index < 0 || index >= t->hlsParts.size())
        return;
    t->hlsParts[index].size = bytes;
    if (t->hlsPartsDone < t->hlsParts.size())
        ++t->hlsPartsDone;
    saveState();
    emit progressUpdated();
}

void DownloadManager::onHlsFinished(const QString& id, bool ok, const QString& err)
{
    Runner* r = m_runners.value(id);
    if (r)
        r->hls = nullptr; // 调用方已确认该信号来自当前 runner
    DownloadTask* t = findTask(id);
    if (!t || t->status == TaskStatus::Paused || t->status == TaskStatus::Error
        || t->status == TaskStatus::Completed) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (!ok) {
        failTask(id, err);
        cleanupRunnerIfIdle(id);
        return;
    }
    completeTask(id);
}

void DownloadManager::startProbe(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    Runner* r = m_runners.value(id);
    if (!r) {
        r = new Runner;
        m_runners.insert(id, r);
    }
    t->status = TaskStatus::Probing;
    t->statusDetail = QStringLiteral("获取信息…");
    t->speed = 0;
    r->probeToken = ++m_probeSeq;
    WorkerConfig cfg = baseConfig(*t);
    cfg.mode = WorkerConfig::Probe;
    launchWorker(id, r, cfg, -1, true, false);
    emit tasksChanged();
}

void DownloadManager::startSingleStream(const QString& id, WorkerConfig::Mode mode)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    Runner* r = m_runners.value(id);
    if (!r) {
        r = new Runner;
        m_runners.insert(id, r);
    }
    r->pausing = false;
    r->failing = false;

    QDir().mkpath(Settings::instance().tempDirectory);
    QFile f(t->tempPath);
    if (f.open(QIODevice::WriteOnly)) {
        f.resize(0);
        f.close();
    }
    t->downloaded = 0;
    t->segments.clear();
    t->status = TaskStatus::Downloading;
    t->speed = 0;
    t->errorText.clear();
    t->statusDetail = QStringLiteral("单连接");
    t->lastTickBytes = 0;

    WorkerConfig cfg = baseConfig(*t);
    cfg.mode = mode;
    cfg.writeOffset = 0;
    cfg.expectedBytes = t->size >= 0 ? t->size : -1;
    if (t->bandwidthLimit > 0) {
        r->taskLimiter.setRate(t->bandwidthLimit);
        cfg.limiter = &r->taskLimiter;
    } else {
        cfg.limiter = &m_globalLimiter;
    }
    launchWorker(id, r, cfg, -1, false, true);
    emit tasksChanged();
}

void DownloadManager::launchSegmentWorkers(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    Runner* r = m_runners.value(id);
    if (!r) {
        r = new Runner;
        m_runners.insert(id, r);
    }
    if (t->bandwidthLimit > 0)
        r->taskLimiter.setRate(t->bandwidthLimit);

    for (int i = 0; i < t->segments.size(); ++i) {
        const Segment& s = t->segments.at(i);
        if (s.finished())
            continue;
        WorkerConfig cfg = baseConfig(*t);
        cfg.mode = WorkerConfig::RangeGet;
        cfg.rangeStart = s.start + s.done;
        cfg.rangeEnd = s.end;
        cfg.writeOffset = s.start + s.done;
        cfg.expectedBytes = s.remaining();
        cfg.limiter = t->bandwidthLimit > 0 ? &r->taskLimiter : &m_globalLimiter;
        launchWorker(id, r, cfg, i, false, false);
    }
    if (r->workers.isEmpty())
        completeTask(id);
}

WorkerConfig DownloadManager::baseConfig(const DownloadTask& t) const
{
    const Settings& st = Settings::instance();
    WorkerConfig cfg;
    cfg.url = t.finalUrl.isEmpty() ? t.url : t.finalUrl;
    cfg.method = t.method;
    cfg.postData = t.postData;
    cfg.headers = t.headers;
    cfg.filePath = t.tempPath;

    bool hasUA = false;
    for (const auto& h : cfg.headers) {
        if (h.first.compare(QLatin1String("User-Agent"), Qt::CaseInsensitive) == 0)
            hasUA = true;
    }
    if (!hasUA && st.useUAgent && !st.defaultAgent.isEmpty())
        cfg.headers.append({QStringLiteral("User-Agent"), st.defaultAgent});

    cfg.proxyType = st.proxyType;
    cfg.proxyHost = st.proxyAddress;
    cfg.proxyPort = st.proxyPort;
    cfg.proxyUser = st.proxyUser;
    cfg.proxyPassword = st.proxyPassword;
    return cfg;
}

void DownloadManager::launchWorker(const QString& id, Runner* r, const WorkerConfig& cfg,
                                   int segIndex, bool isProbe, bool isSingle)
{
    QThread* th = new QThread(this);
    NetWorker* w = new NetWorker(cfg);
    w->moveToThread(th);
    r->workers.insert(w);
    WorkerInfo wi;
    wi.segIndex = segIndex;
    wi.probe = isProbe;
    wi.single = isSingle;
    r->info.insert(w, wi);

    connect(th, &QThread::started, w, &NetWorker::start);
    if (isProbe) {
        connect(w, &NetWorker::probeDone, this,
                [this, id, w](bool ok, qint64 size, bool resumable, const QString& ct,
                              const QString& cd, const QString& finalUrl, const QString& err,
                              const QByteArray& contentMd5, const QByteArray& digest,
                              const QByteArray& reprDigest) {
                    onProbeDone(id, w, ok, size, resumable, ct, cd, finalUrl, err,
                                contentMd5, digest, reprDigest);
                });
        connect(w, &NetWorker::probeDone, th, &QThread::quit);
    } else {
        connect(w, &NetWorker::progress, this,
                [this, id, segIndex, isSingle](qint64 n) {
                    onWorkerProgress(id, segIndex, isSingle, n);
                });
        connect(w, &NetWorker::digestHeaders, this,
                [this, id](const QByteArray& contentMd5, const QByteArray& digest,
                           const QByteArray& reprDigest) {
                    DownloadTask* t = findTask(id);
                    if (captureDigest(t, contentMd5, digest, reprDigest)) {
                        saveState();
                        emit tasksChanged();
                    }
                });
        connect(w, &NetWorker::done, this,
                [this, id, w, segIndex, isSingle](bool ok, bool aborted, const QString& err) {
                    onWorkerDone(id, w, segIndex, isSingle, ok, aborted, err);
                });
        connect(w, &NetWorker::done, th, &QThread::quit);
    }
    connect(th, &QThread::finished, w, &QObject::deleteLater);
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    th->start();
}

void DownloadManager::onProbeDone(const QString& id, NetWorker* w, bool ok, qint64 size,
                                  bool resumable, const QString& ct, const QString& cd,
                                  const QString& finalUrl, const QString& err,
                                  const QByteArray& contentMd5, const QByteArray& digest,
                                  const QByteArray& reprDigest)
{
    Runner* r = m_runners.value(id);
    if (r) {
        r->workers.remove(w);
        r->info.remove(w);
    }
    DownloadTask* t = findTask(id);
    if (!t || !r || t->status != TaskStatus::Probing) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (!ok) {
        if (isTransientProbeError(err) && r->probeRetries < kMaxProbeRetries) {
            // 瞬时网络错误（如连接被服务器关闭）自动重试，避免一次抖动就让任务直接失败
            ++r->probeRetries;
            const int attempt = r->probeRetries;
            const quint64 token = r->probeToken;
            t->statusDetail = QStringLiteral("连接失败，正在重试（%1/%2）…")
                                  .arg(attempt)
                                  .arg(kMaxProbeRetries);
            emit tasksChanged();
            QTimer::singleShot(1000 * attempt, this, [this, id, token]() {
                DownloadTask* tt = findTask(id);
                Runner* rr = m_runners.value(id);
                if (!tt || tt->status != TaskStatus::Probing || !rr || rr->probeToken != token)
                    return;
                startProbe(id);
            });
            return;
        }
        failTask(id, err.isEmpty() ? QStringLiteral("探测失败") : err);
        cleanupRunnerIfIdle(id);
        return;
    }

    r->probeRetries = 0;
    t->probed = true;
    t->finalUrl = finalUrl.isEmpty() ? t->url : finalUrl;
    t->size = size;
    t->resumable = resumable;
    if (!ct.isEmpty())
        t->contentType = ct;
    if (!cd.isEmpty())
        t->contentDisposition = cd;

    // 探测 200 响应携带的摘要写入期望值（仅开启校验且无用户期望值时）
    if (captureDigest(t, contentMd5, digest, reprDigest))
        saveState();

    // 用探测结果修正文件名（用户指定的不改）
    if (!t->fileNameLocked) {
        const QString dir = QFileInfo(t->targetPath).absolutePath();
        const QString name = UrlUtils::chooseFileName(t->contentDisposition, t->finalUrl,
                                                      t->contentType);
        if (name != t->fileName) {
            t->fileName = name;
            t->targetPath = UrlUtils::uniquePath(dir, name);
        }
    }

    if (t->size == 0) {
        QDir().mkpath(QFileInfo(t->targetPath).absolutePath());
        QFile f(t->targetPath);
        if (f.open(QIODevice::WriteOnly))
            f.close();
        t->status = TaskStatus::Completed;
        t->downloaded = 0;
        t->speed = 0;
        t->errorText.clear();
        t->statusDetail = QStringLiteral("已完成");
        finishOrVerify(id);
        return;
    }

    if (t->resumable && t->size > 0) {
        int n = t->connections;
        if (t->size < kMinSegmentSize)
            n = 1;
        else
            n = qMin(n, static_cast<int>(qMax<qint64>(1, t->size / kMinSegmentSize)));
        n = qMax(1, qMin(n, 32));

        t->segments.clear();
        const qint64 base = t->size / n;
        for (int i = 0; i < n; ++i) {
            Segment s;
            s.start = i * base;
            s.end = (i == n - 1) ? t->size - 1 : (i + 1) * base - 1;
            s.done = 0;
            t->segments.append(s);
        }
        t->downloaded = 0;
        t->lastTickBytes = 0;

        QDir().mkpath(Settings::instance().tempDirectory);
        QFile f(t->tempPath);
        if (f.open(QIODevice::WriteOnly)) {
            f.resize(t->size);
            f.close();
        }
        t->status = TaskStatus::Downloading;
        t->errorText.clear();
        t->statusDetail = QStringLiteral("%1 个分段").arg(n);
        launchSegmentWorkers(id);
        emit tasksChanged();
    } else {
        startSingleStream(id, WorkerConfig::FullGet);
    }
}

void DownloadManager::onWorkerProgress(const QString& id, int segIndex, bool single, qint64 bytes)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    if (single) {
        t->downloaded += bytes;
    } else if (segIndex >= 0 && segIndex < t->segments.size()) {
        t->segments[segIndex].done += bytes;
        t->downloaded += bytes;
    }
    m_dirty = true;
}

void DownloadManager::onWorkerDone(const QString& id, NetWorker* w, int segIndex, bool single,
                                   bool ok, bool aborted, const QString& err)
{
    Runner* r = m_runners.value(id);
    if (r) {
        r->workers.remove(w);
        r->info.remove(w);
    }
    DownloadTask* t = findTask(id);
    if (!t) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (t->status == TaskStatus::Paused || (r && r->pausing)) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (t->status == TaskStatus::Completed) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (r && r->failing) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (aborted) {
        cleanupRunnerIfIdle(id);
        return;
    }
    if (!ok) {
        if (!r) {
            failTask(id, err);
            return;
        }
        ++r->retries;
        if (r->retries <= kMaxRetries) {
            QTimer::singleShot(1000, this, [this, id, segIndex, single]() {
                retryLater(id, segIndex, single);
            });
            return;
        }
        failTask(id, err);
        cleanupRunnerIfIdle(id);
        return;
    }

    if (r)
        r->retries = 0;

    if (single) {
        completeTask(id);
        return;
    }
    bool all = true;
    for (const Segment& s : t->segments) {
        if (!s.finished()) {
            all = false;
            break;
        }
    }
    if (all)
        completeTask(id);
    else
        cleanupRunnerIfIdle(id);
}

void DownloadManager::retryLater(const QString& id, int segIndex, bool single)
{
    DownloadTask* t = findTask(id);
    if (!t || t->status != TaskStatus::Downloading)
        return;
    Runner* r = m_runners.value(id);
    if (!r) {
        r = new Runner;
        m_runners.insert(id, r);
    }
    if (single) {
        const WorkerConfig::Mode mode =
            t->method.compare(QLatin1String("POST"), Qt::CaseInsensitive) == 0
                ? WorkerConfig::Post
                : WorkerConfig::FullGet;
        startSingleStream(id, mode);
        return;
    }
    if (segIndex < 0 || segIndex >= t->segments.size())
        return;
    const Segment s = t->segments.at(segIndex);
    if (s.finished()) {
        bool all = true;
        for (const Segment& x : t->segments) {
            if (!x.finished()) {
                all = false;
                break;
            }
        }
        if (all)
            completeTask(id);
        return;
    }
    WorkerConfig cfg = baseConfig(*t);
    cfg.mode = WorkerConfig::RangeGet;
    cfg.rangeStart = s.start + s.done;
    cfg.rangeEnd = s.end;
    cfg.writeOffset = s.start + s.done;
    cfg.expectedBytes = s.remaining();
    if (t->bandwidthLimit > 0) {
        r->taskLimiter.setRate(t->bandwidthLimit);
        cfg.limiter = &r->taskLimiter;
    } else {
        cfg.limiter = &m_globalLimiter;
    }
    launchWorker(id, r, cfg, segIndex, false, false);
}

void DownloadManager::completeTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t || t->status == TaskStatus::Completed)
        return; // 多个 worker 的 done 信号可能先后触发，避免重复完成
    if (t->type == QLatin1String("hls")) {
        // HLS 以合并后输出文件的实际大小为准（重试/续传时 downloaded 可能偏大）
        const qint64 actual = QFileInfo(t->tempPath).size();
        t->size = actual > 0 ? actual : t->downloaded;
    } else if (t->size < 0 || t->segments.isEmpty()) {
        t->size = t->downloaded; // 单连接下载以实际收到字节数为准
    }

    QString target = t->targetPath;
    if (QFile::exists(target)) {
        target = UrlUtils::uniquePath(QFileInfo(target).absolutePath(), QFileInfo(target).fileName());
        t->targetPath = target;
    }
    bool moved = QFile::rename(t->tempPath, target);
    if (!moved) {
        if (QFile::copy(t->tempPath, target)) {
            QFile::remove(t->tempPath);
            moved = true;
        }
    }
    if (!moved) {
        failTask(id, QStringLiteral("无法将文件移动到目标位置：%1").arg(target));
        return;
    }
    if (t->type == QLatin1String("hls"))
        QDir(partsDirFor(*t)).removeRecursively();

    t->status = TaskStatus::Completed;
    t->speed = 0;
    t->errorText.clear();
    t->statusDetail = QStringLiteral("已完成");
    if (t->size >= 0)
        t->downloaded = t->size;
    finishOrVerify(id);
}

void DownloadManager::finishOrVerify(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    // 关闭校验开关时，用户填写的期望值仍然需要校验
    const Settings& st = Settings::instance();
    if (!st.verifyHash && t->expectedHash.isEmpty()) {
        t->hashState.clear();
        t->statusDetail = QStringLiteral("已完成");
        saveState();
        emit tasksChanged();
        emit taskFinished(id, true);
        cleanupRunnerIfIdle(id);
        schedule();
        return;
    }
    // 校验在后台线程进行，不阻塞队列调度
    cleanupRunnerIfIdle(id);
    schedule();
    startVerify(id);
}

void DownloadManager::startVerify(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t || t->targetPath.isEmpty())
        return;
    t->hashState = QStringLiteral("computing");
    t->statusDetail = QStringLiteral("正在校验 MD5 / SHA-256…");
    saveState();
    emit tasksChanged();

    const QString path = t->targetPath;
    auto* cancelFlag = new QAtomicInt(0);
    auto* watcher = new QFutureWatcher<FileHashes>(this);
    m_verifyJobs.insert(watcher, VerifyJob{watcher, cancelFlag});
    connect(watcher, &QFutureWatcher<FileHashes>::finished, this, [this, id, watcher]() {
        // 已取消并清理的旧 watcher 迟到回调直接忽略
        if (!m_verifyJobs.contains(watcher))
            return;
        const FileHashes hashes = watcher->result();
        const VerifyJob job = m_verifyJobs.take(watcher);
        watcher->deleteLater();
        delete job.cancelFlag;
        onVerifyDone(id, hashes);
    });
    watcher->setFuture(QtConcurrent::run([path, cancelFlag]() {
        return computeFileHashes(path, [cancelFlag]() {
            return cancelFlag->loadAcquire() != 0;
        });
    }));
}

void DownloadManager::cancelVerification()
{
    if (m_verifyJobs.isEmpty())
        return;
    const auto jobs = m_verifyJobs;
    m_verifyJobs.clear();
    // 先统一置位取消标志，再逐个等待工作线程退出
    for (const VerifyJob& job : jobs) {
        if (job.cancelFlag)
            job.cancelFlag->storeRelease(1);
    }
    for (const VerifyJob& job : jobs) {
        if (job.watcher) {
            QObject::disconnect(job.watcher, nullptr, this, nullptr);
            job.watcher->waitForFinished();
            delete job.watcher;
        }
        delete job.cancelFlag;
    }
}

void DownloadManager::onVerifyDone(const QString& id, const FileHashes& hashes)
{
    DownloadTask* t = findTask(id);
    if (!t || t->status != TaskStatus::Completed
        || t->hashState != QLatin1String("computing"))
        return;

    if (!hashes.ok) {
        t->status = TaskStatus::Error;
        t->hashState = QStringLiteral("mismatch");
        t->speed = 0;
        t->errorText = QStringLiteral("校验失败：无法读取文件进行校验");
        t->statusDetail = t->errorText;
        saveState();
        emit tasksChanged();
        emit taskFinished(id, false);
        schedule();
        return;
    }

    t->md5 = hashes.md5;
    t->sha256 = hashes.sha256;
    if (!t->expectedHash.isEmpty()) {
        const bool isMd5 = (t->hashAlgorithm == QLatin1String("MD5"));
        const QString actual = isMd5 ? t->md5 : t->sha256;
        const QString algo = isMd5 ? QStringLiteral("MD5") : QStringLiteral("SHA-256");
        if (actual.compare(t->expectedHash, Qt::CaseInsensitive) == 0) {
            t->hashState = QStringLiteral("verified");
            t->statusDetail = QStringLiteral("已完成 · %1 校验通过").arg(algo);
            saveState();
            emit tasksChanged();
            emit taskFinished(id, true);
        } else {
            t->hashState = QStringLiteral("mismatch");
            t->status = TaskStatus::Error;
            t->speed = 0;
            t->errorText = QStringLiteral("校验失败：%1 不匹配（期望 %2，实际 %3）")
                               .arg(algo, t->expectedHash, actual);
            t->statusDetail = t->errorText;
            saveState();
            emit tasksChanged();
            emit taskFinished(id, false);
        }
    } else {
        t->hashState = QStringLiteral("computed");
        t->statusDetail = QStringLiteral("已完成 · MD5 / SHA-256 已计算");
        saveState();
        emit tasksChanged();
        emit taskFinished(id, true);
    }
    schedule();
}

void DownloadManager::resetForRedownload(DownloadTask* t)
{
    if (!t)
        return;
    t->md5.clear();
    t->sha256.clear();
    t->hashState.clear();
    // 服务器响应头摘要已过期，丢弃以便从新响应重新读取；用户填写的期望值保留
    if (t->expectedHashFromServer) {
        t->expectedHash.clear();
        t->hashAlgorithm.clear();
        t->expectedHashFromServer = false;
    }
    t->errorText.clear();
    t->statusDetail.clear();
    t->downloaded = 0;
    t->lastTickBytes = 0;
    t->speed = 0;
    t->segments.clear();
    t->probed = false;
    if (t->type == QLatin1String("hls")) {
        t->hlsParsed = false;
        t->hlsParts.clear();
        t->hlsPartsDone = 0;
        t->hlsFmp4 = false;
        if (!t->tempPath.isEmpty())
            QDir(partsDirFor(*t)).removeRecursively();
    }
}

bool DownloadManager::captureDigest(DownloadTask* t, const QByteArray& contentMd5,
                                    const QByteArray& digest, const QByteArray& reprDigest)
{
    if (!t || !Settings::instance().verifyHash || !t->expectedHash.isEmpty())
        return false;
    ParsedHash h = parseDigestHeader(digest, reprDigest);
    if (h.value.isEmpty())
        h = parseContentMd5(contentMd5);
    if (h.value.isEmpty())
        return false;
    t->expectedHash = h.value;
    t->hashAlgorithm = h.algorithm;
    t->expectedHashFromServer = true;
    return true;
}

void DownloadManager::failTask(const QString& id, const QString& err)
{
    DownloadTask* t = findTask(id);
    if (!t || t->status == TaskStatus::Completed)
        return;
    t->status = TaskStatus::Error;
    t->errorText = err;
    t->speed = 0;
    t->statusDetail = err;
    Runner* r = m_runners.value(id);
    if (r) {
        r->failing = true;
        for (NetWorker* w : r->workers) {
            w->requestAbort();
            QMetaObject::invokeMethod(w, "abort", Qt::QueuedConnection);
        }
    }
    saveState();
    emit tasksChanged();
    emit taskFinished(id, false);
    schedule();
}

void DownloadManager::cleanupRunnerIfIdle(const QString& id)
{
    Runner* r = m_runners.value(id);
    if (r && r->workers.isEmpty() && r->hls == nullptr) {
        m_runners.remove(id);
        delete r;
    }
}

void DownloadManager::pauseTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    if (t->status == TaskStatus::Completed || t->status == TaskStatus::Error)
        return;
    if (t->status == TaskStatus::Queued || t->status == TaskStatus::Paused) {
        if (t->status == TaskStatus::Queued) {
            t->status = TaskStatus::Paused;
            t->statusDetail = QStringLiteral("已暂停");
            saveState();
            emit tasksChanged();
        }
        return;
    }
    t->status = TaskStatus::Paused;
    t->speed = 0;
    t->statusDetail = QStringLiteral("已暂停");
    Runner* r = m_runners.value(id);
    if (r) {
        r->pausing = true;
        for (NetWorker* w : r->workers) {
            w->requestAbort();
            QMetaObject::invokeMethod(w, "abort", Qt::QueuedConnection);
        }
        if (r->hls) {
            r->hls->requestAbort();
            QMetaObject::invokeMethod(r->hls, "abort", Qt::QueuedConnection);
        }
    }
    saveState();
    emit tasksChanged();
    cleanupRunnerIfIdle(id);
    schedule();
}

void DownloadManager::resumeTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    if (t->status != TaskStatus::Paused && t->status != TaskStatus::Error)
        return;
    // 校验失败：文件仍在则重新校验，文件缺失则完整重新下载
    if (t->status == TaskStatus::Error && t->hashState == QLatin1String("mismatch")) {
        if (!t->targetPath.isEmpty() && QFileInfo::exists(t->targetPath)) {
            t->errorText.clear();
            t->speed = 0;
            t->status = TaskStatus::Completed;
            t->hashState = QLatin1String("computing");
            t->statusDetail = QStringLiteral("正在校验 MD5 / SHA-256…");
            saveState();
            emit tasksChanged();
            startVerify(id);
            return;
        }
        resetForRedownload(t);
        t->status = TaskStatus::Queued;
        saveState();
        emit tasksChanged();
        schedule();
        return;
    }
    t->errorText.clear();
    t->statusDetail.clear();
    t->status = TaskStatus::Queued;
    if (t->type != QLatin1String("hls") && !t->resumable && t->probed) {
        t->downloaded = 0;
        t->segments.clear();
    }
    if (t->status == TaskStatus::Queued && t->method.compare(QLatin1String("POST"), Qt::CaseInsensitive) == 0) {
        t->downloaded = 0;
    }
    saveState();
    emit tasksChanged();
    schedule();
}

void DownloadManager::restartTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    if (t->status == TaskStatus::Downloading || t->status == TaskStatus::Probing)
        return;
    if (t->status == TaskStatus::Error || t->status == TaskStatus::Paused) {
        resumeTask(id);
        return;
    }
}

void DownloadManager::redownloadTask(const QString& id)
{
    DownloadTask* t = findTask(id);
    if (!t)
        return;
    // 仅已完成/校验失败/出错任务可重新下载，下载与探测中不可打断
    if (t->status != TaskStatus::Completed && t->status != TaskStatus::Error)
        return;
    resetForRedownload(t);
    t->status = TaskStatus::Queued;
    saveState();
    emit tasksChanged();
    schedule();
}

void DownloadManager::removeTask(const QString& id, bool deleteFile)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return;
    const DownloadTask t = m_tasks.at(idx);
    Runner* r = m_runners.value(id);
    if (r) {
        r->failing = true;
        for (NetWorker* w : r->workers) {
            w->requestAbort();
            QMetaObject::invokeMethod(w, "abort", Qt::QueuedConnection);
        }
        if (r->hls) {
            r->hls->requestAbort();
            QMetaObject::invokeMethod(r->hls, "abort", Qt::QueuedConnection);
        }
    }
    if (!t.tempPath.isEmpty())
        QFile::remove(t.tempPath);
    if (t.type == QLatin1String("hls"))
        QDir(partsDirFor(t)).removeRecursively();
    if (deleteFile
        && (t.status == TaskStatus::Completed || t.hashState == QLatin1String("mismatch"))
        && !t.targetPath.isEmpty())
        QFile::remove(t.targetPath);
    m_tasks.removeAt(idx);
    saveState();
    emit tasksChanged();
    cleanupRunnerIfIdle(id);
    schedule();
}

qint64 DownloadManager::totalSpeed() const
{
    qint64 sum = 0;
    for (const DownloadTask& t : m_tasks)
        sum += t.speed;
    return sum;
}

int DownloadManager::activeCount() const
{
    int n = 0;
    for (const DownloadTask& t : m_tasks) {
        if (t.status == TaskStatus::Probing || t.status == TaskStatus::Downloading)
            ++n;
    }
    return n;
}

bool DownloadManager::hasActiveBrowserTasks() const
{
    for (const DownloadTask& t : m_tasks) {
        if (t.origin == QLatin1String("browser")
            && (t.status == TaskStatus::Queued || t.status == TaskStatus::Probing
                || t.status == TaskStatus::Downloading))
            return true;
    }
    return false;
}

bool DownloadManager::hasPendingWork() const
{
    for (const DownloadTask& t : m_tasks) {
        if (t.status == TaskStatus::Queued || t.status == TaskStatus::Probing
            || t.status == TaskStatus::Downloading)
            return true;
        if (t.status == TaskStatus::Completed && t.hashState == QLatin1String("computing"))
            return true;
    }
    return false;
}

void DownloadManager::onSettingsChanged()
{
    const Settings& st = Settings::instance();
    m_globalLimiter.setRate(st.bandwidthLimit);
    schedule();
}

void DownloadManager::onTick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastTickMs == 0) {
        m_lastTickMs = now;
        for (DownloadTask& t : m_tasks)
            t.lastTickBytes = t.downloaded;
        return;
    }
    const qint64 dt = now - m_lastTickMs;
    if (dt <= 0)
        return;
    m_lastTickMs = now;

    bool anyActive = false;
    for (DownloadTask& t : m_tasks) {
        if (t.status == TaskStatus::Downloading) {
            anyActive = true;
            const qint64 diff = t.downloaded - t.lastTickBytes;
            t.speed = qMax<qint64>(0, diff * 1000 / dt);
        } else {
            t.speed = 0;
        }
        t.lastTickBytes = t.downloaded;
    }
    emit progressUpdated();
    if (anyActive && m_dirty)
        saveState();
}
