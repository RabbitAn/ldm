// 自包含 AES-128-CBC 解密测试（不依赖 GUI）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
//   g++ -std=c++17 -fPIC -Wall -Wextra -I src/neatdm-linux/src $(pkg-config --cflags Qt5Core)
//       tests/aes128_test.cpp src/neatdm-linux/src/core/aes128.cpp
//       $(pkg-config --libs Qt5Core) -o tests/tmp/aes128_test
// 运行：tests/tmp/aes128_test
#include <QByteArray>
#include <QCoreApplication>
#include <cstdio>

#include "core/aes128.h"

static QByteArray fromHex(const char* hex)
{
    return QByteArray::fromHex(hex);
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    int fails = 0;
    auto check = [&fails](const char* name, bool cond, const QString& detail = QString()) {
        if (cond) {
            printf("  PASS  %s\n", name);
        } else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
    };

    const QByteArray key = fromHex("2b7e151628aed2a6abf7158809cf4f3c");
    const QByteArray iv = fromHex("000102030405060708090a0b0c0d0e0f");

    // 1. FIPS-197 单块解密（附录 C.1：明文 3243... 加密得密文 3925...，解密方向相反）
    {
        const QByteArray in = fromHex("3925841d02dc09fbdc118597196a0b32");
        const QByteArray expected = fromHex("3243f6a8885a308d313198a2e0370734");
        unsigned char out[16];
        const bool ok = aes128DecryptBlock(key, reinterpret_cast<const unsigned char*>(in.constData()), out);
        const QByteArray got(reinterpret_cast<const char*>(out), 16);
        check("FIPS-197 单块解密", ok && got == expected, QString::fromLatin1(got.toHex()));
    }

    // 2. CBC+PKCS#7 单块
    {
        const QByteArray ct = fromHex("dc7986aece9ecad2e2d7e1f7fce46db7");
        QByteArray out;
        const bool ok = aes128CbcDecrypt(key, iv, ct, out);
        check("CBC+PKCS#7 单块", ok && out == QByteArray("hello neatdm\n"), QString::fromLatin1(out.toHex()));
    }

    // 3. CBC+PKCS#7 多块
    const QByteArray multiCt = fromHex("64768548007aef9f3d258e5c34cdc21b7dde6db3114cbee337aea80040411af9");
    {
        QByteArray out;
        const bool ok = aes128CbcDecrypt(key, iv, multiCt, out);
        check("CBC+PKCS#7 多块", ok && out == QByteArray("0123456789abcdefghij"), QString::fromLatin1(out.toHex()));
    }

    // 4. 流式分块：按 5 字节切片依次 update，最后 finalize
    {
        Aes128CbcDecryptor dec;
        bool ok = dec.init(key, iv);
        QByteArray out;
        for (int i = 0; ok && i < multiCt.size(); i += 5) {
            QByteArray chunk;
            if (!dec.update(multiCt.mid(i, 5), chunk))
                ok = false;
            else
                out.append(chunk);
        }
        QByteArray tail;
        if (ok && !dec.finalize(tail))
            ok = false;
        out.append(tail);
        check("流式 5 字节分块解密", ok && out == QByteArray("0123456789abcdefghij"),
              QString::fromLatin1(out.toHex()));
    }

    // 5. 非法输入：均返回 false 且输出为空
    {
        QByteArray out;
        const QByteArray empty;

        out = "stale";
        check("key 15 字节返回 false", !aes128CbcDecrypt(fromHex("2b7e151628aed2a6abf7158809cf4f3"), iv, multiCt, out) && out.isEmpty());

        out = "stale";
        check("iv 15 字节返回 false", !aes128CbcDecrypt(key, fromHex("000102030405060708090a0b0c0d0e"), multiCt, out) && out.isEmpty());

        out = "stale";
        check("空密文返回 false", !aes128CbcDecrypt(key, iv, empty, out) && out.isEmpty());

        out = "stale";
        check("15 字节密文返回 false",
              !aes128CbcDecrypt(key, iv, QByteArray(15, '\x00'), out) && out.isEmpty());

        out = "stale";
        const QByteArray zeros(16, '\x00');
        check("全 0 密文非法填充返回 false", !aes128CbcDecrypt(zeros, zeros, zeros, out) && out.isEmpty());
    }

    printf(fails == 0 ? "ALL PASS\n" : "%d FAILURE(S)\n", fails);
    return fails == 0 ? 0 : 1;
}
