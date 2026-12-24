#include <QApplication>
#include <QGuiApplication>
#include <QCommandLineParser>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QTimer>
#include <cstdio>

#include "core/downloadmanager.h"
#include "core/settings.h"
#include "ext/websocketserver.h"
#include "ui/mainwindow.h"
#include "ui/theme.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("NeatDM"));
    QCoreApplication::setApplicationName(QStringLiteral("neatdm-linux"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QGuiApplication::setDesktopFileName(QStringLiteral("neatdm-linux"));
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        app.setStyle(fusion);
    Theme::apply(app);
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Neat Download Manager for Linux —— 兼容 NDM 浏览器扩展的下载器"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption addOpt(QStringLiteral("add"), QStringLiteral("直接添加下载地址"),
                              QStringLiteral("url"));
    QCommandLineOption dirOpt(QStringLiteral("dir"), QStringLiteral("保存目录"),
                              QStringLiteral("dir"));
    QCommandLineOption fileOpt(QStringLiteral("file"), QStringLiteral("文件名"),
                               QStringLiteral("name"));
    QCommandLineOption connOpt(QStringLiteral("connections"), QStringLiteral("连接数"),
                               QStringLiteral("n"));
    QCommandLineOption headlessOpt(QStringLiteral("headless"), QStringLiteral("不显示界面"));
    QCommandLineOption quitOpt(QStringLiteral("quit-when-done"),
                               QStringLiteral("所有任务完成后退出（配合 --headless）"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"),
                               QStringLiteral("启动后截图保存并退出（测试用）"),
                               QStringLiteral("file"));
    QCommandLineOption minOpt(QStringLiteral("minimized"), QStringLiteral("启动后隐藏主窗口"));
    parser.addOptions({addOpt, dirOpt, fileOpt, connOpt, headlessOpt, quitOpt, shotOpt, minOpt});
    parser.addPositionalArgument(QStringLiteral("url"), QStringLiteral("下载地址（可选）"),
                                 QStringLiteral("[url]"));
    parser.process(app);

    Settings::instance().load();

    DownloadManager mgr;
    ExtensionServer server;
    {
        const Settings& st = Settings::instance();
        server.setPanelSettings(st.chromePanel, st.foxPanel, st.edgePanel);
    }

    QObject::connect(&server, &ExtensionServer::downloadRequested, &mgr,
                     [&mgr](const DownloadRequest& req) { mgr.addRequest(req); });
    QObject::connect(&mgr, &DownloadManager::tasksChanged, &server, [&mgr, &server]() {
        server.setWaiting(mgr.hasActiveBrowserTasks());
    });

    if (!server.start(10007)) {
        std::fprintf(stderr, "[neatdm-linux] 警告：无法监听 127.0.0.1:10007（端口被占用？）\n");
    }

    mgr.loadState();

    QString addUrl = parser.value(addOpt);
    if (addUrl.isEmpty() && !parser.positionalArguments().isEmpty())
        addUrl = parser.positionalArguments().first();
    auto addFromCli = [&]() {
        if (addUrl.isEmpty())
            return;
        DownloadRequest req;
        req.url = addUrl;
        req.directory = parser.value(dirOpt);
        req.fileNameHint = parser.value(fileOpt);
        req.connections = parser.value(connOpt).toInt();
        req.origin = QStringLiteral("user");
        mgr.addRequest(req);
    };

    if (parser.isSet(headlessOpt)) {
        addFromCli();
        if (parser.isSet(quitOpt)) {
            auto checkDone = [&mgr, &app]() {
                if (!mgr.hasPendingWork())
                    QTimer::singleShot(200, &app, &QCoreApplication::quit);
            };
            QObject::connect(&mgr, &DownloadManager::tasksChanged, &app,
                             [checkDone]() { checkDone(); });
            QTimer::singleShot(150, &app, [checkDone]() { checkDone(); });
        }
        return app.exec();
    }

    MainWindow w(&mgr, &server);
    addFromCli();
    if (parser.isSet(minOpt) && QSystemTrayIcon::isSystemTrayAvailable())
        w.hide();
    else
        w.show();

    const QString shot = parser.value(shotOpt);
    if (!shot.isEmpty()) {
        QTimer::singleShot(1500, &w, [&w, &app, shot]() {
            w.grab().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
