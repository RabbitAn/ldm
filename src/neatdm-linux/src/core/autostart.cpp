#include "autostart.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#if defined(Q_OS_WIN)
#include <QSettings>
#endif

QString autostartFilePath()
{
#if defined(Q_OS_WIN)
    // Windows 自启写入注册表 Run 键
    return QStringLiteral("Run\\NeatDM");
#elif defined(Q_OS_MACOS)
    // macOS 自启写入用户 LaunchAgents plist
    return QDir::homePath()
           + QStringLiteral("/Library/LaunchAgents/com.neatdm.neatdm-linux.plist");
#else
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/autostart/neatdm-linux.desktop");
#endif
}

bool isAutostartEnabled()
{
#if defined(Q_OS_WIN)
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    return reg.contains(QStringLiteral("NeatDM"));
#else
    return QFile::exists(autostartFilePath());
#endif
}

bool setAutostartEnabled(bool on, const QString& exePath)
{
#if defined(Q_OS_WIN)
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    if (on)
        reg.setValue(QStringLiteral("NeatDM"),
                     QStringLiteral("\"%1\" --minimized").arg(QDir::toNativeSeparators(exePath)));
    else
        reg.remove(QStringLiteral("NeatDM"));
    reg.sync();
    return reg.status() == QSettings::NoError;
#elif defined(Q_OS_MACOS)
    const QString path = autostartFilePath();
    if (!on) {
        if (!QFile::exists(path))
            return true;
        return QFile::remove(path);
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    const QString content = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "    <key>Label</key>\n"
        "    <string>com.neatdm.neatdm-linux</string>\n"
        "    <key>ProgramArguments</key>\n"
        "    <array>\n"
        "        <string>%1</string>\n"
        "        <string>--minimized</string>\n"
        "    </array>\n"
        "    <key>RunAtLoad</key>\n"
        "    <true/>\n"
        "</dict>\n"
        "</plist>\n").arg(exePath.toHtmlEscaped());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QByteArray data = content.toUtf8();
    if (f.write(data) != data.size())
        return false;
    f.close();
    return true;
#else
    const QString path = autostartFilePath();
    if (!on) {
        if (!QFile::exists(path))
            return true;
        return QFile::remove(path);
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    const QString content = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Neat Download Manager for Linux\n"
        "Exec=\"%1\" --minimized\n"
        "Terminal=false\n"
        "X-GNOME-Autostart-enabled=true\n").arg(exePath);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QByteArray data = content.toUtf8();
    if (f.write(data) != data.size())
        return false;
    f.close();
    return true;
#endif
}
