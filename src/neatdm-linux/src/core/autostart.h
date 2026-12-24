#pragma once

#include <QString>

// 开机自启：读写 XDG autostart 目录下的 .desktop 文件
QString autostartFilePath();
bool isAutostartEnabled();
bool setAutostartEnabled(bool on, const QString& exePath);
