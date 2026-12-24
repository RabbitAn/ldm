#include "settings.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

Settings::Settings()
{
    defaultAgent = QStringLiteral(
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/107.0.0.0 Safari/537.36");
    downloadDirectory = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadDirectory.isEmpty())
        downloadDirectory = QDir::homePath() + QStringLiteral("/Downloads");
    tempDirectory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                    + QStringLiteral("/temp");
}

Settings& Settings::instance()
{
    static Settings s;
    return s;
}

QString Settings::configFilePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
           + QStringLiteral("/config.ini");
}

void Settings::load()
{
    QSettings s(configFilePath(), QSettings::IniFormat);
    downloadDirectory = s.value("DownloadDirectory", downloadDirectory).toString();
    tempDirectory = s.value("TempDirectory", tempDirectory).toString();
    maxConnections = qBound(1, s.value("MaxConnections", maxConnections).toInt(), 32);
    connectionsAtOnce = qBound(1, s.value("ConnectionsAtOnce", connectionsAtOnce).toInt(), 16);
    bandwidthLimit = qMax<qint64>(0, s.value("BandWidthLimit", bandwidthLimit).toLongLong());
    useUAgent = s.value("UseUAgent", useUAgent).toBool();
    defaultAgent = s.value("DefaultAgent", defaultAgent).toString();
    proxyType = qBound(0, s.value("_ProxyType", proxyType).toInt(), 2);
    proxyAddress = s.value("_ProxyAddress", proxyAddress).toString();
    proxyPort = s.value("_ProxyPort", proxyPort).toInt();
    proxyUser = s.value("_UserName", proxyUser).toString();
    proxyPassword = s.value("_PassWord", proxyPassword).toString();
    chromePanel = s.value("ChromePanel", chromePanel).toBool();
    foxPanel = s.value("FoxPanel", foxPanel).toBool();
    edgePanel = s.value("EdgePanel", edgePanel).toBool();
    completionDialog = s.value("CompletionDialog", completionDialog).toBool();
    minimizeToTray = s.value("MinimizeToTray", minimizeToTray).toBool();
    autoStart = s.value("AppAutoStart", autoStart).toBool();
    themeMode = s.value("ThemeMode", themeMode).toString().trimmed().toLower();
    if (themeMode != QLatin1String("light") && themeMode != QLatin1String("dark"))
        themeMode = QStringLiteral("system");
    verifyHash = s.value("VerifyHash", verifyHash).toBool();
}

void Settings::save()
{
    QSettings s(configFilePath(), QSettings::IniFormat);
    s.setValue("DownloadDirectory", downloadDirectory);
    s.setValue("TempDirectory", tempDirectory);
    s.setValue("MaxConnections", maxConnections);
    s.setValue("ConnectionsAtOnce", connectionsAtOnce);
    s.setValue("BandWidthLimit", bandwidthLimit);
    s.setValue("UseUAgent", useUAgent);
    s.setValue("DefaultAgent", defaultAgent);
    s.setValue("_ProxyType", proxyType);
    s.setValue("_ProxyAddress", proxyAddress);
    s.setValue("_ProxyPort", proxyPort);
    s.setValue("_UserName", proxyUser);
    s.setValue("_PassWord", proxyPassword);
    s.setValue("ChromePanel", chromePanel);
    s.setValue("FoxPanel", foxPanel);
    s.setValue("EdgePanel", edgePanel);
    s.setValue("CompletionDialog", completionDialog);
    s.setValue("MinimizeToTray", minimizeToTray);
    s.setValue("AppAutoStart", autoStart);
    s.setValue("ThemeMode", themeMode);
    s.setValue("VerifyHash", verifyHash);
    s.sync();
    emit changed();
}
