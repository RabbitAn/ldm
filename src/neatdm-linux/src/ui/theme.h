#pragma once

#include <QColor>
#include <QString>

class QApplication;

// 界面主题：原生桌面工具感配色（暖灰窗口 + 暖白表面 + 单一蓝色强调）与全局样式表
namespace Theme {

extern const QColor Window;     // 窗口 / 菜单栏 / 工具栏 / 状态栏底色
extern const QColor Surface;    // 表格 / 输入框 / 菜单底色（暖白，非纯白）
extern const QColor Ink;        // 主文字
extern const QColor InkMuted;   // 表头、次要文字、暂停 / 等待
extern const QColor Accent;     // 选中、焦点、主按钮、下载中、已连接
extern const QColor Danger;     // 仅错误文字与错误进度段
extern const QColor Hover;      // 行 / 控件悬停底色
extern const QColor Pressed;    // 控件按下底色
extern const QColor Track;      // 进度条轨道
extern const QColor Border;     // 细描边（半透明墨色）
extern const QColor BorderStrong; // 输入框、次按钮描边
extern const QColor SelectedRow;  // 选中行底色（Surface 上叠 12% 强调色）
extern const QColor Divider;    // 行分隔线

QString styleSheet();
void apply(QApplication& app);

} // namespace Theme
