#include "autostart.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

QString autostartFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/autostart/neatdm-linux.desktop");
}

bool isAutostartEnabled()
{
    return QFile::exists(autostartFilePath());
}

bool setAutostartEnabled(bool on, const QString& exePath)
{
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
}
