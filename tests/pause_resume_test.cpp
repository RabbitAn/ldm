// 暂停/继续核心逻辑测试（不依赖 GUI）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
//   moc-qt5 src/neatdm-linux/src/core/downloadmanager.h -o tests/tmp/moc_downloadmanager.cpp
//   moc-qt5 src/neatdm-linux/src/core/networker.h -o tests/tmp/moc_networker.cpp
//   moc-qt5 src/neatdm-linux/src/core/settings.h -o tests/tmp/moc_settings.cpp
//   moc-qt5 src/neatdm-linux/src/core/hlsrunner.h -o tests/tmp/moc_hlsrunner.cpp
//   g++ -std=c++17 -fPIC -I src/neatdm-linux/src -I tests/tmp $(pkg-config --cflags Qt5Core Qt5Network) \
//       tests/pause_resume_test.cpp tests/tmp/moc_*.cpp src/neatdm-linux/src/core/*.cpp \
//       $(pkg-config --libs Qt5Core Qt5Network) -lcrypto -o tests/tmp/pause_resume_test
// 运行：需要 testserver.py 在 18080 端口运行，并设置 TEST_OUT 与 XDG_* 指向临时目录。
#include <QCoreApplication>
#include <QTimer>
#include <cstdio>

#include "core/downloadmanager.h"
#include "core/settings.h"

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("NeatDM"));
    QCoreApplication::setApplicationName(QStringLiteral("neatdm-linux"));
    Settings::instance().load();

    DownloadManager mgr;
    DownloadRequest req;
    req.url = QStringLiteral("http://127.0.0.1:18080/slow/p.bin?size=2000000&rate=262144&seed=11");
    req.connections = 2;
    req.directory = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    const QString id = mgr.addRequest(req);
    printf("id=%s\n", qPrintable(id));

    int fails = 0;
    auto check = [&fails](const char* name, bool cond, const QString& detail = QString()) {
        if (cond) {
            printf("  PASS  %s\n", name);
        } else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
        fflush(stdout);
    };

    qint64 pausedAt = 0;
    qint64 stableAt = 0;

    QTimer::singleShot(1600, [&]() {
        DownloadTask* t = mgr.findTask(id);
        check("下载进行中", t && t->status == TaskStatus::Downloading, t ? statusText(t->status) : "null");
        check("已有进度", t && t->downloaded > 0, t ? QString::number(t->downloaded) : "");
        mgr.pauseTask(id);
        t = mgr.findTask(id);
        pausedAt = t ? t->downloaded : 0;
        check("状态变为已暂停", t && t->status == TaskStatus::Paused, t ? statusText(t->status) : "");
        QTimer::singleShot(400, [&]() {
            DownloadTask* t2 = mgr.findTask(id);
            stableAt = t2 ? t2->downloaded : -1;
            QTimer::singleShot(600, [&]() {
                DownloadTask* t3 = mgr.findTask(id);
                const qint64 dl = t3 ? t3->downloaded : -2;
                check("暂停后进度不再增长", dl == stableAt,
                      QStringLiteral("%1 -> %2").arg(stableAt).arg(dl));
                check("暂停时未下载完", dl > 0 && dl < 2000000, QString::number(dl));
                printf("  paused at %lld / 2000000\n", static_cast<long long>(dl));
                mgr.resumeTask(id);
                DownloadTask* t4 = mgr.findTask(id);
                check("继续后重新进入队列/下载", t4 && (t4->status == TaskStatus::Queued
                                                 || t4->status == TaskStatus::Probing
                                                 || t4->status == TaskStatus::Downloading),
                      t4 ? statusText(t4->status) : "");
            });
        });
    });

    QTimer* poll = new QTimer(&app);
    QObject::connect(poll, &QTimer::timeout, [&]() {
        if (pausedAt == 0 || stableAt == 0)
            return;
        DownloadTask* t = mgr.findTask(id);
        if (!t)
            return;
        if (t->status == TaskStatus::Completed) {
            poll->stop();
            check("继续后下载完成", true);
            printf("  target=%s size=%lld\n", qPrintable(t->targetPath),
                   static_cast<long long>(t->size));
            QTimer::singleShot(300, &app, [&]() { app.exit(fails ? 1 : 0); });
        } else if (t->status == TaskStatus::Error) {
            poll->stop();
            check("继续后下载完成", false, t->errorText);
            app.exit(1);
        }
    });
    poll->start(100);

    QTimer::singleShot(30000, [&]() {
        check("超时未完成", false);
        app.exit(1);
    });
    return app.exec();
}
