#pragma once

#include <QString>

// 系统桌面通知：通过 org.freedesktop.Notifications D-Bus 服务发送系统弹窗通知
namespace Notifier {

// 返回 true 表示通知已成功交给桌面通知服务；失败时调用方可回退到托盘气泡
bool notify(const QString& summary, const QString& body, int timeoutMs = 5000);

} // namespace Notifier
