#pragma once

#include <QString>

namespace UrlUtils {

// 从 Content-Disposition 中提取文件名（支持 filename*=UTF-8''... 与 filename="..."）
QString filenameFromDisposition(const QString& cd);

// 从 URL 路径提取最后一段（已 URL 解码）
QString filenameFromUrl(const QString& url);

// 清理文件名中的非法字符
QString sanitizeFilename(const QString& name);

// 由 Content-Type 推断扩展名（不含点）
QString extensionForContentType(const QString& contentType);

// 组合最终文件名：优先 hint/disposition，其次 URL；无扩展名时按 Content-Type 补
QString chooseFileName(const QString& disposition,
                       const QString& url,
                       const QString& contentType,
                       const QString& hint = QString());

// 若 path 已存在则生成 "name (1).ext"、"name (2).ext" …
QString uniquePath(const QString& dir, const QString& fileName);

} // namespace UrlUtils
