// HLS 暂停/续传测试（不依赖 GUI）。编译：在仓库根目录执行
//   mkdir -p tests/tmp
//   moc-qt5 src/neatdm-linux/src/core/downloadmanager.h -o tests/tmp/moc_downloadmanager.cpp
//   moc-qt5 src/neatdm-linux/src/core/networker.h -o tests/tmp/moc_networker.cpp
//   moc-qt5 src/neatdm-linux/src/core/settings.h -o tests/tmp/moc_settings.cpp
//   moc-qt5 src/neatdm-linux/src/core/hlsrunner.h -o tests/tmp/moc_hlsrunner.cpp
//   g++ -std=c++17 -fPIC -I src/neatdm-linux/src -I tests/tmp $(pkg-config --cflags Qt5Core Qt5Network) \
//       tests/hls_pause_test.cpp tests/tmp/moc_*.cpp src/neatdm-linux/src/core/*.cpp \
//       $(pkg-config --libs Qt5Core Qt5Network) -lcrypto -o tests/tmp/hls_pause_test
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <cstdio>
#include "core/downloadmanager.h"
#include "core/settings.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NeatDM");
    QCoreApplication::setApplicationName("neatdm-linux");
    Settings::instance().load();
    DownloadManager mgr;
    DownloadRequest req;
    req.url = QStringLiteral("http://127.0.0.1:18080/hls/slow.m3u8");
    req.type = QStringLiteral("hls");
    req.description = QStringLiteral("Slow HLS");
    req.connections = 2;
    req.directory = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    const QString id = mgr.addRequest(req);
    int fails = 0;
    auto check = [&](const char* n, bool c, const QString& d = QString()) {
        if (c) printf("  PASS  %s\n", n);
        else { ++fails; printf("  FAIL  %s  %s\n", n, qPrintable(d)); }
        fflush(stdout);
    };
    int phase = 0; qint64 pausedDone = -1, pausedBytes = -1;
    QTimer* poll = new QTimer(&app);
    QObject::connect(poll, &QTimer::timeout, [&]() {
        DownloadTask* t = mgr.findTask(id);
        if (!t) return;
        if (phase == 0 && t->status == TaskStatus::Downloading && t->hlsPartsDone >= 1 && t->hlsParts.size() == 6) {
            mgr.pauseTask(id);
            pausedDone = t->hlsPartsDone; pausedBytes = t->downloaded;
            check("暂停成功", t->status == TaskStatus::Paused, statusText(t->status));
            phase = 1;
            QTimer::singleShot(1200, [&]() {
                DownloadTask* t2 = mgr.findTask(id);
                check("暂停后分片数不再增长", t2 && t2->hlsPartsDone == pausedDone,
                      QStringLiteral("%1 -> %2").arg(pausedDone).arg(t2 ? t2->hlsPartsDone : -1));
                check("暂停时未下完", pausedDone < 6, QString::number(pausedDone));
                printf("  paused at parts=%lld bytes=%lld\n", static_cast<long long>(pausedDone),
                       static_cast<long long>(pausedBytes));
                mgr.resumeTask(id);
                phase = 2;
            });
        } else if (phase == 2 && t->status == TaskStatus::Completed) {
            poll->stop();
            check("继续后完成", true);
            check("大小等于实际字节", t->size == 6LL * 150000, QString::number(t->size));
            QTimer::singleShot(300, &app, [&]() { app.exit(fails ? 1 : 0); });
        } else if (phase == 2 && t->status == TaskStatus::Error) {
            poll->stop();
            check("继续后完成", false, t->errorText);
            app.exit(1);
        }
    });
    poll->start(50);
    QTimer::singleShot(40000, [&]() { check("超时", false); app.exit(1); });
    return app.exec();
}
