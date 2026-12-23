#pragma once

#include <QString>
#include <QtGlobal>

namespace Fmt {

inline QString size(qint64 bytes)
{
    if (bytes < 0)
        return QStringLiteral("未知");
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    const double kb = bytes / 1024.0;
    if (kb < 1024)
        return QStringLiteral("%1 KB").arg(kb, 0, 'f', 1);
    const double mb = kb / 1024.0;
    if (mb < 1024)
        return QStringLiteral("%1 MB").arg(mb, 0, 'f', 2);
    return QStringLiteral("%1 GB").arg(mb / 1024.0, 0, 'f', 2);
}

inline QString speed(qint64 bytesPerSec)
{
    if (bytesPerSec <= 0)
        return QString();
    if (bytesPerSec < 1024)
        return QStringLiteral("%1 B/s").arg(bytesPerSec);
    const double kb = bytesPerSec / 1024.0;
    if (kb < 1024)
        return QStringLiteral("%1 KB/s").arg(kb, 0, 'f', 1);
    return QStringLiteral("%1 MB/s").arg(kb / 1024.0, 0, 'f', 2);
}

inline QString timeLeft(qint64 remainingBytes, qint64 bytesPerSec)
{
    if (remainingBytes <= 0 || bytesPerSec <= 0)
        return QString();
    const qint64 secs = remainingBytes / bytesPerSec;
    if (secs < 60)
        return QStringLiteral("%1 秒").arg(secs);
    if (secs < 3600)
        return QStringLiteral("%1 分 %2 秒").arg(secs / 60).arg(secs % 60);
    return QStringLiteral("%1 小时 %2 分").arg(secs / 3600).arg((secs % 3600) / 60);
}

} // namespace Fmt
