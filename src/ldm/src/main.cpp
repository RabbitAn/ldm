#include <QApplication>
#include <QDir>
#include <QGuiApplication>
#include <QCommandLineParser>
#include <QLocalServer>
#include <QSslSocket>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QStringList>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QTimer>
#include <cstdio>
#if defined(Q_OS_UNIX)
#include <unistd.h>
#endif

#include "core/downloadmanager.h"
#include "core/migration.h"
#include "core/settings.h"
#include "ext/websocketserver.h"
#include "ui/mainwindow.h"
#include "ui/theme.h"

int main(int argc, char** argv)
{
#if defined(Q_OS_LINUX)
    // 兼容 Debian/Ubuntu 的 Qt5 平台插件路径：仅加入实际存在的目录，已有 QT_PLUGIN_PATH 追加保留
    {
        QStringList pluginDirs;
        const QStringList candidates = {
            QStringLiteral("/usr/lib/x86_64-linux-gnu/qt5/plugins"),
            QStringLiteral("/usr/lib/aarch64-linux-gnu/qt5/plugins"),
            QStringLiteral("/usr/lib/qt5/plugins"),
        };
        for (const QString& dir : candidates) {
            if (QDir(dir).exists())
                pluginDirs << dir;
        }
        const QByteArray existing = qgetenv("QT_PLUGIN_PATH");
        if (!existing.isEmpty())
            pluginDirs << QString::fromLocal8Bit(existing);
        if (!pluginDirs.isEmpty())
            qputenv("QT_PLUGIN_PATH", pluginDirs.join(QLatin1Char(':')).toLocal8Bit());
    }
#endif
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("LDM"));
    QCoreApplication::setApplicationName(QStringLiteral("ldm"));
    QCoreApplication::setApplicationVersion(QStringLiteral("3.0.0"));
#if defined(Q_OS_LINUX)
    QGuiApplication::setDesktopFileName(QStringLiteral("ldm"));
#endif
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        app.setStyle(fusion);
    app.setQuitOnLastWindowClosed(false);
    if (!QSslSocket::supportsSsl())
        std::fprintf(stderr, "[ldm] 警告：TLS 后端不可用（OpenSSL 1.1 运行库未加载），HTTPS 下载会失败。\n");

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("LDM —— 兼容 NDM 浏览器扩展的跨平台下载器"));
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

    // 单实例保护：同一用户只允许一个 LDM 进程，重复启动时唤醒已有窗口后退出
#if defined(Q_OS_UNIX)
    const QString instanceName = QStringLiteral("ldm-%1").arg(static_cast<qulonglong>(getuid()));
#else
    const QString userName = qEnvironmentVariable("USERNAME");
    const QString instanceName = QStringLiteral("ldm-%1")
                                     .arg(userName.isEmpty() ? QStringLiteral("user") : userName);
#endif
    QString lockDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (lockDir.isEmpty())
        lockDir = QDir::tempPath();
    QLockFile instanceLock(lockDir + QLatin1Char('/') + instanceName + QStringLiteral(".lock"));
#if defined(Q_OS_WIN)
    const QString socketPath = instanceName; // Windows 本地套接字即命名管道名
#else
    const QString socketPath = lockDir + QLatin1Char('/') + instanceName + QStringLiteral(".sock");
#endif
    if (!instanceLock.tryLock(0)) {
        QLocalSocket sock;
        sock.connectToServer(socketPath);
        if (sock.waitForConnected(500)) {
            sock.write("show");
            sock.flush();
            sock.waitForBytesWritten(500);
            sock.disconnectFromServer();
        }
        return 0;
    }
    QLocalServer instanceServer;
    QLocalServer::removeServer(socketPath);
    if (!instanceServer.listen(socketPath))
        std::fprintf(stderr, "[ldm] 警告：无法创建单实例唤醒服务：%s\n",
                     qPrintable(instanceServer.errorString()));

    // 旧版数据与自启迁移：在加载配置之前执行，失败仅告警并继续启动
    const Migration::Result migration = Migration::migrateIfNeeded();
    for (const QString& warning : migration.warnings)
        std::fprintf(stderr, "[ldm] 警告：旧版数据迁移失败：%s\n", qPrintable(warning));

    Settings::instance().load();
    Theme::setMode(Theme::modeFromString(Settings::instance().themeMode));
    Theme::apply(app);

    DownloadManager mgr;
    // 退出时在 QApplication 销毁前取消并等待后台哈希计算，避免大文件校验阻塞进程退出
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &mgr,
                     &DownloadManager::cancelVerification);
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
        std::fprintf(stderr, "[ldm] 警告：无法监听 127.0.0.1:10007（端口被占用？）\n");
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
    // 设置保存后立即重新应用主题，并刷新顶层窗口、自绘图标与托盘图标
    QObject::connect(&Settings::instance(), &Settings::changed, &app, [&app, &w]() {
        const Settings& st = Settings::instance();
        const Theme::Mode newMode = Theme::modeFromString(st.themeMode);
        if (newMode != Theme::mode()) {
            // 仅模式变化时重新解析系统主题（System 模式下会查询门户），setMode 已包含 apply 与刷新
            Theme::setMode(newMode);
        } else {
            // 模式未变：直接应用一次当前令牌，避免 System 模式下每次保存都阻塞查询门户
            Theme::apply(app);
            const auto widgets = QApplication::topLevelWidgets();
            for (QWidget* widget : widgets) {
                if (widget)
                    widget->update();
            }
        }
        w.onThemeChanged();
    });
    QObject::connect(&instanceServer, &QLocalServer::newConnection, &app, [&]() {
        while (QLocalSocket* s = instanceServer.nextPendingConnection()) {
            QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            s->waitForReadyRead(100);
            const QByteArray msg = s->readAll();
            s->disconnectFromServer();
            if (msg.startsWith("show"))
                w.showFromSecondInstance();
        }
    });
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
