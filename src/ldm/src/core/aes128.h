#pragma once

#include <QByteArray>

// 自包含 AES-128 实现（不依赖 OpenSSL），用于 HLS 分片解密

// 单块 AES-128 解密：key 必须为 16 字节，in/out 均指向 16 字节缓冲区
bool aes128DecryptBlock(const QByteArray& key, const unsigned char in[16], unsigned char out[16]);

// AES-128-CBC 流式解密，带 PKCS#7 去填充
// update 缓存不足 16 字节的尾部，并保留最后一个完整块到 finalize 以处理填充
class Aes128CbcDecryptor {
public:
    bool init(const QByteArray& key, const QByteArray& iv);
    bool update(const QByteArray& input, QByteArray& output);
    bool finalize(QByteArray& output);

private:
    bool m_ready = false;
    bool m_failed = false;
    unsigned char m_roundKeys[176] = {};
    unsigned char m_iv[16] = {};
    QByteArray m_pending;
};

// 一次性解密：校验 key/iv 长度与 PKCS#7 填充，失败时清空 output 并返回 false
bool aes128CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& input, QByteArray& output);
