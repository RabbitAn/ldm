#include "aes128.h"

#include <cstring>

namespace {

// GF(2^8) 乘以 x（不可约多项式 0x11b）
inline unsigned char xtime(unsigned char x)
{
    return static_cast<unsigned char>((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00));
}

// GF(2^8) 乘法
unsigned char gfMul(unsigned char a, unsigned char b)
{
    unsigned char p = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1)
            p ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return p;
}

// GF(2^8) 乘法逆元（0 的逆元定义为 0），a^254
unsigned char gfInv(unsigned char a)
{
    if (a == 0)
        return 0;
    unsigned char result = 1;
    unsigned char base = a;
    unsigned int exp = 254;
    while (exp) {
        if (exp & 1)
            result = gfMul(result, base);
        base = gfMul(base, base);
        exp >>= 1;
    }
    return result;
}

inline unsigned char rotl8(unsigned char x, int n)
{
    return static_cast<unsigned char>((x << n) | (x >> (8 - n)));
}

// AES S 盒与逆 S 盒（首次使用时按定义生成）
struct AesTables {
    unsigned char sbox[256] = {};
    unsigned char invSbox[256] = {};

    AesTables()
    {
        for (int i = 0; i < 256; ++i) {
            const unsigned char inv = gfInv(static_cast<unsigned char>(i));
            sbox[i] = static_cast<unsigned char>(inv ^ rotl8(inv, 1) ^ rotl8(inv, 2)
                                                  ^ rotl8(inv, 3) ^ rotl8(inv, 4) ^ 0x63);
        }
        for (int i = 0; i < 256; ++i)
            invSbox[sbox[i]] = static_cast<unsigned char>(i);
    }
};

const AesTables& aesTables()
{
    static const AesTables tables;
    return tables;
}

// AES-128 密钥扩展：16 字节密钥 → 11 轮 × 16 字节轮密钥
void expandKey(const unsigned char key[16], unsigned char roundKeys[176])
{
    static const unsigned char rcon[10] = {0x01, 0x02, 0x04, 0x08, 0x10,
                                           0x20, 0x40, 0x80, 0x1b, 0x36};
    const AesTables& t = aesTables();
    for (int i = 0; i < 16; ++i)
        roundKeys[i] = key[i];

    int bytes = 16;
    int rconIndex = 0;
    while (bytes < 176) {
        unsigned char tmp[4];
        for (int i = 0; i < 4; ++i)
            tmp[i] = roundKeys[bytes - 4 + i];
        if (bytes % 16 == 0) {
            // RotWord + SubWord + Rcon
            const unsigned char first = tmp[0];
            tmp[0] = static_cast<unsigned char>(t.sbox[tmp[1]] ^ rcon[rconIndex++]);
            tmp[1] = t.sbox[tmp[2]];
            tmp[2] = t.sbox[tmp[3]];
            tmp[3] = t.sbox[first];
        }
        for (int i = 0; i < 4; ++i) {
            roundKeys[bytes] = static_cast<unsigned char>(roundKeys[bytes - 16] ^ tmp[i]);
            ++bytes;
        }
    }
}

// InvShiftRows（状态按列主序：state[row + 4*col]）
void invShiftRows(const unsigned char in[16], unsigned char out[16])
{
    // 第 0 行不动
    out[0] = in[0];
    out[4] = in[4];
    out[8] = in[8];
    out[12] = in[12];
    // 第 1 行右移 1 位
    out[1] = in[13];
    out[5] = in[1];
    out[9] = in[5];
    out[13] = in[9];
    // 第 2 行右移 2 位
    out[2] = in[10];
    out[6] = in[14];
    out[10] = in[2];
    out[14] = in[6];
    // 第 3 行右移 3 位
    out[3] = in[7];
    out[7] = in[11];
    out[11] = in[15];
    out[15] = in[3];
}

// InvMixColumns
void invMixColumns(unsigned char state[16])
{
    for (int c = 0; c < 4; ++c) {
        unsigned char* col = state + 4 * c;
        const unsigned char a0 = col[0];
        const unsigned char a1 = col[1];
        const unsigned char a2 = col[2];
        const unsigned char a3 = col[3];
        col[0] = static_cast<unsigned char>(gfMul(a0, 0x0e) ^ gfMul(a1, 0x0b)
                                            ^ gfMul(a2, 0x0d) ^ gfMul(a3, 0x09));
        col[1] = static_cast<unsigned char>(gfMul(a0, 0x09) ^ gfMul(a1, 0x0e)
                                            ^ gfMul(a2, 0x0b) ^ gfMul(a3, 0x0d));
        col[2] = static_cast<unsigned char>(gfMul(a0, 0x0d) ^ gfMul(a1, 0x09)
                                            ^ gfMul(a2, 0x0e) ^ gfMul(a3, 0x0b));
        col[3] = static_cast<unsigned char>(gfMul(a0, 0x0b) ^ gfMul(a1, 0x0d)
                                            ^ gfMul(a2, 0x09) ^ gfMul(a3, 0x0e));
    }
}

// 解密单个 16 字节分组（逆密码）
void decryptBlockRaw(const unsigned char roundKeys[176], const unsigned char in[16], unsigned char out[16])
{
    const AesTables& t = aesTables();
    unsigned char state[16];
    for (int i = 0; i < 16; ++i)
        state[i] = static_cast<unsigned char>(in[i] ^ roundKeys[160 + i]);

    unsigned char tmp[16];
    for (int round = 9; round >= 1; --round) {
        invShiftRows(state, tmp);
        for (int i = 0; i < 16; ++i)
            state[i] = t.invSbox[tmp[i]];
        for (int i = 0; i < 16; ++i)
            state[i] ^= roundKeys[round * 16 + i];
        invMixColumns(state);
    }

    invShiftRows(state, tmp);
    for (int i = 0; i < 16; ++i)
        out[i] = static_cast<unsigned char>(t.invSbox[tmp[i]] ^ roundKeys[i]);
}

} // namespace

bool aes128DecryptBlock(const QByteArray& key, const unsigned char in[16], unsigned char out[16])
{
    if (key.size() != 16 || !in || !out)
        return false;
    unsigned char roundKeys[176];
    expandKey(reinterpret_cast<const unsigned char*>(key.constData()), roundKeys);
    decryptBlockRaw(roundKeys, in, out);
    return true;
}

bool Aes128CbcDecryptor::init(const QByteArray& key, const QByteArray& iv)
{
    m_ready = false;
    m_failed = false;
    m_pending.clear();
    if (key.size() != 16 || iv.size() != 16)
        return false;
    expandKey(reinterpret_cast<const unsigned char*>(key.constData()), m_roundKeys);
    std::memcpy(m_iv, iv.constData(), 16);
    m_ready = true;
    return true;
}

bool Aes128CbcDecryptor::update(const QByteArray& input, QByteArray& output)
{
    output.clear();
    if (!m_ready || m_failed)
        return false;
    if (input.isEmpty())
        return true;

    m_pending.append(input);
    // 保留最后一个完整块（或不足一块的尾部）到 finalize 处理填充
    const int size = m_pending.size();
    const int limit = size - 16;
    output.reserve((limit > 0 ? limit : 0) & ~15);
    int offset = 0;
    while (offset < limit) {
        unsigned char ct[16];
        unsigned char pt[16];
        const char* block = m_pending.constData() + offset;
        std::memcpy(ct, block, 16);
        decryptBlockRaw(m_roundKeys, ct, pt);
        for (int i = 0; i < 16; ++i)
            pt[i] ^= m_iv[i];
        std::memcpy(m_iv, ct, 16);
        output.append(reinterpret_cast<const char*>(pt), 16);
        offset += 16;
    }
    if (offset > 0)
        m_pending.remove(0, offset);
    return true;
}

bool Aes128CbcDecryptor::finalize(QByteArray& output)
{
    output.clear();
    if (!m_ready || m_failed)
        return false;
    if (m_pending.size() != 16) {
        m_failed = true;
        m_ready = false;
        return false;
    }

    unsigned char ct[16];
    unsigned char pt[16];
    std::memcpy(ct, m_pending.constData(), 16);
    decryptBlockRaw(m_roundKeys, ct, pt);
    for (int i = 0; i < 16; ++i)
        pt[i] ^= m_iv[i];
    std::memcpy(m_iv, ct, 16);
    m_pending.clear();

    // PKCS#7 去填充：填充值 1..16，且末尾 pad 个字节均等于 pad
    const unsigned char pad = pt[15];
    if (pad < 1 || pad > 16) {
        m_failed = true;
        m_ready = false;
        return false;
    }
    for (int i = 16 - pad; i < 16; ++i) {
        if (pt[i] != pad) {
            m_failed = true;
            m_ready = false;
            return false;
        }
    }
    output.append(reinterpret_cast<const char*>(pt), 16 - pad);
    m_ready = false;
    return true;
}

bool aes128CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& input, QByteArray& output)
{
    output.clear();
    Aes128CbcDecryptor decryptor;
    if (!decryptor.init(key, iv))
        return false;
    QByteArray body;
    if (!decryptor.update(input, body))
        return false;
    QByteArray tail;
    if (!decryptor.finalize(tail))
        return false;
    output = body;
    output.append(tail);
    return true;
}
