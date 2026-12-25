#include "hashutils.h"

#include <QCryptographicHash>
#include <QFile>

namespace {

bool isHexString(const QString& s)
{
    if (s.isEmpty())
        return false;
    for (const QChar c : s) {
        const ushort u = c.unicode();
        const bool hex = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f');
        if (!hex)
            return false;
    }
    return true;
}

// 严格校验 Base64 字符集，避免 QByteArray::fromBase64 静默忽略非法字符
bool isBase64String(const QByteArray& s)
{
    if (s.isEmpty())
        return false;
    bool padding = false;
    int padCount = 0;
    for (const char ch : s) {
        if (ch == '=') {
            padding = true;
            ++padCount;
            if (padCount > 2)
                return false;
            continue;
        }
        if (padding)
            return false; // '=' 之后不允许再有数据字符
        const bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
            || (ch >= '0' && ch <= '9') || ch == '+' || ch == '/';
        if (!ok)
            return false;
    }
    return s.size() % 4 == 0;
}

ParsedHash decodeDigestEntry(const QByteArray& value)
{
    QByteArray b64 = value.trimmed();
    // 去掉 RFC 3230 / RFC 9530 中可选的冒号包裹
    if (b64.size() >= 2 && b64.startsWith(':') && b64.endsWith(':'))
        b64 = b64.mid(1, b64.size() - 2);
    if (!isBase64String(b64))
        return ParsedHash();
    const QByteArray raw = QByteArray::fromBase64(b64);
    if (raw.size() != 32)
        return ParsedHash();
    ParsedHash h;
    h.value = QString::fromLatin1(raw.toHex());
    h.algorithm = QStringLiteral("SHA-256");
    return h;
}

ParsedHash parseDigestHeaderOne(const QByteArray& header)
{
    if (header.trimmed().isEmpty())
        return ParsedHash();
    const QList<QByteArray> entries = header.split(',');
    for (const QByteArray& entry : entries) {
        const int eq = entry.indexOf('=');
        if (eq <= 0)
            continue;
        const QByteArray algo = entry.left(eq).trimmed().toLower();
        if (algo != "sha-256")
            continue;
        ParsedHash h = decodeDigestEntry(entry.mid(eq + 1));
        if (!h.value.isEmpty())
            return h;
    }
    return ParsedHash();
}

} // namespace

ParsedHash parseExpectedHash(const QString& input)
{
    QString s;
    s.reserve(input.size());
    for (const QChar c : input) {
        if (c.isSpace() || c == QLatin1Char(':'))
            continue;
        s.append(c);
    }
    if (s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
        s.remove(0, 2);
    s = s.toLower();
    if (!isHexString(s))
        return ParsedHash();

    ParsedHash h;
    if (s.size() == 32) {
        h.value = s;
        h.algorithm = QStringLiteral("MD5");
    } else if (s.size() == 64) {
        h.value = s;
        h.algorithm = QStringLiteral("SHA-256");
    }
    return h;
}

ParsedHash parseContentMd5(const QByteArray& header)
{
    const QByteArray b64 = header.trimmed();
    if (!isBase64String(b64))
        return ParsedHash();
    const QByteArray raw = QByteArray::fromBase64(b64);
    if (raw.size() != 16)
        return ParsedHash();
    ParsedHash h;
    h.value = QString::fromLatin1(raw.toHex());
    h.algorithm = QStringLiteral("MD5");
    return h;
}

ParsedHash parseDigestHeader(const QByteArray& digest, const QByteArray& reprDigest)
{
    ParsedHash h = parseDigestHeaderOne(digest);
    if (!h.value.isEmpty())
        return h;
    return parseDigestHeaderOne(reprDigest);
}

FileHashes computeFileHashes(const QString& path, const std::function<bool()>& isCanceled)
{
    FileHashes result;
    if (isCanceled && isCanceled())
        return result; // 已取消：不返回部分结果
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return result;

    QCryptographicHash md5(QCryptographicHash::Md5);
    QCryptographicHash sha256(QCryptographicHash::Sha256);
    constexpr qint64 kChunkSize = 1024 * 1024; // 1 MiB
    QByteArray buffer;
    buffer.resize(kChunkSize);
    while (true) {
        if (isCanceled && isCanceled())
            return result; // 分块间协作式取消
        const qint64 n = file.read(buffer.data(), kChunkSize);
        if (n < 0)
            return result; // 读取失败
        if (n == 0)
            break;
        md5.addData(buffer.constData(), static_cast<int>(n));
        sha256.addData(buffer.constData(), static_cast<int>(n));
    }
    result.md5 = QString::fromLatin1(md5.result().toHex());
    result.sha256 = QString::fromLatin1(sha256.result().toHex());
    result.ok = true;
    return result;
}
