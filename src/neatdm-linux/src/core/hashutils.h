#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

// 解析得到的哈希值（十六进制小写）与算法名（"MD5" / "SHA-256" / 空）
struct ParsedHash {
    QString value;
    QString algorithm;
};

// 解析用户输入的期望校验值：去空白、冒号、0x 前缀并转小写；
// 32 位十六进制识别为 MD5，64 位识别为 SHA-256，否则返回空。
ParsedHash parseExpectedHash(const QString& input);

// 解析 Content-MD5 响应头：Base64 解码 16 字节 → MD5 十六进制。
ParsedHash parseContentMd5(const QByteArray& header);

// 解析 Digest / Repr-Digest 响应头中的 sha-256 条目（去掉可选冒号包裹的 Base64）；
// 优先使用 digest，无效时回退到 reprDigest。
ParsedHash parseDigestHeader(const QByteArray& digest, const QByteArray& reprDigest);

// 文件哈希计算结果
struct FileHashes {
    QString md5;
    QString sha256;
    bool ok = false;
};

// 按 1 MiB 分块单遍计算文件的 MD5 与 SHA-256；打开或读取失败时 ok=false。
// 可选取消判定在每个 1 MiB 分块前调用；返回 true 时立即停止并返回 ok=false（无部分结果）。
FileHashes computeFileHashes(const QString& path,
                             const std::function<bool()>& isCanceled = nullptr);
