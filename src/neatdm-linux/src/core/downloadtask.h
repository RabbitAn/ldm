#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>

// 下载任务状态
enum class TaskStatus {
    Queued,      // 排队中
    Probing,     // 探测中（获取大小/是否支持分段/文件名）
    Downloading, // 下载中
    Paused,      // 已暂停
    Completed,   // 已完成
    Error        // 出错
};

QString statusText(TaskStatus s);
QString statusKey(TaskStatus s);
TaskStatus statusFromKey(const QString& k);

// 一个分段：文件偏移 [start, end]（闭区间），已写入 done 字节
struct Segment {
    qint64 start = 0;
    qint64 end = 0;
    qint64 done = 0;

    qint64 length() const { return end - start + 1; }
    qint64 remaining() const { return length() - done; }
    bool finished() const { return done >= length(); }
};

// HLS 分片：一个媒体分片或初始化段的下载信息
struct HlsPart {
    QString url;
    qint64 rangeStart = -1;   // EXT-X-BYTERANGE 起始（含），-1 表示整段
    qint64 rangeEnd = -1;     // 结束（含）
    QString keyUri;           // 空 = 不加密；AES-128 密钥绝对地址
    QByteArray iv;            // 16 字节；空 = 用 seq 作为 IV
    qint64 seq = 0;           // 媒体序号
    bool init = false;        // EXT-X-MAP 初始化段
    qint64 size = -1;         // 完成后写入的字节数

    QJsonObject toJson() const;
    static HlsPart fromJson(const QJsonObject& o);
};

struct DownloadTask {
    QString id;
    QString url;
    QString finalUrl;
    QString method = QStringLiteral("GET");
    QByteArray postData;
    QList<QPair<QString, QString>> headers;
    QString description;
    QString type = QStringLiteral("normal");
    QString origin = QStringLiteral("user");

    QString fileName;      // 文件名（不含目录）
    QString targetPath;    // 最终完整路径
    QString tempPath;      // 临时 .part 文件路径

    qint64 size = -1;      // 总大小，-1 未知
    QString contentType;
    QString contentDisposition;
    bool resumable = false; // 是否支持分段/断点续传
    bool probed = false;    // 是否已经完成过一次探测
    int connections = 8;    // 本任务连接数
    qint64 bandwidthLimit = 0; // 单任务限速（字节/秒），0 = 使用全局

    TaskStatus status = TaskStatus::Queued;
    QList<Segment> segments;
    qint64 downloaded = 0;  // 已写入的总字节数
    qint64 speed = 0;       // 字节/秒（运行时计算）
    QString errorText;
    QString statusDetail;   // 例如 "8 个分段"
    qint64 addedTime = 0;   // Unix 秒
    bool fileNameLocked = false; // 用户指定过文件名，不再自动改名
    qint64 lastTickBytes = 0;    // 运行时统计用，不持久化

    // HLS 相关
    QList<HlsPart> hlsParts;
    bool hlsParsed = false;       // 播放列表是否已解析
    QString hlsPlaylistUrl;       // m3u8 绝对地址
    bool hlsFmp4 = false;         // 是否包含 EXT-X-MAP 初始化段
    int hlsPartsDone = 0;         // 已完成的分片数

    // 哈希校验相关
    QString expectedHash;   // 规范化后的期望值（十六进制小写）
    QString hashAlgorithm;  // "MD5" / "SHA-256" / 空
    bool expectedHashFromServer = false; // 期望值来自响应头摘要（重新下载时应丢弃并重新读取）
    QString md5;            // 计算得到的 MD5 十六进制值
    QString sha256;         // 计算得到的 SHA-256 十六进制值
    QString hashState;      // "" / computing / verified / computed / mismatch

    QJsonObject toJson() const;
    static DownloadTask fromJson(const QJsonObject& o);
};
