#pragma once

#include <QIcon>
#include <QString>

// 托盘图标状态（优先级从高到低）
enum class TrayState { Active, CompletedFlash, Error, Paused, Idle };

// 根据任务状态判定托盘图标状态：Active > CompletedFlash > Error > Paused > Idle
TrayState trayStateFor(bool active, bool flash, bool error, bool paused);

// 生成托盘图标：phase < 0 返回静态图标，0..7 返回下载中动画帧
QIcon makeTrayIcon(int phase = -1, TrayState state = TrayState::Idle);

// 生成托盘提示文字：下载中显示数量，否则显示默认文案
QString trayTooltip(bool active, int activeCount);
