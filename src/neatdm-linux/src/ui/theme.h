#pragma once

#include <QColor>
#include <QString>

class QApplication;

// 界面主题：原生桌面工具感配色（浅色暖灰 / 深色中性）+ 全局样式表
namespace Theme {

enum class Mode { System, Light, Dark };

// 可切换令牌：由 setMode 更新，自绘代码读取同一组变量，重绘即生效
extern QColor Window;        // 窗口 / 菜单栏 / 工具栏 / 状态栏底色
extern QColor Surface;       // 表格 / 输入框 / 菜单底色
extern QColor Ink;           // 主文字
extern QColor InkMuted;      // 表头、次要文字、暂停 / 等待
extern QColor Accent;        // 选中、焦点、主按钮、下载中、已连接
extern QColor Danger;        // 错误文字与错误进度段
extern QColor Success;       // 已完成 / 校验通过
extern QColor Hover;         // 行 / 控件悬停底色
extern QColor Pressed;       // 控件按下底色
extern QColor Track;         // 进度条轨道
extern QColor Border;        // 细描边（半透明墨色）
extern QColor BorderStrong;  // 输入框、次按钮描边
extern QColor SelectedRow;   // 选中行底色（Surface 上叠 12% 强调色）
extern QColor Divider;       // 行分隔线
extern QColor CaptionHover;  // 标题栏按钮悬停底色
extern QColor CaptionPressed; // 标题栏按钮按下底色
extern QColor DangerPressed; // 关闭按钮按下底色
extern QColor AccentHover;   // 主按钮悬停
extern QColor AccentPressed; // 主按钮按下
extern QColor AccentDisabled; // 主按钮禁用
extern QColor InkDisabled;   // 禁用文字

Mode mode();
bool isDark();
void setMode(Mode mode);
Mode modeFromString(const QString& value);
QString modeToString(Mode mode);

QString styleSheet();
void apply(QApplication& app);

// 按平台选择本机可用的界面 / 等宽字体族；无 QGuiApplication 时返回平台首选字面名
QString uiFontFamily();
QString monoFontFamily();

} // namespace Theme
