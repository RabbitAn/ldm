#pragma once

#include <QString>

// 开机自启：Linux 读写 XDG autostart 目录下的 .desktop 文件；
// Windows 读写注册表 Run 键；macOS 写入用户 LaunchAgents plist
QString autostartFilePath();
bool isAutostartEnabled();
bool setAutostartEnabled(bool on, const QString& exePath);
