#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <atomic>

#include "downloadtask.h"
#include "ratelimiter.h"

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;
class QTimer;

Q_DECLARE_METATYPE(HlsPart)

// HLS 下载配置
struct HlsConfig {
    QString url;
    QList<QPair<QString, QString>> headers; // 已含 UA（Accept-Encoding: identity 由 runner 补）
    QString partsDir;        // <tempDir>/<id>.parts
    QString outputPath;      // <tempDir>/<id>.part
    QString description;
    int maxConcurrency = 8;
    int proxyType = 0;
    QString proxyHost;
    int proxyPort = 0;
    QString proxyUser;
    QString proxyPassword;
    RateLimiter* limiter = nullptr;
    QList<HlsPart> existingParts; // 非空 = 续传，跳过播放列表解析
    bool existingFmp4 = false;
};

// HLS 下载器：解析 m3u8、并发下载分片、按顺序合并到输出文件
class HlsRunner : public QObject
{
    Q_OBJECT
public:
    explicit HlsRunner(const HlsConfig& cfg, QObject* parent = nullptr);
    void requestAbort(); // 线程安全（原子标志）
public slots:
    void start();
    void abort();
signals:
    void playlistReady(bool ok, const QList<HlsPart>& parts, bool fmp4,
                       const QString& suggestedBaseName, const QString& error);
    void progress(qint64 bytesDelta);
    void partDone(int index, qint64 bytes);
    void finished(bool ok, const QString& error);

private slots:
    void onPlaylistFinished(QNetworkReply* reply);
    void onPartReadyRead(int index, QNetworkReply* reply);
    void onPartFinished(int index, QNetworkReply* reply);

private:
    struct ActivePart {
        int index = -1;
        QNetworkReply* reply = nullptr;
        QFile* file = nullptr;
        qint64 written = 0;
        QString error;
    };

    void setupNam();
    void applyHeaders(QNetworkRequest& req) const;
    void fetchPlaylist(const QString& url, int stage);
    bool parseMediaPlaylist(const QString& text, const QString& playlistUrl,
                            QList<HlsPart>& parts, bool& fmp4, QString& err) const;
    QString suggestBaseName() const;
    QString segName(int index) const;
    QString segPath(int index) const;
    void beginDownload();
    void launchNext();
    void startPart(int index);
    void handlePartFailure(int index, const QString& err);
    void failAll(const QString& err);
    bool fetchKey(const QString& keyUri, QByteArray& keyOut);
    bool decryptFile(QFile& in, QFile& out, const QByteArray& key, const QByteArray& iv);
    void discardDonePart(int index);
    void merge();
    void finishOnce(bool ok, const QString& err);
    void abortInternal();

    HlsConfig m_cfg;
    QNetworkAccessManager* m_nam = nullptr;
    std::atomic<bool> m_abort{false};
    bool m_finished = false;

    // 播放列表阶段
    QNetworkReply* m_playlistReply = nullptr;
    int m_playlistStage = 0;
    QString m_playlistUrl;

    // 分片阶段
    QList<HlsPart> m_parts;
    bool m_fmp4 = false;
    QHash<int, ActivePart> m_active;
    QSet<int> m_completed;
    QList<int> m_pending;
    QHash<int, int> m_retries;
    QList<QTimer*> m_retryTimers;

    // 解密阶段
    QNetworkReply* m_keyReply = nullptr;
    QHash<QString, QByteArray> m_keyCache;
};
