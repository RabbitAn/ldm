#include "notifier.h"

#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QStringList>
#include <QVariantMap>
#endif

namespace Notifier {

bool notify(const QString& summary, const QString& body, int timeoutMs)
{
#if defined(Q_OS_LINUX)
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("neatdm-linux"));
    const QStringList actions; // 无操作按钮，纯提示
    msg << QStringLiteral("NeatDM")
        << static_cast<uint>(0)           // replaces_id = 0：新通知
        << QStringLiteral("neatdm-linux") // 应用图标（hicolor 主题名）
        << summary << body << actions << hints << static_cast<int>(timeoutMs);
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 1500);
    return reply.type() == QDBusMessage::ReplyMessage;
#else
    // 非 Linux 平台由调用方回退到 QSystemTrayIcon::showMessage（Windows 气泡 / macOS 通知中心）
    Q_UNUSED(summary);
    Q_UNUSED(body);
    Q_UNUSED(timeoutMs);
    return false;
#endif
}

} // namespace Notifier
