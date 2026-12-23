#include <QCoreApplication>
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
    int got = 0; QString gotId;
    QObject::connect(&mgr, &DownloadManager::taskAdded, [&](const QString& id) { ++got; gotId = id; });
    DownloadRequest req;
    req.url = QStringLiteral("http://127.0.0.1:18080/file/notify.bin?size=50000&seed=1");
    req.directory = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    const QString id = mgr.addRequest(req);
    printf("addRequest id=%s taskAdded=%d match=%d\n", qPrintable(id), got, gotId == id);
    return (got == 1 && gotId == id && !id.isEmpty()) ? 0 : 1;
}
