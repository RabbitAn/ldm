// 主题令牌与深色主题测试（不依赖显示服务器，使用 QCoreApplication 验证无窗口场景）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
//   moc src/loofah/src/ui/theme.cpp -o tests/tmp/theme.moc
/*   g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src -I tests/tmp \
       $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core Qt5DBus) \
       tests/theme_test.cpp src/loofah/src/ui/theme.cpp \
       $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core Qt5DBus) -o tests/tmp/theme_test
// 运行：tests/tmp/theme_test */
#include <QColor>
#include <QCoreApplication>
#include <QString>
#include <cstdio>

#include "ui/theme.h"

int main(int argc, char** argv)
{
    int fails = 0;
    auto check = [&fails](const char* name, bool cond, const QString& detail = QString()) {
        if (cond) {
            printf("  PASS  %s\n", name);
        } else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
    };
    auto colorCheck = [&check](const char* name, const QColor& actual, const QColor& expected) {
        check(name, actual == expected,
              QStringLiteral("实际 %1，期望 %2").arg(actual.name(QColor::HexArgb),
                                                    expected.name(QColor::HexArgb)));
    };

    // 无 QApplication 实例时 setMode 只更新令牌，不应崩溃
    Theme::setMode(Theme::Mode::Light);
    colorCheck("无 QApplication 时 setMode(Light) 生效", Theme::Window, QColor(0xF4, 0xF3, 0xEF));
    check("无 QApplication 时 isDark() 为假", !Theme::isDark());

    QCoreApplication app(argc, argv);

    // 模式字符串往返
    check("modeToString(System) == system",
          Theme::modeToString(Theme::Mode::System) == QStringLiteral("system"));
    check("modeToString(Light) == light",
          Theme::modeToString(Theme::Mode::Light) == QStringLiteral("light"));
    check("modeToString(Dark) == dark",
          Theme::modeToString(Theme::Mode::Dark) == QStringLiteral("dark"));
    check("modeFromString(system) == System",
          Theme::modeFromString(QStringLiteral("system")) == Theme::Mode::System);
    check("modeFromString(light) == Light",
          Theme::modeFromString(QStringLiteral("light")) == Theme::Mode::Light);
    check("modeFromString(dark) == Dark",
          Theme::modeFromString(QStringLiteral("dark")) == Theme::Mode::Dark);
    check("modeFromString 大小写/空白容错",
          Theme::modeFromString(QStringLiteral("  DaRk ")) == Theme::Mode::Dark);
    check("modeFromString 未知值回退 System",
          Theme::modeFromString(QStringLiteral("unknown")) == Theme::Mode::System);
    check("字符串往返 Dark",
          Theme::modeFromString(Theme::modeToString(Theme::Mode::Dark)) == Theme::Mode::Dark);
    check("字符串往返 Light",
          Theme::modeFromString(Theme::modeToString(Theme::Mode::Light)) == Theme::Mode::Light);
    check("字符串往返 System",
          Theme::modeFromString(Theme::modeToString(Theme::Mode::System)) == Theme::Mode::System);

    // 浅色令牌
    Theme::setMode(Theme::Mode::Light);
    check("Light: mode() 返回 Light", Theme::mode() == Theme::Mode::Light);
    check("Light: isDark() 为假", !Theme::isDark());
    colorCheck("Light: Window", Theme::Window, QColor(0xF4, 0xF3, 0xEF));
    colorCheck("Light: Surface", Theme::Surface, QColor(0xFC, 0xFB, 0xF8));
    colorCheck("Light: Ink", Theme::Ink, QColor(0x1E, 0x22, 0x26));
    colorCheck("Light: InkMuted", Theme::InkMuted, QColor(0x5C, 0x62, 0x68));
    colorCheck("Light: Accent", Theme::Accent, QColor(0x10, 0x23, 0x1C));
    colorCheck("Light: Danger", Theme::Danger, QColor(0xA2, 0x3A, 0x2C));
    colorCheck("Light: Success", Theme::Success, QColor(0x2E, 0x7D, 0x4F));
    colorCheck("Light: CaptionHover", Theme::CaptionHover, QColor(0xE7, 0xE5, 0xE0));
    colorCheck("Light: CaptionPressed", Theme::CaptionPressed, QColor(0xDE, 0xDB, 0xD5));
    colorCheck("Light: DangerPressed", Theme::DangerPressed, QColor(0x8A, 0x30, 0x24));
    colorCheck("Light: AccentHover", Theme::AccentHover, QColor(0x1B, 0x3A, 0x2E));
    colorCheck("Light: AccentPressed", Theme::AccentPressed, QColor(0x0A, 0x17, 0x12));
    colorCheck("Light: AccentDisabled", Theme::AccentDisabled, QColor(0xA7, 0xB8, 0xAF));
    colorCheck("Light: SelectedRow", Theme::SelectedRow, QColor(0xE2, 0xE9, 0xE3));
    colorCheck("Light: InkDisabled", Theme::InkDisabled, QColor(0x9A, 0xA0, 0xA4));
    colorCheck("Light: Border", Theme::Border, QColor(30, 34, 38, 36));
    colorCheck("Light: BorderStrong", Theme::BorderStrong, QColor(30, 34, 38, 64));
    colorCheck("Light: Divider", Theme::Divider, QColor(30, 34, 38, 28));

    const QString lightQss = Theme::styleSheet();
    check("Light QSS 含 #F4F3EF", lightQss.contains(QStringLiteral("#F4F3EF")));
    check("Light QSS 含 #FCFBF8", lightQss.contains(QStringLiteral("#FCFBF8")));
    check("Light QSS 使用浅色 chevron-down.svg",
          lightQss.contains(QStringLiteral(":/icons/chevron-down.svg")));
    check("Light QSS 不使用深色 chevron-down_dark.svg",
          !lightQss.contains(QStringLiteral(":/icons/chevron-down_dark.svg")));
    check("Light QSS 保留 check.svg",
          lightQss.contains(QStringLiteral(":/icons/check.svg")));
    {
        const int idx = lightQss.indexOf(QStringLiteral("QLabel#trayMenuHeaderTitle"));
        const QString rule = idx >= 0 ? lightQss.mid(idx, 120) : QString();
        check("Light QSS 托盘菜单标题加粗", rule.contains(QStringLiteral("font-weight: 600;")),
              rule);
    }

    // 深色令牌
    Theme::setMode(Theme::Mode::Dark);
    check("Dark: mode() 返回 Dark", Theme::mode() == Theme::Mode::Dark);
    check("Dark: isDark() 为真", Theme::isDark());
    colorCheck("Dark: Window", Theme::Window, QColor(0x1B, 0x1D, 0x20));
    colorCheck("Dark: Surface", Theme::Surface, QColor(0x23, 0x26, 0x2A));
    colorCheck("Dark: Ink", Theme::Ink, QColor(0xE6, 0xE8, 0xEA));
    colorCheck("Dark: InkMuted", Theme::InkMuted, QColor(0x9C, 0xA3, 0xAA));
    colorCheck("Dark: Accent", Theme::Accent, QColor(0x7B, 0xC4, 0x7F));
    colorCheck("Dark: Danger", Theme::Danger, QColor(0xE0, 0x7B, 0x6C));
    colorCheck("Dark: Success", Theme::Success, QColor(0x4C, 0xAF, 0x7A));
    colorCheck("Dark: Hover", Theme::Hover, QColor(0x2B, 0x2F, 0x34));
    colorCheck("Dark: Pressed", Theme::Pressed, QColor(0x34, 0x39, 0x40));
    colorCheck("Dark: Track", Theme::Track, QColor(0x3A, 0x40, 0x48));
    colorCheck("Dark: Border", Theme::Border, QColor(230, 232, 234, 36));
    colorCheck("Dark: BorderStrong", Theme::BorderStrong, QColor(230, 232, 234, 72));
    colorCheck("Dark: SelectedRow", Theme::SelectedRow, QColor(0x2A, 0x3A, 0x31));
    colorCheck("Dark: Divider", Theme::Divider, QColor(230, 232, 234, 26));
    colorCheck("Dark: CaptionHover", Theme::CaptionHover, QColor(0x2B, 0x2F, 0x34));
    colorCheck("Dark: CaptionPressed", Theme::CaptionPressed, QColor(0x34, 0x39, 0x40));
    colorCheck("Dark: DangerPressed", Theme::DangerPressed, QColor(0xB8, 0x5A, 0x4C));
    colorCheck("Dark: AccentHover", Theme::AccentHover, QColor(0x93, 0xD0, 0x96));
    colorCheck("Dark: AccentPressed", Theme::AccentPressed, QColor(0xA8, 0xDD, 0xA9));
    colorCheck("Dark: AccentDisabled", Theme::AccentDisabled, QColor(0x3E, 0x5A, 0x46));
    colorCheck("Dark: InkDisabled", Theme::InkDisabled, QColor(0x6E, 0x75, 0x7C));

    const QString darkQss = Theme::styleSheet();
    check("Dark QSS 含 #1B1D20", darkQss.contains(QStringLiteral("#1B1D20")));
    check("Dark QSS 含 #23262A", darkQss.contains(QStringLiteral("#23262A")));
    check("Dark QSS 含 #7BC47F", darkQss.contains(QStringLiteral("#7BC47F")));
    check("Dark QSS 不含 #F4F3EF", !darkQss.contains(QStringLiteral("#F4F3EF")));
    check("Dark QSS 不含 #FCFBF8", !darkQss.contains(QStringLiteral("#FCFBF8")));
    check("Dark QSS 使用深色 chevron-down_dark.svg",
          darkQss.contains(QStringLiteral(":/icons/chevron-down_dark.svg")));
    check("Dark QSS 使用深色 chevron-up_dark.svg",
          darkQss.contains(QStringLiteral(":/icons/chevron-up_dark.svg")));
    check("Dark QSS 不使用浅色 chevron-down.svg",
          !darkQss.contains(QStringLiteral(":/icons/chevron-down.svg")));
    check("Dark QSS 不使用浅色 chevron-up.svg",
          !darkQss.contains(QStringLiteral(":/icons/chevron-up.svg")));
    check("Dark QSS 保留 check.svg",
          darkQss.contains(QStringLiteral(":/icons/check.svg")));
    check("Dark QSS 主按钮悬停色为 #93D096",
          darkQss.contains(QStringLiteral("#93D096")));
    check("Dark QSS 主按钮按下色为 #A8DDA9",
          darkQss.contains(QStringLiteral("#A8DDA9")));
    check("Dark QSS 主按钮禁用色为 #3E5A46",
          darkQss.contains(QStringLiteral("#3E5A46")));
    check("Dark QSS 禁用文字色为 #6E757C",
          darkQss.contains(QStringLiteral("#6E757C")));
    check("QSS 无未替换占位符",
          !lightQss.contains(QLatin1Char('@')) && !darkQss.contains(QLatin1Char('@')));

    // 切回浅色应恢复浅色令牌与浅色图标路径
    Theme::setMode(Theme::Mode::Light);
    colorCheck("切回 Light: Window", Theme::Window, QColor(0xF4, 0xF3, 0xEF));
    check("切回 Light: isDark() 为假", !Theme::isDark());
    check("切回 Light: QSS 恢复浅色图标",
          Theme::styleSheet().contains(QStringLiteral(":/icons/chevron-down.svg")));

    // System 模式解析当前系统值（门户可用时跟随门户，无门户回退平台调色板/浅色）
    Theme::setMode(Theme::Mode::System);
    check("System: mode() 返回 System", Theme::mode() == Theme::Mode::System);
    colorCheck("System: 令牌与 isDark() 一致", Theme::Window,
               Theme::isDark() ? QColor(0x1B, 0x1D, 0x20) : QColor(0xF4, 0xF3, 0xEF));
    // 手动选择 Light / Dark 时忽略系统值
    Theme::setMode(Theme::Mode::Light);
    check("System 后切 Light 覆盖系统", !Theme::isDark());
    Theme::setMode(Theme::Mode::Dark);
    check("System 后切 Dark 覆盖系统", Theme::isDark());

    // 字体族：QCoreApplication 下不构造 QFontDatabase，返回平台首选字面名
    check("uiFontFamily 非空", !Theme::uiFontFamily().isEmpty());
    check("monoFontFamily 非空", !Theme::monoFontFamily().isEmpty());

    printf("%s\n", fails == 0 ? "全部通过" : "存在失败项");
    return fails == 0 ? 0 : 1;
}
