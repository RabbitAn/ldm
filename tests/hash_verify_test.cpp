// 下载完成后 MD5 / SHA-256 校验流水线测试（不依赖 GUI）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
//   moc-qt5 src/neatdm-linux/src/core/downloadmanager.h -o tests/tmp/moc_downloadmanager.cpp
//   moc-qt5 src/neatdm-linux/src/core/networker.h -o tests/tmp/moc_networker.cpp
//   moc-qt5 src/neatdm-linux/src/core/settings.h -o tests/tmp/moc_settings.cpp
//   moc-qt5 src/neatdm-linux/src/core/hlsrunner.h -o tests/tmp/moc_hlsrunner.cpp
//   g++ -std=c++17 -fPIC -Wall -Wextra -I src/neatdm-linux/src -I tests/tmp
//       $(pkg-config --cflags Qt5Core Qt5Network Qt5Concurrent Qt5DBus)
//       tests/hash_verify_test.cpp tests/tmp/moc_*.cpp src/neatdm-linux/src/core/*.cpp
//       $(pkg-config --libs Qt5Core Qt5Network Qt5Concurrent Qt5DBus) -lcrypto
//       -o tests/tmp/hash_verify_test
// 运行：需要 testserver.py 在 18080 端口运行，并设置 TEST_OUT 与 XDG_* 指向临时目录。
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>

#include "core/downloadmanager.h"
#include "core/settings.h"

namespace {

const QString kBase = QStringLiteral("http://127.0.0.1:18080");

// 与 testserver.py 的 make_content 保持一致的确定性内容生成
QByteArray makeContent(int size, int seed)
{
    QByteArray out;
    out.reserve(size);
    for (int i = 0; i < size; i += 65536) {
        const int n = qMin(65536, size - i);
        const QByteArray h = QCryptographicHash::hash(
            QStringLiteral("%1:%2").arg(seed).arg(i / 65536).toUtf8(),
            QCryptographicHash::Sha256);
        for (int k = 0; k < n; ++k)
            out.append(h.at(k % h.size()));
    }
    return out;
}

QString md5Hex(const QByteArray& data)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex());
}

QString sha256Hex(const QByteArray& data)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

struct WaitResult {
    bool finished = false;
    bool ok = false;
};

// 等待指定任务触发 taskFinished；可选在进入事件循环前执行 trigger（如 loadState）
WaitResult waitForTask(DownloadManager& mgr, const QString& id, int timeoutMs = 20000,
                       const std::function<void()>& trigger = std::function<void()>())
{
    WaitResult res;
    QEventLoop loop;
    const QMetaObject::Connection c = QObject::connect(
        &mgr, &DownloadManager::taskFinished, &loop,
        [&](const QString& tid, bool ok) {
            if (tid != id)
                return;
            res.finished = true;
            res.ok = ok;
            loop.quit();
        });
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    if (trigger)
        trigger();
    loop.exec();
    QObject::disconnect(c);
    return res;
}

// 把 64 位十六进制串每 8 位插入空格并转大写，用于验证用户输入解析
QString spacedUpper(const QString& hex)
{
    QString out;
    for (int i = 0; i < hex.size(); i += 8) {
        if (!out.isEmpty())
            out.append(QLatin1Char(' '));
        out.append(hex.mid(i, 8).toUpper());
    }
    return out;
}

} // namespace

int main(int argc, char** argv)
{
    // 未显式指定 XDG 目录时指向临时目录，避免污染真实配置与任务状态
    if (qEnvironmentVariableIsEmpty("XDG_DATA_HOME"))
        qputenv("XDG_DATA_HOME",
                QDir::tempPath().toUtf8() + "/neatdm-hash-test-data");
    if (qEnvironmentVariableIsEmpty("XDG_CONFIG_HOME"))
        qputenv("XDG_CONFIG_HOME",
                QDir::tempPath().toUtf8() + "/neatdm-hash-test-config");

    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("NeatDM"));
    QCoreApplication::setApplicationName(QStringLiteral("neatdm-linux"));
    Settings::instance().load();
    Settings::instance().verifyHash = true;

    QString outDir = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    if (outDir.isEmpty())
        outDir = QDir::tempPath() + QStringLiteral("/neatdm-hash-test-out");
    QDir().mkpath(outDir);

    int passes = 0;
    int fails = 0;
    auto check = [&passes, &fails](const char* name, bool cond, const QString& detail = QString()) {
        if (cond) {
            ++passes;
            printf("  PASS  %s\n", name);
        } else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
        fflush(stdout);
    };

    auto mgrPtr = std::make_unique<DownloadManager>();
    DownloadManager& mgr = *mgrPtr;
    QStringList cleanupPaths;

    auto remember = [&cleanupPaths](const DownloadTask* t) {
        if (t && !t->targetPath.isEmpty())
            cleanupPaths.append(t->targetPath);
    };

    // ---------- 场景 0：0 字节文件（探测 416）完成后同样进入校验 ----------
    printf("[场景 0] 0 字节文件校验\n");
    {
        DownloadRequest r;
        r.url = kBase + "/file/h0.bin?size=0";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        check("0 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("0 hashState=computed", t && t->hashState == QLatin1String("computed"),
              t ? t->hashState : QString());
        check("0 空文件 MD5 正确",
              t && t->md5 == QLatin1String("d41d8cd98f00b204e9800998ecf8427e"),
              t ? t->md5 : QString());
        check("0 空文件 SHA-256 正确",
              t && t->sha256
                  == QLatin1String("e3b0c44298fc1c149afbf4c8996fb924"
                                   "27ae41e4649b934ca495991b7852b855"),
              t ? t->sha256 : QString());
        remember(t);
    }

    // ---------- 场景 1a：服务器 200 响应带 Digest: sha-256（经探测 200 捕获） ----------
    printf("[场景 1a] digest=sha256（探测 200 捕获）\n");
    {
        DownloadRequest r;
        r.url = kBase + "/norange/h1.bin?size=120000&seed=21&digest=sha256";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QByteArray content = makeContent(120000, 21);
        const QString expSha = sha256Hex(content);
        const QString expMd5 = md5Hex(content);
        check("1a taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("1a 状态 Completed", t && t->status == TaskStatus::Completed,
              t ? statusText(t->status) : QStringLiteral("null"));
        check("1a hashState=verified", t && t->hashState == QLatin1String("verified"),
              t ? t->hashState : QString());
        check("1a sha256 正确", t && t->sha256 == expSha,
              t ? t->sha256 + " / " + expSha : QString());
        check("1a md5 正确", t && t->md5 == expMd5,
              t ? t->md5 + " / " + expMd5 : QString());
        check("1a 期望值来自服务器摘要",
              t && t->expectedHash == expSha && t->hashAlgorithm == QLatin1String("SHA-256"),
              t ? t->expectedHash + " / " + t->hashAlgorithm : QString());
        check("1a statusDetail 正确",
              t && t->statusDetail == QStringLiteral("已完成 · SHA-256 校验通过"),
              t ? t->statusDetail : QString());
        remember(t);
    }

    // ---------- 场景 1b：非探测 200（POST）带 Content-MD5（经 digestHeaders 捕获） ----------
    printf("[场景 1b] digest=md5（POST 200 响应头捕获）\n");
    {
        DownloadRequest r;
        r.url = kBase + "/file/h1b.bin?size=70000&seed=22&digest=md5";
        r.method = QStringLiteral("POST");
        r.postData = "a=1";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QByteArray content = makeContent(70000, 22);
        const QString expMd5 = md5Hex(content);
        check("1b taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("1b hashState=verified", t && t->hashState == QLatin1String("verified"),
              t ? t->hashState : QString());
        check("1b md5 正确", t && t->md5 == expMd5, t ? t->md5 + " / " + expMd5 : QString());
        check("1b 期望值来自 Content-MD5",
              t && t->expectedHash == expMd5 && t->hashAlgorithm == QLatin1String("MD5"),
              t ? t->expectedHash + " / " + t->hashAlgorithm : QString());
        check("1b statusDetail 正确",
              t && t->statusDetail == QStringLiteral("已完成 · MD5 校验通过"),
              t ? t->statusDetail : QString());
        remember(t);
    }

    // ---------- 场景 2：服务器错误摘要 → mismatch，文件保留 ----------
    printf("[场景 2] digest=bad-sha256\n");
    const QString id2 = [&]() {
        DownloadRequest r;
        r.url = kBase + "/norange/h2.bin?size=90000&seed=23&digest=bad-sha256";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QByteArray content = makeContent(90000, 23);
        const QString expSha = sha256Hex(content);
        check("2 taskFinished(ok=false)", w.finished && !w.ok,
              w.finished ? QStringLiteral("ok=true") : QStringLiteral("超时"));
        check("2 状态 Error", t && t->status == TaskStatus::Error,
              t ? statusText(t->status) : QString());
        check("2 hashState=mismatch", t && t->hashState == QLatin1String("mismatch"),
              t ? t->hashState : QString());
        check("2 目标文件存在", t && !t->targetPath.isEmpty() && QFileInfo::exists(t->targetPath),
              t ? t->targetPath : QString());
        check("2 仍计算并保存了实际哈希",
              t && t->sha256 == expSha && t->md5 == md5Hex(content),
              t ? t->sha256 : QString());
        check("2 错误信息格式正确",
              t && t->errorText.startsWith(QStringLiteral("校验失败：SHA-256 不匹配（期望 "))
                  && t->statusDetail == t->errorText,
              t ? t->errorText : QString());
        remember(t);
        return id;
    }();

    // ---------- 场景 3：无摘要无期望值 → computed ----------
    printf("[场景 3] 无摘要无期望值\n");
    const QString id3 = [&]() {
        DownloadRequest r;
        r.url = kBase + "/file/h3.bin?size=300000&seed=31";
        r.directory = outDir;
        r.connections = 2;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QByteArray content = makeContent(300000, 31);
        check("3 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("3 hashState=computed", t && t->hashState == QLatin1String("computed"),
              t ? t->hashState : QString());
        check("3 md5 正确", t && t->md5 == md5Hex(content),
              t ? t->md5 : QString());
        check("3 sha256 正确", t && t->sha256 == sha256Hex(content),
              t ? t->sha256 : QString());
        check("3 无期望值", t && t->expectedHash.isEmpty() && t->hashAlgorithm.isEmpty(),
              t ? t->expectedHash : QString());
        check("3 statusDetail 正确",
              t && t->statusDetail == QStringLiteral("已完成 · MD5 / SHA-256 已计算"),
              t ? t->statusDetail : QString());
        remember(t);
        return id;
    }();
    const QByteArray goodContent = makeContent(300000, 31);
    const QString goodMd5 = md5Hex(goodContent);
    const QString goodSha = sha256Hex(goodContent);

    // ---------- 场景 4：verifyHash=false 且无用户期望值 → 不计算哈希 ----------
    printf("[场景 4] verifyHash=false 且无用户期望值\n");
    Settings::instance().verifyHash = false;
    const QString id4 = [&]() {
        DownloadRequest r;
        r.url = kBase + "/norange/h4.bin?size=50000&seed=41&digest=sha256";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        check("4 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("4 状态 Completed", t && t->status == TaskStatus::Completed,
              t ? statusText(t->status) : QString());
        check("4 hashState 为空", t && t->hashState.isEmpty(),
              t ? t->hashState : QString());
        check("4 未计算哈希", t && t->md5.isEmpty() && t->sha256.isEmpty(),
              t ? t->md5 + " / " + t->sha256 : QString());
        check("4 忽略服务器摘要", t && t->expectedHash.isEmpty() && t->hashAlgorithm.isEmpty(),
              t ? t->expectedHash : QString());
        check("4 statusDetail=已完成",
              t && t->statusDetail == QStringLiteral("已完成"), t ? t->statusDetail : QString());
        remember(t);
        return id;
    }();

    // ---------- 场景 5：verifyHash=false 但用户期望值正确 → verified ----------
    printf("[场景 5] verifyHash=false 但用户期望值正确\n");
    {
        DownloadRequest r;
        r.url = kBase + "/file/h5.bin?size=300000&seed=31";
        r.directory = outDir;
        r.connections = 2;
        r.expectedHash = spacedUpper(goodSha); // 带空格大写，验证 addRequest 解析
        const QString id = mgr.addRequest(r);
        DownloadTask* added = mgr.findTask(id);
        check("5 addRequest 解析期望值",
              added && added->expectedHash == goodSha
                  && added->hashAlgorithm == QLatin1String("SHA-256"),
              added ? added->expectedHash + " / " + added->hashAlgorithm : QString());
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        check("5 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("5 状态 Completed", t && t->status == TaskStatus::Completed,
              t ? statusText(t->status) : QString());
        check("5 hashState=verified", t && t->hashState == QLatin1String("verified"),
              t ? t->hashState : QString());
        check("5 sha256 正确", t && t->sha256 == goodSha, t ? t->sha256 : QString());
        check("5 statusDetail 正确",
              t && t->statusDetail == QStringLiteral("已完成 · SHA-256 校验通过"),
              t ? t->statusDetail : QString());
        remember(t);
    }

    // ---------- 场景 6：用户期望值错误 → mismatch；removeTask(deleteFile) 删除文件 ----------
    printf("[场景 6] 用户期望值错误（MD5）\n");
    {
        DownloadRequest r;
        r.url = kBase + "/file/h6.bin?size=300000&seed=31";
        r.directory = outDir;
        r.connections = 2;
        QString wrongMd5 = goodMd5;
        wrongMd5[0] = wrongMd5.at(0) == QLatin1Char('0') ? QLatin1Char('1') : QLatin1Char('0');
        r.expectedHash = wrongMd5;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QString target = t ? t->targetPath : QString();
        check("6 taskFinished(ok=false)", w.finished && !w.ok,
              w.finished ? QStringLiteral("ok=true") : QStringLiteral("超时"));
        check("6 状态 Error", t && t->status == TaskStatus::Error,
              t ? statusText(t->status) : QString());
        check("6 hashState=mismatch", t && t->hashState == QLatin1String("mismatch"),
              t ? t->hashState : QString());
        check("6 算法识别为 MD5",
              t && t->hashAlgorithm == QLatin1String("MD5") && t->expectedHash == wrongMd5,
              t ? t->hashAlgorithm + " / " + t->expectedHash : QString());
        check("6 错误信息格式正确",
              t && t->errorText
                  == QStringLiteral("校验失败：MD5 不匹配（期望 %1，实际 %2）")
                         .arg(wrongMd5, goodMd5),
              t ? t->errorText : QString());
        check("6 目标文件存在", !target.isEmpty() && QFileInfo::exists(target), target);
        mgr.removeTask(id, true);
        check("6 removeTask(deleteFile) 删除 mismatch 文件", !QFileInfo::exists(target), target);
    }
    Settings::instance().verifyHash = true;

    // ---------- 场景 7：206 分段下载且带错误 Content-MD5 → 忽略，computed ----------
    printf("[场景 7] 206 带错误 Content-MD5\n");
    {
        DownloadRequest r;
        r.url = kBase + "/file/h7.bin?size=600000&seed=71&digest_206=bad-md5";
        r.directory = outDir;
        r.connections = 2;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        const QByteArray content = makeContent(600000, 71);
        check("7 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("7 确实走了分段（206）", t && t->segments.size() >= 2,
              t ? QString::number(t->segments.size()) : QString());
        check("7 hashState=computed", t && t->hashState == QLatin1String("computed"),
              t ? t->hashState : QString());
        check("7 忽略 206 摘要", t && t->expectedHash.isEmpty() && t->hashAlgorithm.isEmpty(),
              t ? t->expectedHash : QString());
        check("7 md5 正确", t && t->md5 == md5Hex(content), t ? t->md5 : QString());
        check("7 sha256 正确", t && t->sha256 == sha256Hex(content), t ? t->sha256 : QString());
        remember(t);
    }

    // ---------- 场景 8：mismatch 后 redownloadTask → 清空哈希状态重新下载 ----------
    printf("[场景 8] mismatch 后 redownloadTask\n");
    {
        const QByteArray content = makeContent(90000, 23);
        const QString badSha = sha256Hex(content + QByteArray("bad"));
        DownloadTask* before = mgr.findTask(id2);
        check("8 redownload 前期望值来自服务器摘要",
              before && before->expectedHash == badSha && before->expectedHashFromServer,
              before ? before->expectedHash : QString());
        const QString oldTarget = before ? before->targetPath : QString();
        mgr.redownloadTask(id2);
        DownloadTask* t = mgr.findTask(id2);
        check("8 立即清空 hashState", t && t->hashState.isEmpty(),
              t ? t->hashState : QString());
        check("8 立即清空 md5/sha256", t && t->md5.isEmpty() && t->sha256.isEmpty(),
              t ? t->md5 + " / " + t->sha256 : QString());
        check("8 服务器摘要期望值被丢弃",
              t && t->expectedHash.isEmpty() && t->hashAlgorithm.isEmpty()
                  && !t->expectedHashFromServer,
              t ? t->expectedHash + " / " + t->hashAlgorithm : QString());
        check("8 重置下载状态",
              t && !t->probed && t->segments.isEmpty() && t->downloaded == 0,
              t ? QStringLiteral("probed=%1 segs=%2 dl=%3")
                      .arg(t->probed)
                      .arg(t->segments.size())
                      .arg(t->downloaded)
                : QString());
        check("8 重新进入排队/下载",
              t && (t->status == TaskStatus::Queued || t->status == TaskStatus::Probing
                    || t->status == TaskStatus::Downloading),
              t ? statusText(t->status) : QString());

        const WaitResult w = waitForTask(mgr, id2);
        t = mgr.findTask(id2);
        check("8 重新下载后再次完成校验（仍 mismatch）",
              w.finished && !w.ok && t && t->status == TaskStatus::Error
                  && t->hashState == QLatin1String("mismatch"),
              t ? statusText(t->status) + " / " + t->hashState : QString());
        check("8 新响应摘要被重新读取",
              t && t->expectedHash == badSha && t->expectedHashFromServer,
              t ? t->expectedHash + " / " + QString::number(t->expectedHashFromServer) : QString());
        check("8 重新计算哈希正确",
              t && t->md5 == md5Hex(content) && t->sha256 == sha256Hex(content),
              t ? t->sha256 : QString());
        check("8 重新生成目标文件",
              t && !t->targetPath.isEmpty() && t->targetPath != oldTarget
                  && QFileInfo::exists(t->targetPath),
              t ? t->targetPath : QString());
        if (!oldTarget.isEmpty())
            cleanupPaths.append(oldTarget);
        remember(t);
    }

    // ---------- 场景 8b：resumeTask 对 mismatch：文件存在时重新校验，缺失时完整重下 ----------
    printf("[场景 8b] mismatch 后 resumeTask\n");
    {
        // 文件仍在 → 重新校验
        DownloadTask* before = mgr.findTask(id2);
        const QString targetBefore = before ? before->targetPath : QString();
        mgr.resumeTask(id2);
        DownloadTask* t = mgr.findTask(id2);
        check("8b 文件存在时重新校验",
              t && t->status == TaskStatus::Completed
                  && t->hashState == QLatin1String("computing") && t->errorText.isEmpty()
                  && t->statusDetail == QStringLiteral("正在校验 MD5 / SHA-256…"),
              t ? statusText(t->status) + " / " + t->hashState : QString());
        const WaitResult w1 = waitForTask(mgr, id2);
        t = mgr.findTask(id2);
        check("8b 重新校验后仍 mismatch",
              w1.finished && !w1.ok && t && t->status == TaskStatus::Error
                  && t->hashState == QLatin1String("mismatch"),
              t ? statusText(t->status) + " / " + t->hashState : QString());

        // 删除目标文件 → 完整重新下载
        QFile::remove(targetBefore);
        mgr.resumeTask(id2);
        t = mgr.findTask(id2);
        check("8b 文件缺失时重置并重新下载",
              t && !t->probed && t->segments.isEmpty() && t->downloaded == 0
                  && t->md5.isEmpty() && t->sha256.isEmpty() && t->hashState.isEmpty()
                  && (t->status == TaskStatus::Queued || t->status == TaskStatus::Probing
                      || t->status == TaskStatus::Downloading),
              t ? statusText(t->status) + " / " + t->hashState : QString());
        const WaitResult w2 = waitForTask(mgr, id2);
        t = mgr.findTask(id2);
        const QByteArray content = makeContent(90000, 23);
        check("8b 重下后再次校验",
              w2.finished && !w2.ok && t && t->status == TaskStatus::Error
                  && t->hashState == QLatin1String("mismatch")
                  && t->sha256 == sha256Hex(content) && QFileInfo::exists(t->targetPath),
              t ? statusText(t->status) + " / " + t->hashState : QString());
        remember(t);
    }

    // ---------- 场景 8c：用户期望值在重新下载后保留，且不被服务器摘要覆盖 ----------
    printf("[场景 8c] 用户期望值在 redownloadTask 后保留\n");
    {
        DownloadRequest r;
        r.url = kBase + "/norange/h8c.bin?size=300000&seed=31&digest=bad-sha256";
        r.directory = outDir;
        r.expectedHash = spacedUpper(goodSha);
        const QString id = mgr.addRequest(r);
        DownloadTask* added = mgr.findTask(id);
        check("8c 用户期望值标记为非服务器来源",
              added && added->expectedHash == goodSha && !added->expectedHashFromServer,
              added ? added->expectedHash + " / " + QString::number(added->expectedHashFromServer)
                    : QString());
        const WaitResult w1 = waitForTask(mgr, id);
        DownloadTask* t = mgr.findTask(id);
        check("8c 首次完成校验通过（忽略服务器错误摘要）",
              w1.finished && w1.ok && t && t->status == TaskStatus::Completed
                  && t->hashState == QLatin1String("verified")
                  && t->expectedHash == goodSha && !t->expectedHashFromServer,
              t ? statusText(t->status) + " / " + t->hashState + " / " + t->expectedHash
                : QString());
        const QString oldTarget = t ? t->targetPath : QString();
        mgr.redownloadTask(id);
        t = mgr.findTask(id);
        check("8c 重新下载后保留用户期望值与算法",
              t && t->expectedHash == goodSha && t->hashAlgorithm == QLatin1String("SHA-256")
                  && !t->expectedHashFromServer,
              t ? t->expectedHash + " / " + t->hashAlgorithm : QString());
        const WaitResult w2 = waitForTask(mgr, id);
        t = mgr.findTask(id);
        check("8c 重新下载后仍按用户期望值校验通过",
              w2.finished && w2.ok && t && t->status == TaskStatus::Completed
                  && t->hashState == QLatin1String("verified")
                  && t->expectedHash == goodSha && !t->expectedHashFromServer,
              t ? statusText(t->status) + " / " + t->hashState + " / " + t->expectedHash
                : QString());
        if (!oldTarget.isEmpty())
            cleanupPaths.append(oldTarget);
        remember(t);
    }

    // ---------- 场景 9：校验中 hasPendingWork() 为 true ----------
    printf("[场景 9] 校验中 hasPendingWork\n");
    {
        bool observedComputing = false;
        bool pendingWhileComputing = false;
        const QMetaObject::Connection c = QObject::connect(
            &mgr, &DownloadManager::tasksChanged, &app, [&]() {
                for (const DownloadTask& t : mgr.tasks()) {
                    if (t.status == TaskStatus::Completed
                        && t.hashState == QLatin1String("computing")) {
                        observedComputing = true;
                        if (mgr.hasPendingWork())
                            pendingWhileComputing = true;
                    }
                }
            });
        DownloadRequest r;
        r.url = kBase + "/norange/h9.bin?size=150000&seed=91&digest=sha256";
        r.directory = outDir;
        const QString id = mgr.addRequest(r);
        const WaitResult w = waitForTask(mgr, id);
        QObject::disconnect(c);
        DownloadTask* t = mgr.findTask(id);
        check("9 观察到 Completed+computing 状态", observedComputing);
        check("9 校验中 hasPendingWork() 为 true", pendingWhileComputing);
        check("9 校验完成后 taskFinished(ok=true)", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("9 校验完成后 hashState=verified",
              t && t->hashState == QLatin1String("verified"), t ? t->hashState : QString());
        check("9 校验完成后 hasPendingWork() 为 false", !mgr.hasPendingWork());
        remember(t);
    }

    // ---------- 场景 10：loadState 恢复 Completed+computing 并清除陈旧 computing ----------
    printf("[场景 10] loadState 恢复校验中任务\n");
    {
        // 在销毁旧管理器前构造持久化状态：id3 为 Completed+computing，id4 为非完成+陈旧 computing
        if (DownloadTask* t3 = mgr.findTask(id3)) {
            t3->hashState = QStringLiteral("computing");
            t3->statusDetail = QStringLiteral("旧状态");
        }
        if (DownloadTask* t4 = mgr.findTask(id4)) {
            t4->status = TaskStatus::Paused;
            t4->hashState = QStringLiteral("computing");
        }
        for (const DownloadTask& t : mgr.tasks())
            remember(&t);
        mgr.saveState();
        mgrPtr.reset();

        DownloadManager mgr2;
        const WaitResult w = waitForTask(mgr2, id3, 20000, [&]() { mgr2.loadState(); });
        DownloadTask* t3 = mgr2.findTask(id3);
        DownloadTask* t4 = mgr2.findTask(id4);
        check("10 loadState 重新启动校验并完成", w.finished && w.ok,
              w.finished ? QStringLiteral("ok=false") : QStringLiteral("超时"));
        check("10 恢复后 hashState=computed",
              t3 && t3->hashState == QLatin1String("computed"), t3 ? t3->hashState : QString());
        check("10 恢复后哈希正确",
              t3 && t3->md5 == goodMd5 && t3->sha256 == goodSha,
              t3 ? t3->sha256 : QString());
        check("10 恢复后 statusDetail 正确",
              t3 && t3->statusDetail == QStringLiteral("已完成 · MD5 / SHA-256 已计算"),
              t3 ? t3->statusDetail : QString());
        check("10 非完成任务的陈旧 computing 被清除",
              t4 && t4->hashState.isEmpty() && t4->status == TaskStatus::Paused,
              t4 ? statusText(t4->status) + " / " + t4->hashState : QString());
    }

    // ---------- 场景 11：退出时取消进行中的大文件校验，进程迅速退出 ----------
    printf("[场景 11] cancelVerification 取消大文件哈希并等待退出\n");
    {
        const QString bigPath = outDir + QStringLiteral("/cancel-big.bin");
        const qint64 bigSize = 4LL * 1024 * 1024 * 1024; // 4 GiB 稀疏文件
        QFile bf(bigPath);
        const bool opened = bf.open(QIODevice::WriteOnly);
        const bool resized = opened && bf.resize(bigSize);
        if (opened)
            bf.close();
        check("11 创建 4 GiB 稀疏文件", resized && QFileInfo(bigPath).size() == bigSize,
              bigPath);

        const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        QJsonObject o;
        o["id"] = QStringLiteral("cancel-1");
        o["url"] = QStringLiteral("http://example.com/big.bin");
        o["targetPath"] = bigPath;
        o["status"] = QStringLiteral("completed");
        o["hashState"] = QStringLiteral("computing");
        o["size"] = bigSize;
        QJsonArray arr;
        arr.append(o);
        {
            QFile sf(dataDir + QStringLiteral("/tasks.json"));
            const bool sok = sf.open(QIODevice::WriteOnly);
            if (sok)
                sf.write(QJsonDocument(arr).toJson());
            check("11 写入校验中任务状态", sok);
        }

        int finishedSignals = 0;
        {
            DownloadManager mgr3;
            QObject::connect(&mgr3, &DownloadManager::taskFinished, &mgr3,
                             [&finishedSignals](const QString&, bool) { ++finishedSignals; });
            mgr3.loadState();
            DownloadTask* t = mgr3.findTask(QStringLiteral("cancel-1"));
            check("11 loadState 启动校验", t && t->hashState == QLatin1String("computing"),
                  t ? t->hashState : QString());
            QThread::msleep(50); // 让后台线程进入哈希计算

            QElapsedTimer timer;
            timer.start();
            mgr3.cancelVerification();
            const qint64 elapsed = timer.elapsed();
            check("11 cancelVerification 迅速返回", elapsed < 2000,
                  QStringLiteral("%1 ms").arg(elapsed));
            // 幂等：重复调用不应崩溃
            mgr3.cancelVerification();
            QCoreApplication::processEvents();
            t = mgr3.findTask(QStringLiteral("cancel-1"));
            check("11 取消后不触发校验完成回调",
                  t && t->hashState == QLatin1String("computing") && finishedSignals == 0,
                  t ? t->hashState : QString());
        }
        QFile::remove(bigPath);
    }

    // 清理测试下载的文件
    for (const QString& p : cleanupPaths) {
        if (!p.isEmpty() && QFileInfo::exists(p))
            QFile::remove(p);
    }

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
