#include "websocketserver.h"

#include <QCryptographicHash>
#include <QHostAddress>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>

namespace {
const char kWebSocketGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
constexpr quint64 kMaxMessageSize = 4 * 1024 * 1024; // 4MB 上限
} // namespace

ExtensionServer::ExtensionServer(QObject* parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &ExtensionServer::onNewConnection);
}

ExtensionServer::~ExtensionServer()
{
    for (Client* c : m_clients) {
        if (c->sock)
            c->sock->deleteLater();
        delete c;
    }
    m_clients.clear();
}

bool ExtensionServer::start(quint16 port)
{
    if (m_server->isListening())
        return true;
    return m_server->listen(QHostAddress::LocalHost, port);
}

quint16 ExtensionServer::port() const
{
    return m_server->serverPort();
}

bool ExtensionServer::isListening() const
{
    return m_server->isListening();
}

void ExtensionServer::onNewConnection()
{
    while (QTcpSocket* sock = m_server->nextPendingConnection()) {
        Client* c = new Client;
        c->sock = sock;
        m_clients.append(c);
        connect(sock, &QTcpSocket::readyRead, this, [this, c]() { onReadyRead(c); });
        connect(sock, &QTcpSocket::disconnected, this, [this, c]() { onDisconnected(c); });
        emit clientCountChanged();
    }
}

void ExtensionServer::dropClient(Client* c)
{
    if (!c)
        return;
    if (c->sock) {
        c->sock->disconnect(this);
        c->sock->abort();
        c->sock->deleteLater();
        c->sock = nullptr;
    }
    m_clients.removeOne(c);
    delete c;
    emit clientCountChanged();
}

void ExtensionServer::onDisconnected(Client* c)
{
    if (c->sock) {
        c->sock->disconnect(this);
        c->sock->deleteLater();
        c->sock = nullptr;
    }
    m_clients.removeOne(c);
    delete c;
    emit clientCountChanged();
}

void ExtensionServer::onReadyRead(Client* c)
{
    if (!c || !c->sock)
        return;
    c->buf += c->sock->readAll();
    if (!c->handshakeDone) {
        if (!processHandshake(c))
            return;
    }
    if (c->handshakeDone)
        processFrames(c);
}

bool ExtensionServer::processHandshake(Client* c)
{
    const int idx = c->buf.indexOf("\r\n\r\n");
    if (idx < 0) {
        if (c->buf.size() > 64 * 1024) {
            dropClient(c);
        }
        return false;
    }
    const QByteArray head = c->buf.left(idx);
    c->buf.remove(0, idx + 4);

    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty()) {
        dropClient(c);
        return false;
    }
    QByteArray first = lines.first();
    first = first.trimmed();
    const QList<QByteArray> parts = first.split(' ');
    if (parts.size() < 2) {
        dropClient(c);
        return false;
    }
    const QByteArray path = parts.at(1);
    if (path != "/download" && path != "/") {
        c->sock->write("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
        c->sock->flush();
        c->sock->disconnectFromHost();
        return false;
    }

    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        QByteArray line = lines.at(i);
        if (line.endsWith('\r'))
            line.chop(1);
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        const QByteArray name = line.left(colon).trimmed().toLower();
        const QByteArray value = line.mid(colon + 1).trimmed();
        headers.insert(name, value);
    }

    const QByteArray key = headers.value("sec-websocket-key");
    if (key.isEmpty()) {
        c->sock->write("HTTP/1.1 400 Bad Request\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
        c->sock->flush();
        c->sock->disconnectFromHost();
        return false;
    }
    const QByteArray accept =
        QCryptographicHash::hash(key + kWebSocketGuid, QCryptographicHash::Sha1).toBase64();

    QByteArray resp;
    resp += "HTTP/1.1 101 Switching Protocols\r\n";
    resp += "Upgrade: websocket\r\n";
    resp += "Connection: Upgrade\r\n";
    resp += "Sec-WebSocket-Accept: " + accept + "\r\n";
    if (headers.contains("sec-websocket-protocol"))
        resp += "Sec-WebSocket-Protocol: neatextension.v1\r\n";
    resp += "\r\n";
    c->sock->write(resp);
    c->sock->flush();

    c->handshakeDone = true;
    sendInitial(c);
    return true;
}

void ExtensionServer::sendInitial(Client* c)
{
    // 与 NDM 一致：先发版本串，再按状态发 waiting 和三个面板开关
    sendText(c, QStringLiteral("WinVersion1424"));
    if (m_waiting)
        sendText(c, QStringLiteral("waiting"));
    sendText(c, QStringLiteral("ShowPanelChrome=%1").arg(m_chrome ? 1 : 0));
    sendText(c, QStringLiteral("ShowPanelFox=%1").arg(m_fox ? 1 : 0));
    sendText(c, QStringLiteral("ShowPanelEdge=%1").arg(m_edge ? 1 : 0));
}

void ExtensionServer::sendText(Client* c, const QString& text)
{
    sendFrame(c, 0x1, text.toUtf8());
}

void ExtensionServer::sendFrame(Client* c, quint8 opcode, const QByteArray& payload)
{
    if (!c || !c->sock)
        return;
    QByteArray frame;
    frame.append(static_cast<char>(0x80 | (opcode & 0x0f)));
    const quint64 len = static_cast<quint64>(payload.size());
    if (len < 126) {
        frame.append(static_cast<char>(len));
    } else if (len <= 0xFFFF) {
        frame.append(static_cast<char>(126));
        frame.append(static_cast<char>((len >> 8) & 0xFF));
        frame.append(static_cast<char>(len & 0xFF));
    } else {
        frame.append(static_cast<char>(127));
        for (int i = 7; i >= 0; --i)
            frame.append(static_cast<char>((len >> (8 * i)) & 0xFF));
    }
    frame.append(payload);
    c->sock->write(frame);
    c->sock->flush();
}

void ExtensionServer::broadcastText(const QString& text)
{
    for (Client* c : m_clients) {
        if (c->handshakeDone)
            sendText(c, text);
    }
}

void ExtensionServer::setWaiting(bool waiting)
{
    if (m_waiting == waiting)
        return;
    m_waiting = waiting;
    broadcastText(m_waiting ? QStringLiteral("waiting") : QStringLiteral("nowaiting"));
}

void ExtensionServer::setPanelSettings(bool chrome, bool fox, bool edge)
{
    const bool changed = (chrome != m_chrome) || (fox != m_fox) || (edge != m_edge);
    m_chrome = chrome;
    m_fox = fox;
    m_edge = edge;
    if (!changed)
        return;
    broadcastText(QStringLiteral("ShowPanelChrome=%1").arg(m_chrome ? 1 : 0));
    broadcastText(QStringLiteral("ShowPanelFox=%1").arg(m_fox ? 1 : 0));
    broadcastText(QStringLiteral("ShowPanelEdge=%1").arg(m_edge ? 1 : 0));
}

void ExtensionServer::processFrames(Client* c)
{
    for (;;) {
        if (c->buf.size() < 2)
            break;
        const quint8 b0 = static_cast<quint8>(c->buf.at(0));
        const quint8 b1 = static_cast<quint8>(c->buf.at(1));
        const bool fin = (b0 & 0x80) != 0;
        const quint8 opcode = b0 & 0x0f;
        const bool masked = (b1 & 0x80) != 0;
        quint64 len = b1 & 0x7f;
        int pos = 2;
        if (len == 126) {
            if (c->buf.size() < pos + 2)
                break;
            len = (static_cast<quint8>(c->buf.at(pos)) << 8)
                  | static_cast<quint8>(c->buf.at(pos + 1));
            pos += 2;
        } else if (len == 127) {
            if (c->buf.size() < pos + 8)
                break;
            len = 0;
            for (int i = 0; i < 8; ++i)
                len = (len << 8) | static_cast<quint8>(c->buf.at(pos + i));
            pos += 8;
        }
        if (len > kMaxMessageSize) {
            dropClient(c);
            return;
        }
        QByteArray mask;
        if (masked) {
            if (c->buf.size() < pos + 4)
                break;
            mask = c->buf.mid(pos, 4);
            pos += 4;
        }
        if (static_cast<quint64>(c->buf.size()) < static_cast<quint64>(pos) + len)
            break;
        QByteArray payload = c->buf.mid(pos, static_cast<int>(len));
        c->buf.remove(0, pos + static_cast<int>(len));
        if (masked) {
            for (int i = 0; i < payload.size(); ++i)
                payload[i] = static_cast<char>(payload.at(i) ^ mask.at(i % 4));
        }

        if (opcode == 0x8) { // close
            if (!c->closeSent) {
                sendFrame(c, 0x8, payload.left(2));
                c->closeSent = true;
            }
            c->sock->flush();
            c->sock->disconnectFromHost();
            return;
        } else if (opcode == 0x9) { // ping
            sendFrame(c, 0xA, payload);
        } else if (opcode == 0xA) { // pong
            // ignore
        } else if (opcode == 0x1 || opcode == 0x2) { // text / binary
            if (fin) {
                if (opcode == 0x1)
                    handleTextMessage(QString::fromUtf8(payload));
            } else {
                c->frag = payload;
                c->fragOpcode = opcode;
            }
        } else if (opcode == 0x0) { // continuation
            c->frag += payload;
            if (c->frag.size() > static_cast<int>(kMaxMessageSize)) {
                dropClient(c);
                return;
            }
            if (fin) {
                if (c->fragOpcode == 0x1)
                    handleTextMessage(QString::fromUtf8(c->frag));
                c->frag.clear();
                c->fragOpcode = -1;
            }
        }
    }
}

void ExtensionServer::handleTextMessage(const QString& text)
{
    bool ok = false;
    const DownloadRequest req = parseMessage(text, &ok);
    if (ok && !req.url.isEmpty())
        emit downloadRequested(req);
}

DownloadRequest ExtensionServer::parseMessage(const QString& text, bool* ok)
{
    DownloadRequest r;
    *ok = false;

    QString body = text;
    QByteArray postData;
    bool hasPostData = false;
    static const QString kMarker = QStringLiteral("__0NeatPostData9__:");
    const int pd = text.indexOf(kMarker);
    if (pd >= 0) {
        postData = text.mid(pd + kMarker.size()).toUtf8();
        body = text.left(pd);
        hasPostData = true;
    }

    QHash<int, QString> fields;
    QList<QPair<QString, QString>> headers;

    const QStringList lines = body.split(QRegularExpression(QStringLiteral("\r?\n")));
    for (QString line : lines) {
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty())
            continue;
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        const QString name = line.left(colon).trimmed();
        QString value = line.mid(colon + 1);
        bool isNum = !name.isEmpty();
        for (const QChar ch : name) {
            if (!ch.isDigit()) {
                isNum = false;
                break;
            }
        }
        if (isNum) {
            fields.insert(name.toInt(), value.trimmed());
        } else {
            // HTTP 头：去掉冒号后的一个空格
            if (value.startsWith(' '))
                value.remove(0, 1);
            if (value.endsWith('\r'))
                value.chop(1);
            headers.append({name, value});
        }
    }

    const QString url = fields.value(2).trimmed();
    if (url.isEmpty())
        return r;

    r.url = url;
    r.origin = QStringLiteral("browser"); // 来自浏览器扩展，参与 waiting/nowaiting 判定
    r.method = fields.value(1).trimmed().toUpper();
    if (r.method.isEmpty())
        r.method = QStringLiteral("GET");
    r.type = fields.value(6).trimmed();
    if (r.type.isEmpty())
        r.type = QStringLiteral("normal");
    r.description = fields.value(4).trimmed();
    const QString desc2 = fields.value(9).trimmed();
    if (!desc2.isEmpty())
        r.description = desc2;
    r.pageUrl = fields.value(5).trimmed();
    r.contentTypeHint = fields.value(8).trimmed();
    r.contentDispositionHint = fields.value(11).trimmed();
    const QString sizeStr = fields.value(7).trimmed();
    if (!sizeStr.isEmpty()) {
        bool numOk = false;
        const qint64 sz = sizeStr.toLongLong(&numOk);
        if (numOk && sz > 0)
            r.sizeHint = sz;
    }
    const QString ctHeader = fields.value(10).trimmed();

    for (auto& h : headers) {
        const QString& name = h.first;
        if (name.compare(QLatin1String("Content-Type"), Qt::CaseInsensitive) == 0) {
            if (r.contentTypeHint.isEmpty())
                r.contentTypeHint = h.second.trimmed();
        } else if (name.compare(QLatin1String("Content-Disposition"), Qt::CaseInsensitive) == 0) {
            r.contentDispositionHint = h.second.trimmed();
        } else if (name.compare(QLatin1String("Content-Length"), Qt::CaseInsensitive) == 0) {
            continue; // 请求体长度由客户端计算
        } else {
            r.headers.append(h);
        }
    }
    if (!ctHeader.isEmpty()) {
        r.contentTypeHint = ctHeader;
        bool found = false;
        for (auto& h : r.headers) {
            if (h.first.compare(QLatin1String("Content-Type"), Qt::CaseInsensitive) == 0) {
                h.second = ctHeader;
                found = true;
                break;
            }
        }
        if (!found)
            r.headers.append({QStringLiteral("Content-Type"), ctHeader});
    }

    if (r.method == QLatin1String("POST"))
        r.postData = hasPostData ? postData : QByteArray();

    *ok = true;
    return r;
}
