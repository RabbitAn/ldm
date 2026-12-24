#pragma once

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPair>
#include <QString>
#include <atomic>

#include "ratelimiter.h"

// 工作线程配置
struct WorkerConfig {
    enum Mode { Probe, RangeGet, FullGet, Post };

    QString url;
    QString method = QStringLiteral("GET");
    QByteArray postData;
    QList<QPair<QString, QString>> headers;

    Mode mode = FullGet;
    qint64 rangeStart = 0;     // RangeGet：绝对起始偏移
    qint64 rangeEnd = -1;      // RangeGet：绝对结束偏移（含），-1 表示到文件末尾
    qint64 writeOffset = 0;    // 写入文件偏移（绝对）
    qint64 expectedBytes = -1; // 期望收到的字节数（-1 未知）

    QString filePath;
    RateLimiter* limiter = nullptr;

    int proxyType = 0;         // 0 无，1 HTTP，2 SOCKS5
    QString proxyHost;
    int proxyPort = 0;
    QString proxyUser;
    QString proxyPassword;
};

// 一个网络工作对象，运行在独立 QThread 中
class NetWorker : public QObject
{
    Q_OBJECT
public:
    explicit NetWorker(const WorkerConfig& cfg, QObject* parent = nullptr);
    void requestAbort(); // 线程安全（置位原子标志）

public slots:
    void start();
    void abort();

signals:
    // Probe 模式结果（contentMd5/digest/reprDigest 仅 200 响应携带原始摘要头）
    void probeDone(bool ok, qint64 size, bool resumable, const QString& contentType,
                   const QString& contentDisposition, const QString& finalUrl, const QString& error,
                   const QByteArray& contentMd5, const QByteArray& digest,
                   const QByteArray& reprDigest);
    // 非探测 200 响应头中的摘要原始值（206/416 不发出）
    void digestHeaders(const QByteArray& contentMd5, const QByteArray& digest,
                       const QByteArray& reprDigest);
    // 每写入一段数据
    void progress(qint64 bytes);
    // 结束（RangeGet/FullGet/Post 模式）
    void done(bool ok, bool aborted, const QString& error);

private slots:
    void onMetaDataChanged();
    void onReadyRead();
    void onFinished();

private:
    void setupNam();
    void handleProbeHeaders();
    void cleanup();

    WorkerConfig m_cfg;
    QNetworkAccessManager* m_nam = nullptr;
    QNetworkReply* m_reply = nullptr;
    QFile m_file;
    std::atomic<bool> m_abort{false};
    bool m_fileOpened = false;
    bool m_probeEmitted = false;
    bool m_metaHandled = false;
    qint64 m_written = 0;
    qint64 m_expectedThis = -1;
};
