#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>

// 一次下载请求（来自界面或浏览器扩展）
struct DownloadRequest
{
    QString url;
    QString method = QStringLiteral("GET");
    QByteArray postData;
    QList<QPair<QString, QString>> headers; // 额外请求头（Referer/Cookie/Origin/X-* 等）
    QString description;   // 描述/标题（字段 4 或 9）
    QString type;          // 扩展消息字段 6：normal / media / hls
    QString pageUrl;       // 扩展消息字段 5
    QString contentTypeHint;        // 字段 8（扩展已探测到的 Content-Type）
    QString contentDispositionHint; // 字段 11
    qint64 sizeHint = -1;           // 字段 7
    QString fileNameHint;           // 用户指定文件名（可空）
    QString directory;              // 用户指定保存目录（可空则用设置）
    int connections = 0;            // 0 = 使用设置默认值
    QString origin = QStringLiteral("user"); // user / browser
    QString expectedHash;           // 用户填写的期望校验值（可空）
};
