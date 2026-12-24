#include "downloadtask.h"

#include <QJsonDocument>

QString statusText(TaskStatus s)
{
    switch (s) {
    case TaskStatus::Queued:      return QStringLiteral("等待中");
    case TaskStatus::Probing:     return QStringLiteral("获取信息…");
    case TaskStatus::Downloading: return QStringLiteral("下载中");
    case TaskStatus::Paused:      return QStringLiteral("已暂停");
    case TaskStatus::Completed:   return QStringLiteral("已完成");
    case TaskStatus::Error:       return QStringLiteral("出错");
    }
    return QString();
}

QString statusKey(TaskStatus s)
{
    switch (s) {
    case TaskStatus::Queued:      return QStringLiteral("queued");
    case TaskStatus::Probing:     return QStringLiteral("probing");
    case TaskStatus::Downloading: return QStringLiteral("downloading");
    case TaskStatus::Paused:      return QStringLiteral("paused");
    case TaskStatus::Completed:   return QStringLiteral("completed");
    case TaskStatus::Error:       return QStringLiteral("error");
    }
    return QStringLiteral("queued");
}

TaskStatus statusFromKey(const QString& k)
{
    if (k == QLatin1String("probing"))     return TaskStatus::Probing;
    if (k == QLatin1String("downloading")) return TaskStatus::Downloading;
    if (k == QLatin1String("paused"))      return TaskStatus::Paused;
    if (k == QLatin1String("completed"))   return TaskStatus::Completed;
    if (k == QLatin1String("error"))       return TaskStatus::Error;
    return TaskStatus::Queued;
}

QJsonObject HlsPart::toJson() const
{
    QJsonObject o;
    o["url"] = url;
    o["rangeStart"] = rangeStart;
    o["rangeEnd"] = rangeEnd;
    o["keyUri"] = keyUri;
    o["iv"] = QString::fromLatin1(iv.toBase64());
    o["seq"] = seq;
    o["init"] = init;
    o["size"] = size;
    return o;
}

HlsPart HlsPart::fromJson(const QJsonObject& o)
{
    HlsPart p;
    p.url = o["url"].toString();
    p.rangeStart = static_cast<qint64>(o["rangeStart"].toDouble(-1));
    p.rangeEnd = static_cast<qint64>(o["rangeEnd"].toDouble(-1));
    p.keyUri = o["keyUri"].toString();
    p.iv = QByteArray::fromBase64(o["iv"].toString().toLatin1());
    p.seq = static_cast<qint64>(o["seq"].toDouble(0));
    p.init = o["init"].toBool(false);
    p.size = static_cast<qint64>(o["size"].toDouble(-1));
    return p;
}

QJsonObject DownloadTask::toJson() const
{
    QJsonObject o;
    o["id"] = id;
    o["url"] = url;
    o["finalUrl"] = finalUrl;
    o["method"] = method;
    o["postData"] = QString::fromLatin1(postData.toBase64());
    o["postDataIsBase64"] = true;
    QJsonArray hdrs;
    for (const auto& h : headers) {
        QJsonObject ho;
        ho["name"] = h.first;
        ho["value"] = h.second;
        hdrs.append(ho);
    }
    o["headers"] = hdrs;
    o["description"] = description;
    o["type"] = type;
    o["origin"] = origin;
    o["fileName"] = fileName;
    o["targetPath"] = targetPath;
    o["tempPath"] = tempPath;
    o["size"] = size;
    o["contentType"] = contentType;
    o["contentDisposition"] = contentDisposition;
    o["resumable"] = resumable;
    o["probed"] = probed;
    o["connections"] = connections;
    o["bandwidthLimit"] = bandwidthLimit;
    o["status"] = statusKey(status);
    o["downloaded"] = downloaded;
    o["errorText"] = errorText;
    o["statusDetail"] = statusDetail;
    o["addedTime"] = addedTime;
    o["fileNameLocked"] = fileNameLocked;
    QJsonArray segs;
    for (const Segment& s : segments) {
        QJsonObject so;
        so["start"] = s.start;
        so["end"] = s.end;
        so["done"] = s.done;
        segs.append(so);
    }
    o["segments"] = segs;
    QJsonArray parts;
    for (const HlsPart& p : hlsParts)
        parts.append(p.toJson());
    o["hlsParts"] = parts;
    o["hlsParsed"] = hlsParsed;
    o["hlsPlaylistUrl"] = hlsPlaylistUrl;
    o["hlsFmp4"] = hlsFmp4;
    o["hlsPartsDone"] = hlsPartsDone;
    o["expectedHash"] = expectedHash;
    o["hashAlgorithm"] = hashAlgorithm;
    o["expectedHashFromServer"] = expectedHashFromServer;
    o["md5"] = md5;
    o["sha256"] = sha256;
    o["hashState"] = hashState;
    return o;
}

DownloadTask DownloadTask::fromJson(const QJsonObject& o)
{
    DownloadTask t;
    t.id = o["id"].toString();
    t.url = o["url"].toString();
    t.finalUrl = o["finalUrl"].toString();
    t.method = o["method"].toString(QStringLiteral("GET"));
    t.postData = QByteArray::fromBase64(o["postData"].toString().toLatin1());
    for (const QJsonValue& v : o["headers"].toArray()) {
        const QJsonObject ho = v.toObject();
        t.headers.append({ho["name"].toString(), ho["value"].toString()});
    }
    t.description = o["description"].toString();
    t.type = o["type"].toString(QStringLiteral("normal"));
    t.origin = o["origin"].toString(QStringLiteral("user"));
    t.fileName = o["fileName"].toString();
    t.targetPath = o["targetPath"].toString();
    t.tempPath = o["tempPath"].toString();
    t.size = static_cast<qint64>(o["size"].toDouble(-1));
    t.contentType = o["contentType"].toString();
    t.contentDisposition = o["contentDisposition"].toString();
    t.resumable = o["resumable"].toBool();
    t.probed = o["probed"].toBool();
    t.connections = o["connections"].toInt(8);
    t.bandwidthLimit = static_cast<qint64>(o["bandwidthLimit"].toDouble(0));
    t.status = statusFromKey(o["status"].toString());
    t.downloaded = static_cast<qint64>(o["downloaded"].toDouble(0));
    t.errorText = o["errorText"].toString();
    t.statusDetail = o["statusDetail"].toString();
    t.addedTime = static_cast<qint64>(o["addedTime"].toDouble(0));
    t.fileNameLocked = o["fileNameLocked"].toBool(false);
    for (const QJsonValue& v : o["segments"].toArray()) {
        const QJsonObject so = v.toObject();
        Segment s;
        s.start = static_cast<qint64>(so["start"].toDouble(0));
        s.end = static_cast<qint64>(so["end"].toDouble(0));
        s.done = static_cast<qint64>(so["done"].toDouble(0));
        t.segments.append(s);
    }
    for (const QJsonValue& v : o["hlsParts"].toArray())
        t.hlsParts.append(HlsPart::fromJson(v.toObject()));
    t.hlsParsed = o["hlsParsed"].toBool(false);
    t.hlsPlaylistUrl = o["hlsPlaylistUrl"].toString();
    t.hlsFmp4 = o["hlsFmp4"].toBool(false);
    t.hlsPartsDone = o["hlsPartsDone"].toInt(0);
    t.expectedHash = o["expectedHash"].toString();
    t.hashAlgorithm = o["hashAlgorithm"].toString();
    t.expectedHashFromServer = o["expectedHashFromServer"].toBool(false);
    t.md5 = o["md5"].toString();
    t.sha256 = o["sha256"].toString();
    t.hashState = o["hashState"].toString();
    return t;
}
