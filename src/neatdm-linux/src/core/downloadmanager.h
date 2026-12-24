#pragma once

#include <QAtomicInt>
#include <QFutureWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include "downloadrequest.h"
#include "downloadtask.h"
#include "hashutils.h"
#include "networker.h"
#include "ratelimiter.h"

class QTimer;
class HlsRunner;

// 下载管理器：任务队列、分段调度、断点续传、持久化
class DownloadManager : public QObject
{
    Q_OBJECT
public:
    explicit DownloadManager(QObject* parent = nullptr);
    ~DownloadManager() override;

    void loadState();
    void saveState();

    QString addRequest(const DownloadRequest& req);
    void pauseTask(const QString& id);
    void resumeTask(const QString& id);
    void removeTask(const QString& id, bool deleteFile);
    void restartTask(const QString& id); // 出错后重试
    void redownloadTask(const QString& id);
    void startVerify(const QString& id); // 启动后台哈希计算
    void onVerifyDone(const QString& id, const FileHashes& hashes); // 校验完成回调
    void cancelVerification(); // 取消所有进行中的哈希计算并等待退出（幂等，退出时调用）

    const QList<DownloadTask>& tasks() const { return m_tasks; }
    DownloadTask* findTask(const QString& id);
    const DownloadTask* findTask(const QString& id) const;
    int indexOf(const QString& id) const;

    qint64 totalSpeed() const;
    int activeCount() const;
    bool hasActiveBrowserTasks() const;
    bool hasPendingWork() const; // 是否还有排队/进行中的任务

    void onSettingsChanged();

signals:
    void tasksChanged();
    void taskAdded(const QString& id);
    void progressUpdated();
    void taskFinished(const QString& id, bool ok);

private slots:
    void onTick();

private:
    struct WorkerInfo {
        int segIndex = -1;
        bool probe = false;
        bool single = false;
    };
    struct Runner {
        QSet<NetWorker*> workers;
        QHash<NetWorker*, WorkerInfo> info;
        RateLimiter taskLimiter;
        HlsRunner* hls = nullptr;
        bool hlsResumed = false; // 本轮 HLS runner 是否走续传路径
        bool pausing = false;
        bool failing = false;
        int retries = 0;
        int probeRetries = 0;   // 探测阶段瞬时网络错误的重试次数
        quint64 probeToken = 0; // 每次探测的唯一标识，避免旧重试定时器干扰新探测
    };
    // 一次进行中的后台哈希计算：watcher 拥有 future，cancelFlag 供工作线程协作式取消
    struct VerifyJob {
        QFutureWatcher<FileHashes>* watcher = nullptr;
        QAtomicInt* cancelFlag = nullptr;
    };

    void schedule();
    void startTask(const QString& id);
    void startHls(const QString& id);
    void onHlsPlaylist(const QString& id, bool ok, const QList<HlsPart>& parts, bool fmp4,
                       const QString& baseName, const QString& err);
    void onHlsProgress(const QString& id, qint64 delta);
    void onHlsPartDone(const QString& id, int index, qint64 bytes);
    void onHlsFinished(const QString& id, bool ok, const QString& err);
    QString partsDirFor(const DownloadTask& t) const;
    void startProbe(const QString& id);
    void startSingleStream(const QString& id, WorkerConfig::Mode mode);
    void launchSegmentWorkers(const QString& id);
    void launchWorker(const QString& id, Runner* r, const WorkerConfig& cfg,
                      int segIndex, bool isProbe, bool isSingle);
    void onProbeDone(const QString& id, NetWorker* w, bool ok, qint64 size, bool resumable,
                     const QString& ct, const QString& cd, const QString& finalUrl,
                     const QString& err, const QByteArray& contentMd5, const QByteArray& digest,
                     const QByteArray& reprDigest);
    void onWorkerProgress(const QString& id, int segIndex, bool single, qint64 bytes);
    void onWorkerDone(const QString& id, NetWorker* w, int segIndex, bool single,
                      bool ok, bool aborted, const QString& err);
    void completeTask(const QString& id);
    void finishOrVerify(const QString& id); // 落盘完成：需要时进入校验，否则直接完成
    void resetForRedownload(DownloadTask* t);
    bool captureDigest(DownloadTask* t, const QByteArray& contentMd5, const QByteArray& digest,
                       const QByteArray& reprDigest);
    void failTask(const QString& id, const QString& err);
    void cleanupRunnerIfIdle(const QString& id);
    void retryLater(const QString& id, int segIndex, bool single);
    WorkerConfig baseConfig(const DownloadTask& t) const;
    QString stateFilePath() const;

    QList<DownloadTask> m_tasks;
    QHash<QString, Runner*> m_runners;
    QHash<QFutureWatcher<FileHashes>*, VerifyJob> m_verifyJobs;
    RateLimiter m_globalLimiter;
    QTimer* m_tick = nullptr;
    qint64 m_lastTickMs = 0;
    bool m_dirty = false;
    quint64 m_probeSeq = 0;
};
