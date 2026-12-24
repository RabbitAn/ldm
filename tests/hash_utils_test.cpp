// 哈希解析与文件哈希计算测试（不依赖 GUI）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
//   g++ -std=c++17 -fPIC -Wall -Wextra -I src/neatdm-linux/src $(pkg-config --cflags Qt5Core)
//       tests/hash_utils_test.cpp src/neatdm-linux/src/core/hashutils.cpp
//       src/neatdm-linux/src/core/downloadtask.cpp
//       $(pkg-config --libs Qt5Core) -o tests/tmp/hash_utils_test
// 运行：tests/tmp/hash_utils_test
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>
#include <cstdio>

#include "core/downloadtask.h"
#include "core/hashutils.h"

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

    // MD5("hello") 与 SHA-256("hello") 的十六进制值
    const QString md5Hex = QStringLiteral("5d41402abc4b2a76b9719d911017c592");
    const QString sha256Hex = QStringLiteral("2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");
    // 对应 Base64
    const QByteArray md5B64("XUFAKrxLKna5cZ2REBfFkg==");
    const QByteArray sha256B64("LPJNul+wow4m6DsqxbninhsWHlwfp0JecwQzYpOLmCQ=");

    // 1. parseExpectedHash：32 位 MD5（含大写、空格、冒号）
    {
        ParsedHash h = parseExpectedHash(md5Hex);
        check("parseExpectedHash 32 位", h.value == md5Hex && h.algorithm == QLatin1String("MD5"),
              h.value + " / " + h.algorithm);

        ParsedHash h2 = parseExpectedHash(QStringLiteral("  5D:41:40:2A:BC:4B:2A:76:B9:71:9D:91:10:17:C5:92 "));
        check("parseExpectedHash 32 位大写+冒号+空格", h2.value == md5Hex && h2.algorithm == QLatin1String("MD5"),
              h2.value + " / " + h2.algorithm);

        ParsedHash h3 = parseExpectedHash(QStringLiteral("0x5D41402ABC4B2A76B9719D911017C592"));
        check("parseExpectedHash 32 位 0x 前缀", h3.value == md5Hex && h3.algorithm == QLatin1String("MD5"),
              h3.value + " / " + h3.algorithm);
    }

    // 2. parseExpectedHash：64 位 SHA-256（含大写、空格、冒号）
    {
        ParsedHash h = parseExpectedHash(sha256Hex);
        check("parseExpectedHash 64 位", h.value == sha256Hex && h.algorithm == QLatin1String("SHA-256"),
              h.value + " / " + h.algorithm);

        const QString spaced = QStringLiteral("2CF24DBA 5FB0A30E 26E83B2A C5B9E29E 1B161E5C 1FA7425E 73043362 938B9824");
        ParsedHash h2 = parseExpectedHash(spaced);
        check("parseExpectedHash 64 位大写+空格", h2.value == sha256Hex && h2.algorithm == QLatin1String("SHA-256"),
              h2.value + " / " + h2.algorithm);

        const QString colons = QStringLiteral("0x2c:f2:4d:ba:5f:b0:a3:0e:26:e8:3b:2a:c5:b9:e2:9e:"
                                              "1b:16:1e:5c:1f:a7:42:5e:73:04:33:62:93:8b:98:24");
        ParsedHash h3 = parseExpectedHash(colons);
        check("parseExpectedHash 64 位冒号+0x", h3.value == sha256Hex && h3.algorithm == QLatin1String("SHA-256"),
              h3.value + " / " + h3.algorithm);
    }

    // 3. parseExpectedHash：非法值返回空
    {
        const QStringList bad = {
            QString(),
            QStringLiteral("   "),
            QStringLiteral("zzzz"),
            QStringLiteral("5d41402abc4b2a76b9719d911017c59"),   // 31 位
            QStringLiteral("5d41402abc4b2a76b9719d911017c5920"),  // 33 位
            QStringLiteral("5d41402abc4b2a76b9719d911017c59g"),   // 非十六进制
        };
        bool allEmpty = true;
        QString detail;
        for (const QString& b : bad) {
            ParsedHash h = parseExpectedHash(b);
            if (!h.value.isEmpty() || !h.algorithm.isEmpty()) {
                allEmpty = false;
                detail = b + " -> " + h.value + "/" + h.algorithm;
                break;
            }
        }
        check("parseExpectedHash 非法值返回空", allEmpty, detail);
    }

    // 4. parseContentMd5
    {
        ParsedHash h = parseContentMd5(md5B64);
        check("parseContentMd5 合法", h.value == md5Hex && h.algorithm == QLatin1String("MD5"),
              h.value + " / " + h.algorithm);

        ParsedHash h2 = parseContentMd5("  " + md5B64 + "\r\n");
        check("parseContentMd5 带空白", h2.value == md5Hex && h2.algorithm == QLatin1String("MD5"),
              h2.value + " / " + h2.algorithm);

        ParsedHash h3 = parseContentMd5(QByteArray("bm90LTE2LWJ5dGVz"));
        check("parseContentMd5 长度非 16 字节返回空", h3.value.isEmpty() && h3.algorithm.isEmpty(),
              h3.value + " / " + h3.algorithm);

        ParsedHash h4 = parseContentMd5(QByteArray("!!!not-base64!!!"));
        check("parseContentMd5 非法 Base64 返回空", h4.value.isEmpty() && h4.algorithm.isEmpty(),
              h4.value + " / " + h4.algorithm);

        ParsedHash h5 = parseContentMd5(QByteArray());
        check("parseContentMd5 空返回空", h5.value.isEmpty() && h5.algorithm.isEmpty(),
              h5.value + " / " + h5.algorithm);
    }

    // 5. parseDigestHeader
    {
        QByteArray digest = "sha-256=:" + sha256B64 + ":";
        ParsedHash h = parseDigestHeader(digest, QByteArray());
        check("parseDigestHeader sha-256 冒号包裹", h.value == sha256Hex && h.algorithm == QLatin1String("SHA-256"),
              h.value + " / " + h.algorithm);

        QByteArray digestNoColon = "SHA-256=" + sha256B64;
        ParsedHash h2 = parseDigestHeader(digestNoColon, QByteArray());
        check("parseDigestHeader 大小写+无冒号", h2.value == sha256Hex && h2.algorithm == QLatin1String("SHA-256"),
              h2.value + " / " + h2.algorithm);

        QByteArray digestMulti = "md5=" + md5B64 + ", sha-256=:" + sha256B64 + ":";
        ParsedHash h3 = parseDigestHeader(digestMulti, QByteArray());
        check("parseDigestHeader 多条目", h3.value == sha256Hex && h3.algorithm == QLatin1String("SHA-256"),
              h3.value + " / " + h3.algorithm);

        // 仅有 md5 条目 → 空
        QByteArray digestOnlyMd5 = "md5=" + md5B64;
        ParsedHash h4 = parseDigestHeader(digestOnlyMd5, QByteArray());
        check("parseDigestHeader 无 sha-256 返回空", h4.value.isEmpty() && h4.algorithm.isEmpty(),
              h4.value + " / " + h4.algorithm);

        // 长度不足 32 字节 → 空
        QByteArray badDigest = "sha-256=:" + md5B64 + ":";
        ParsedHash h5 = parseDigestHeader(badDigest, QByteArray());
        check("parseDigestHeader 长度非 32 字节返回空", h5.value.isEmpty() && h5.algorithm.isEmpty(),
              h5.value + " / " + h5.algorithm);

        // 优先 Digest，其次 Repr-Digest
        QByteArray repr = "sha-256=:" + sha256B64 + ":";
        ParsedHash h6 = parseDigestHeader(QByteArray(), repr);
        check("parseDigestHeader 仅 Repr-Digest", h6.value == sha256Hex && h6.algorithm == QLatin1String("SHA-256"),
              h6.value + " / " + h6.algorithm);

        ParsedHash h7 = parseDigestHeader(badDigest, repr);
        check("parseDigestHeader Digest 无效回退 Repr-Digest",
              h7.value == sha256Hex && h7.algorithm == QLatin1String("SHA-256"),
              h7.value + " / " + h7.algorithm);

        ParsedHash h8 = parseDigestHeader(digest, badDigest);
        check("parseDigestHeader Digest 有效优先",
              h8.value == sha256Hex && h8.algorithm == QLatin1String("SHA-256"),
              h8.value + " / " + h8.algorithm);

        ParsedHash h9 = parseDigestHeader(QByteArray(), QByteArray());
        check("parseDigestHeader 均空返回空", h9.value.isEmpty() && h9.algorithm.isEmpty(),
              h9.value + " / " + h9.algorithm);
    }

    // 6. computeFileHashes
    {
        QTemporaryDir dir;
        check("临时目录创建", dir.isValid());
        const QString path = dir.filePath(QStringLiteral("hello.bin"));
        {
            QFile f(path);
            const bool opened = f.open(QIODevice::WriteOnly);
            const qint64 written = opened ? f.write("hello") : -1;
            check("写入临时文件", opened && written == 5);
        }
        FileHashes hashes = computeFileHashes(path);
        check("computeFileHashes ok", hashes.ok);
        check("computeFileHashes MD5", hashes.md5 == md5Hex, hashes.md5);
        check("computeFileHashes SHA-256", hashes.sha256 == sha256Hex, hashes.sha256);

        FileHashes missing = computeFileHashes(dir.filePath(QStringLiteral("not-exists.bin")));
        check("computeFileHashes 不存在文件 ok=false", !missing.ok && missing.md5.isEmpty() && missing.sha256.isEmpty());

        // 取消判定：开始前即取消，立即返回 ok=false 且无部分结果
        FileHashes canceledStart = computeFileHashes(path, []() { return true; });
        check("computeFileHashes 立即取消返回 ok=false",
              !canceledStart.ok && canceledStart.md5.isEmpty() && canceledStart.sha256.isEmpty());

        // 分块间取消：3 MiB 文件在第 2 个分块前取消
        const QString bigPath = dir.filePath(QStringLiteral("big.bin"));
        {
            QFile f(bigPath);
            const bool opened = f.open(QIODevice::WriteOnly);
            QByteArray chunk(1024 * 1024, 'x');
            bool written = opened;
            for (int i = 0; i < 3 && written; ++i)
                written = f.write(chunk) == chunk.size();
            check("写入 3 MiB 临时文件", written);
        }
        int calls = 0;
        FileHashes canceledMid = computeFileHashes(bigPath, [&calls]() {
            ++calls;
            return calls >= 2;
        });
        check("computeFileHashes 分块间取消返回 ok=false 且无部分结果",
              !canceledMid.ok && canceledMid.md5.isEmpty() && canceledMid.sha256.isEmpty(),
              QStringLiteral("ok=%1 md5=%2 sha=%3").arg(canceledMid.ok).arg(canceledMid.md5, canceledMid.sha256));
        check("computeFileHashes 分块间取消在 2 次判定后停止", calls == 2,
              QString::number(calls));
    }

    // 7. DownloadTask JSON 新字段往返
    {
        DownloadTask t;
        t.id = QStringLiteral("hash-1");
        t.url = QStringLiteral("http://example.com/a.bin");
        t.expectedHash = sha256Hex;
        t.hashAlgorithm = QStringLiteral("SHA-256");
        t.expectedHashFromServer = true;
        t.md5 = md5Hex;
        t.sha256 = sha256Hex;
        t.hashState = QStringLiteral("verified");

        const QJsonObject o = t.toJson();
        check("DownloadTask JSON 键名", o.value("expectedHash").toString() == sha256Hex
                  && o.value("hashAlgorithm").toString() == QStringLiteral("SHA-256")
                  && o.value("expectedHashFromServer").toBool() == true
                  && o.value("md5").toString() == md5Hex
                  && o.value("sha256").toString() == sha256Hex
                  && o.value("hashState").toString() == QStringLiteral("verified"));

        DownloadTask r = DownloadTask::fromJson(o);
        check("DownloadTask JSON 往返",
              r.expectedHash == sha256Hex && r.hashAlgorithm == QStringLiteral("SHA-256")
                  && r.expectedHashFromServer && r.md5 == md5Hex && r.sha256 == sha256Hex
                  && r.hashState == QStringLiteral("verified"));

        // 旧任务缺少新字段时默认为空字符串 / false
        QJsonObject old;
        old["id"] = QStringLiteral("old-1");
        DownloadTask legacy = DownloadTask::fromJson(old);
        check("DownloadTask 旧 JSON 默认空",
              legacy.expectedHash.isEmpty() && legacy.hashAlgorithm.isEmpty()
                  && !legacy.expectedHashFromServer
                  && legacy.md5.isEmpty() && legacy.sha256.isEmpty() && legacy.hashState.isEmpty());
    }

    printf(fails == 0 ? "ALL PASS\n" : "%d FAILURE(S)\n", fails);
    return fails == 0 ? 0 : 1;
}
