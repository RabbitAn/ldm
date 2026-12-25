#include "urlutils.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QUrl>

namespace UrlUtils {

static QString decodePercent(const QString& s)
{
    return QUrl::fromPercentEncoding(s.toUtf8());
}

QString filenameFromDisposition(const QString& cd)
{
    if (cd.trimmed().isEmpty())
        return QString();
    // 先找 filename*=UTF-8''xxx
    static const QRegularExpression reStar(
        "filename\\*\\s*=\\s*([^;]+)", QRegularExpression::CaseInsensitiveOption);
    auto m = reStar.match(cd);
    if (m.hasMatch()) {
        QString v = m.captured(1).trimmed();
        if (v.startsWith('"') && v.endsWith('"') && v.size() >= 2)
            v = v.mid(1, v.size() - 2);
        const int q = v.indexOf(QLatin1String("''"));
        if (q >= 0)
            v = v.mid(q + 2);
        return decodePercent(v);
    }
    static const QRegularExpression rePlain(
        "filename\\s*=\\s*(\"[^\"]*\"|[^;]*)", QRegularExpression::CaseInsensitiveOption);
    m = rePlain.match(cd);
    if (m.hasMatch()) {
        QString v = m.captured(1).trimmed();
        if (v.startsWith('"') && v.endsWith('"') && v.size() >= 2)
            v = v.mid(1, v.size() - 2);
        return decodePercent(v);
    }
    return QString();
}

QString filenameFromUrl(const QString& urlStr)
{
    QUrl u(urlStr);
    QString path = u.path(QUrl::FullyDecoded);
    if (path.endsWith('/'))
        path.chop(1);
    const int slash = path.lastIndexOf('/');
    QString name = (slash >= 0) ? path.mid(slash + 1) : path;
    return name.trimmed();
}

QString sanitizeFilename(const QString& name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        if (c.unicode() < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*'
            || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            out.append('_');
        else
            out.append(c);
    }
    out = out.trimmed();
    while (out.endsWith('.'))
        out.chop(1);
    if (out.isEmpty() || out == QLatin1String(".") || out == QLatin1String(".."))
        return QString();
    return out;
}

QString extensionForContentType(const QString& contentType)
{
    QString ct = contentType;
    const int semi = ct.indexOf(';');
    if (semi >= 0)
        ct = ct.left(semi);
    ct = ct.trimmed().toLower();
    static const QHash<QString, QString> map = {
        {QStringLiteral("video/mp4"), QStringLiteral("mp4")},
        {QStringLiteral("video/x-mp4"), QStringLiteral("mp4")},
        {QStringLiteral("video/mpg4"), QStringLiteral("mp4")},
        {QStringLiteral("video/webm"), QStringLiteral("webm")},
        {QStringLiteral("video/x-matroska"), QStringLiteral("mkv")},
        {QStringLiteral("video/x-flv"), QStringLiteral("flv")},
        {QStringLiteral("video/x-msvideo"), QStringLiteral("avi")},
        {QStringLiteral("video/avi"), QStringLiteral("avi")},
        {QStringLiteral("video/quicktime"), QStringLiteral("mov")},
        {QStringLiteral("video/mp2t"), QStringLiteral("ts")},
        {QStringLiteral("video/mpeg"), QStringLiteral("mpg")},
        {QStringLiteral("video/3gpp"), QStringLiteral("3gp")},
        {QStringLiteral("video/x-ms-wmv"), QStringLiteral("wmv")},
        {QStringLiteral("audio/mpeg"), QStringLiteral("mp3")},
        {QStringLiteral("audio/mp3"), QStringLiteral("mp3")},
        {QStringLiteral("audio/mp4"), QStringLiteral("m4a")},
        {QStringLiteral("audio/x-aac"), QStringLiteral("aac")},
        {QStringLiteral("audio/aac"), QStringLiteral("aac")},
        {QStringLiteral("audio/ogg"), QStringLiteral("ogg")},
        {QStringLiteral("audio/wav"), QStringLiteral("wav")},
        {QStringLiteral("audio/x-wav"), QStringLiteral("wav")},
        {QStringLiteral("audio/flac"), QStringLiteral("flac")},
        {QStringLiteral("application/zip"), QStringLiteral("zip")},
        {QStringLiteral("application/x-zip-compressed"), QStringLiteral("zip")},
        {QStringLiteral("application/x-rar-compressed"), QStringLiteral("rar")},
        {QStringLiteral("application/x-7z-compressed"), QStringLiteral("7z")},
        {QStringLiteral("application/x-tar"), QStringLiteral("tar")},
        {QStringLiteral("application/gzip"), QStringLiteral("gz")},
        {QStringLiteral("application/x-gzip"), QStringLiteral("gz")},
        {QStringLiteral("application/pdf"), QStringLiteral("pdf")},
        {QStringLiteral("application/x-msdownload"), QStringLiteral("exe")},
        {QStringLiteral("application/x-msdos-program"), QStringLiteral("exe")},
        {QStringLiteral("application/vnd.android.package-archive"), QStringLiteral("apk")},
        {QStringLiteral("application/x-debian-package"), QStringLiteral("deb")},
        {QStringLiteral("application/x-rpm"), QStringLiteral("rpm")},
        {QStringLiteral("application/x-apple-diskimage"), QStringLiteral("dmg")},
        {QStringLiteral("application/java-archive"), QStringLiteral("jar")},
        {QStringLiteral("application/epub+zip"), QStringLiteral("epub")},
        {QStringLiteral("application/json"), QStringLiteral("json")},
        {QStringLiteral("text/plain"), QStringLiteral("txt")},
        {QStringLiteral("text/html"), QStringLiteral("html")},
        {QStringLiteral("application/vnd.apple.mpegurl"), QStringLiteral("m3u8")},
        {QStringLiteral("application/x-mpegurl"), QStringLiteral("m3u8")},
        {QStringLiteral("image/png"), QStringLiteral("png")},
        {QStringLiteral("image/jpeg"), QStringLiteral("jpg")},
        {QStringLiteral("image/gif"), QStringLiteral("gif")},
        {QStringLiteral("image/webp"), QStringLiteral("webp")},
        {QStringLiteral("image/svg+xml"), QStringLiteral("svg")},
    };
    return map.value(ct);
}

QString chooseFileName(const QString& disposition,
                       const QString& url,
                       const QString& contentType,
                       const QString& hint)
{
    QString name = hint.trimmed();
    if (name.isEmpty())
        name = filenameFromDisposition(disposition);
    if (name.isEmpty())
        name = filenameFromUrl(url);
    name = sanitizeFilename(name);
    if (name.isEmpty())
        name = QStringLiteral("download");

    const QFileInfo fi(name);
    if (fi.suffix().isEmpty()) {
        const QString ext = extensionForContentType(contentType);
        if (!ext.isEmpty())
            name += QLatin1Char('.') + ext;
    }
    return name;
}

QString uniquePath(const QString& dir, const QString& fileName)
{
    QDir d(dir);
    QString candidate = d.filePath(fileName);
    if (!QFileInfo::exists(candidate))
        return candidate;
    const QFileInfo fi(fileName);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix();
    for (int i = 1; i < 10000; ++i) {
        QString n = base + QStringLiteral(" (%1)").arg(i);
        if (!suffix.isEmpty())
            n += QLatin1Char('.') + suffix;
        candidate = d.filePath(n);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return d.filePath(QStringLiteral("%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(fileName));
}

} // namespace UrlUtils
