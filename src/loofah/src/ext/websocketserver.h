#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include "core/downloadrequest.h"

class QTcpServer;
class QTcpSocket;

// 兼容官方 NDM 浏览器扩展的 WebSocket 服务端
// 监听 127.0.0.1:10007，路径 /download，子协议 neatextension.v1
class ExtensionServer : public QObject
{
    Q_OBJECT
public:
    explicit ExtensionServer(QObject* parent = nullptr);
    ~ExtensionServer() override;

    bool start(quint16 port = 10007);
    quint16 port() const;
    bool isListening() const;
    int clientCount() const { return m_clients.size(); }

    void setWaiting(bool waiting);
    bool waiting() const { return m_waiting; }

    // 更新媒体面板开关并广播 ShowPanel* 消息
    void setPanelSettings(bool chrome, bool fox, bool edge);

    void broadcastText(const QString& text);

signals:
    void downloadRequested(const DownloadRequest& req);
    void clientCountChanged();

private slots:
    void onNewConnection();

private:
    struct Client {
        QTcpSocket* sock = nullptr;
        QByteArray buf;
        bool handshakeDone = false;
        QByteArray frag;
        int fragOpcode = -1;
        bool closeSent = false;
    };

    void onReadyRead(Client* c);
    void onDisconnected(Client* c);
    bool processHandshake(Client* c);
    void processFrames(Client* c);
    void handleTextMessage(const QString& text);
    void sendInitial(Client* c);
    void sendText(Client* c, const QString& text);
    void sendFrame(Client* c, quint8 opcode, const QByteArray& payload);
    void dropClient(Client* c);

    static DownloadRequest parseMessage(const QString& text, bool* ok);

    QTcpServer* m_server = nullptr;
    QList<Client*> m_clients;
    bool m_waiting = false;
    bool m_chrome = true;
    bool m_fox = true;
    bool m_edge = true;
};
