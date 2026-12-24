#pragma once

#include <QObject>
#include <QString>

// 全局设置（对应 NDM 的配置键）
class Settings : public QObject
{
    Q_OBJECT
public:
    static Settings& instance();

    void load();
    void save();

    QString downloadDirectory;
    QString tempDirectory;

    int maxConnections = 8;      // MaxConnections：单任务最大连接数
    int connectionsAtOnce = 3;   // ConnectionsAtOnce：同时下载的任务数
    qint64 bandwidthLimit = 0;   // BandWidthLimit：全局限速（字节/秒），0 不限
    bool useUAgent = true;       // UseUAgent：发送自定义 User-Agent
    QString defaultAgent;        // DefaultAgent

    int proxyType = 0;           // 0 无，1 HTTP，2 SOCKS5
    QString proxyAddress;
    int proxyPort = 0;
    QString proxyUser;
    QString proxyPassword;

    bool chromePanel = true;     // ChromePanel：ShowPanelChrome
    bool foxPanel = true;        // FoxPanel：ShowPanelFox
    bool edgePanel = true;       // EdgePanel：ShowPanelEdge
    bool completionDialog = false; // CompletionDialog

    bool minimizeToTray = true;
    bool autoStart = false; // AppAutoStart：开机自启

    QString themeMode = QStringLiteral("system"); // ThemeMode：system / light / dark
    bool verifyHash = true;                       // VerifyHash：下载完成后校验 MD5 / SHA-256

    QString configFilePath() const;

signals:
    void changed();

private:
    Settings();
    Q_DISABLE_COPY(Settings)
};
