#include "theme.h"

#include <QApplication>
#include <QCoreApplication>
#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#endif
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QObject>
#include <QPalette>
#include <QStringList>
#include <QWidget>
#if defined(Q_OS_MACOS)
#include <QProcess>
#endif
#if defined(Q_OS_WIN)
#include <QSettings>
#endif

namespace Theme {

namespace {

// 一套完整主题令牌；setMode 时整体切换到浅色或深色表
struct TokenTable {
    QColor window;
    QColor surface;
    QColor ink;
    QColor inkMuted;
    QColor accent;
    QColor danger;
    QColor success;
    QColor hover;
    QColor pressed;
    QColor track;
    QColor border;
    QColor borderStrong;
    QColor selectedRow;
    QColor divider;
    QColor captionHover;
    QColor captionPressed;
    QColor dangerPressed;
    QColor accentHover;
    QColor accentPressed;
    QColor accentDisabled;
    QColor inkDisabled;
};

TokenTable lightTokens()
{
    TokenTable t;
    t.window = QColor(0xF4, 0xF6, 0xF8);
    t.surface = QColor(0xFC, 0xFD, 0xFE);
    t.ink = QColor(0x1A, 0x22, 0x30);
    t.inkMuted = QColor(0x5B, 0x65, 0x75);
    t.accent = QColor(0x0F, 0x1B, 0x2D);
    t.danger = QColor(0xA2, 0x3A, 0x2C);
    t.success = QColor(0x2E, 0x9E, 0x6B);
    t.hover = QColor(0xEE, 0xF1, 0xF5);
    t.pressed = QColor(0xE2, 0xE7, 0xED);
    t.track = QColor(0xDD, 0xE3, 0xEA);
    t.border = QColor(26, 34, 48, 36);         // 墨 14%
    t.borderStrong = QColor(26, 34, 48, 64);   // 墨 25%
    t.selectedRow = QColor(0xE2, 0xEA, 0xF2);  // Surface 叠 12% 强调色
    t.divider = QColor(26, 34, 48, 28);        // 墨 11%
    t.captionHover = QColor(0xE7, 0xEB, 0xF0);
    t.captionPressed = QColor(0xDC, 0xE2, 0xE9);
    t.dangerPressed = QColor(0x8A, 0x30, 0x24);
    t.accentHover = QColor(0x1B, 0x2C, 0x47);
    t.accentPressed = QColor(0x0A, 0x13, 0x21);
    t.accentDisabled = QColor(0xA9, 0xB3, 0xC2);
    t.inkDisabled = QColor(0x98, 0xA0, 0xAC);
    return t;
}

TokenTable darkTokens()
{
    TokenTable t;
    t.window = QColor(0x17, 0x1A, 0x20);
    t.surface = QColor(0x1F, 0x24, 0x2C);
    t.ink = QColor(0xE8, 0xEB, 0xEF);
    t.inkMuted = QColor(0x9A, 0xA3, 0xB0);
    t.accent = QColor(0x3E, 0xC6, 0xA8);
    t.danger = QColor(0xE0, 0x7B, 0x6C);
    t.success = QColor(0x4C, 0xC0, 0x8A);
    t.hover = QColor(0x27, 0x2D, 0x37);
    t.pressed = QColor(0x30, 0x38, 0x45);
    t.track = QColor(0x39, 0x41, 0x4E);
    t.border = QColor(232, 235, 239, 36);       // 亮 14%
    t.borderStrong = QColor(232, 235, 239, 72); // 亮 28%
    t.selectedRow = QColor(0x24, 0x34, 0x47);
    t.divider = QColor(232, 235, 239, 26);      // 亮 10%
    t.captionHover = QColor(0x27, 0x2D, 0x37);
    t.captionPressed = QColor(0x30, 0x38, 0x45);
    t.dangerPressed = QColor(0xB8, 0x5A, 0x4C);
    t.accentHover = QColor(0x5A, 0xD3, 0xB8);
    t.accentPressed = QColor(0x75, 0xDE, 0xC6);
    t.accentDisabled = QColor(0x2E, 0x5A, 0x52);
    t.inkDisabled = QColor(0x6E, 0x78, 0x86);
    return t;
}

QString hex(const QColor& c)
{
    return c.name(QColor::HexRgb).toUpper();
}

QString alpha(const QColor& c, int percent)
{
    return QStringLiteral("rgba(%1, %2, %3, %4%)")
        .arg(c.red())
        .arg(c.green())
        .arg(c.blue())
        .arg(percent);
}

// 带透明度的令牌转为 QSS 百分比 rgba，否则输出 #RRGGBB
QString token(const QColor& c)
{
    if (c.alpha() < 255)
        return alpha(c, qRound(c.alpha() * 100.0 / 255.0));
    return hex(c);
}

} // namespace

QColor Window;
QColor Surface;
QColor Ink;
QColor InkMuted;
QColor Accent;
QColor Danger;
QColor Success;
QColor Hover;
QColor Pressed;
QColor Track;
QColor Border;
QColor BorderStrong;
QColor SelectedRow;
QColor Divider;
QColor CaptionHover;
QColor CaptionPressed;
QColor DangerPressed;
QColor AccentHover;
QColor AccentPressed;
QColor AccentDisabled;
QColor InkDisabled;

namespace {

Mode g_mode = Mode::System;
bool g_dark = false;

void assignTokens(const TokenTable& t)
{
    Window = t.window;
    Surface = t.surface;
    Ink = t.ink;
    InkMuted = t.inkMuted;
    Accent = t.accent;
    Danger = t.danger;
    Success = t.success;
    Hover = t.hover;
    Pressed = t.pressed;
    Track = t.track;
    Border = t.border;
    BorderStrong = t.borderStrong;
    SelectedRow = t.selectedRow;
    Divider = t.divider;
    CaptionHover = t.captionHover;
    CaptionPressed = t.captionPressed;
    DangerPressed = t.dangerPressed;
    AccentHover = t.accentHover;
    AccentPressed = t.accentPressed;
    AccentDisabled = t.accentDisabled;
    InkDisabled = t.inkDisabled;
}

// 静态初始化：在任何 setMode 调用前默认使用浅色令牌
const bool g_initialTokens = []() {
    assignTokens(lightTokens());
    return true;
}();

#if defined(Q_OS_LINUX)
// 桌面门户设置服务：org.freedesktop.appearance / color-scheme
const char kPortalService[] = "org.freedesktop.portal.Desktop";
const char kPortalPath[] = "/org/freedesktop/portal/desktop";
const char kPortalInterface[] = "org.freedesktop.portal.Settings";
const char kAppearanceNamespace[] = "org.freedesktop.appearance";
const char kColorSchemeKey[] = "color-scheme";
#endif

// 首次应用主题前缓存平台调色板判定，避免主题覆盖 QPalette 后误判
bool g_fallbackResolved = false;
bool g_fallbackDark = false;

void capturePlatformPalette()
{
    if (g_fallbackResolved)
        return;
    auto* app = qobject_cast<QApplication*>(QCoreApplication::instance());
    if (!app)
        return;
    g_fallbackResolved = true;
    g_fallbackDark = app->palette().color(QPalette::Window).lightness() < 128;
}

bool platformPaletteDark()
{
    capturePlatformPalette();
    return g_fallbackResolved && g_fallbackDark;
}

#if defined(Q_OS_LINUX)
// 解析嵌套 variant 中的 color-scheme：1 深色，2 浅色，0/其他 浅色；无法解析返回 -1
int parseColorScheme(const QVariant& value)
{
    QVariant v = value;
    while (v.userType() == qMetaTypeId<QDBusVariant>())
        v = v.value<QDBusVariant>().variant();
    if (!v.isValid())
        return -1;
    bool ok = false;
    const uint scheme = v.toUInt(&ok);
    if (!ok)
        return -1;
    return scheme == 1 ? 1 : 0;
}

// 通过门户读取当前系统深浅色；服务不可用或调用失败返回 -1
int readPortalColorScheme()
{
    QDBusInterface iface(QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
                         QString::fromLatin1(kPortalInterface), QDBusConnection::sessionBus());
    if (!iface.isValid())
        return -1;
    iface.setTimeout(1000);
    const QDBusMessage reply = iface.call(QStringLiteral("Read"),
                                          QString::fromLatin1(kAppearanceNamespace),
                                          QString::fromLatin1(kColorSchemeKey));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return -1;
    return parseColorScheme(reply.arguments().constFirst());
}

void handlePortalSettingChanged(const QString& nameSpace, const QString& key,
                                const QDBusVariant& value);
#endif

} // namespace

#if defined(Q_OS_LINUX) || defined(Q_MOC_RUN)
// 门户信号接收器：仅在 System 模式下响应 color-scheme 变化
// 额外判断 Q_MOC_RUN：测试直接运行 moc 时未传入 qmake 的平台预定义宏，需让 moc 仍能解析该类
class ThemePortalWatcher : public QObject
{
    Q_OBJECT
public:
    explicit ThemePortalWatcher(QObject* parent = nullptr) : QObject(parent) {}

public slots:
    void onSettingChanged(const QString& nameSpace, const QString& key, const QDBusVariant& value)
    {
        handlePortalSettingChanged(nameSpace, key, value);
    }
};
#endif

namespace {

#if defined(Q_OS_LINUX)
bool g_watcherInstalled = false;
ThemePortalWatcher* g_watcher = nullptr;

void applyResolved(bool dark);

void ensurePortalWatcher()
{
    if (g_watcherInstalled)
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    g_watcher = new ThemePortalWatcher(QCoreApplication::instance());
    if (!bus.connect(QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
                     QString::fromLatin1(kPortalInterface), QStringLiteral("SettingChanged"),
                     g_watcher, SLOT(onSettingChanged(QString, QString, QDBusVariant)))) {
        delete g_watcher;
        g_watcher = nullptr;
        return; // 连接失败时不置位，后续 setMode(System) 可重试
    }
    g_watcherInstalled = true;
}

void handlePortalSettingChanged(const QString& nameSpace, const QString& key,
                                const QDBusVariant& value)
{
    if (nameSpace != QLatin1String(kAppearanceNamespace)
        || key != QLatin1String(kColorSchemeKey))
        return;
    if (g_mode != Mode::System)
        return;
    int scheme = parseColorScheme(QVariant::fromValue(value));
    if (scheme < 0)
        scheme = readPortalColorScheme();
    if (scheme < 0)
        return;
    const bool dark = (scheme == 1);
    if (dark == g_dark)
        return;
    applyResolved(dark);
}
#endif

// 解析系统深浅色：Linux 走门户 → 调色板；Windows 读注册表；macOS 询问 defaults
bool resolveSystemDark()
{
#if defined(Q_OS_LINUX)
    const int scheme = readPortalColorScheme();
    if (scheme >= 0)
        return scheme == 1;
#elif defined(Q_OS_WIN)
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                  QSettings::NativeFormat);
    if (reg.contains(QStringLiteral("AppsUseLightTheme"))) {
        bool ok = false;
        const int value = reg.value(QStringLiteral("AppsUseLightTheme")).toInt(&ok);
        if (ok)
            return value == 0;
    }
#elif defined(Q_OS_MACOS)
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/defaults"),
               {QStringLiteral("read"), QStringLiteral("-g"), QStringLiteral("AppleInterfaceStyle")});
    if (!proc.waitForFinished(500)) {
        proc.kill();
        proc.waitForFinished(100);
        return platformPaletteDark();
    }
    if (proc.error() == QProcess::FailedToStart || proc.exitStatus() != QProcess::NormalExit)
        return platformPaletteDark();
    return proc.readAllStandardOutput().contains("Dark");
#endif
    return platformPaletteDark();
}

void applyResolved(bool dark)
{
    g_dark = dark;
    assignTokens(g_dark ? darkTokens() : lightTokens());
    // 仅在存在 QApplication（有 GUI）时重新应用并刷新顶层窗口；QCoreApplication / 无实例场景仅更新令牌
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        apply(*app);
        const auto widgets = QApplication::topLevelWidgets();
        for (QWidget* w : widgets) {
            if (w)
                w->update();
        }
    }
}

// 无 GUI 时返回的平台首选字体族名
QString preferredUiFontFamily()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Microsoft YaHei UI");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("PingFang SC");
#else
    return QStringLiteral("Noto Sans CJK SC");
#endif
}

QString preferredMonoFontFamily()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Consolas");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("SF Mono");
#else
    return QStringLiteral("Noto Sans Mono CJK SC");
#endif
}

QString chooseFontFamily(const QStringList& candidates, QFontDatabase::SystemFont systemFont)
{
    const QStringList families = QFontDatabase().families();
    for (const QString& candidate : candidates) {
        if (families.contains(candidate, Qt::CaseInsensitive))
            return candidate;
    }
    return QFontDatabase::systemFont(systemFont).family();
}

} // namespace

Mode mode()
{
    return g_mode;
}

bool isDark()
{
    return g_dark;
}

Mode modeFromString(const QString& value)
{
    const QString v = value.trimmed().toLower();
    if (v == QLatin1String("light"))
        return Mode::Light;
    if (v == QLatin1String("dark"))
        return Mode::Dark;
    return Mode::System;
}

QString modeToString(Mode mode)
{
    switch (mode) {
    case Mode::Light:
        return QStringLiteral("light");
    case Mode::Dark:
        return QStringLiteral("dark");
    case Mode::System:
        break;
    }
    return QStringLiteral("system");
}

void setMode(Mode mode)
{
    capturePlatformPalette();
    g_mode = mode;
    bool dark = false;
    if (mode == Mode::Dark) {
        dark = true;
    } else if (mode == Mode::System) {
#if defined(Q_OS_LINUX)
        ensurePortalWatcher();
#endif
        dark = resolveSystemDark();
    }
    applyResolved(dark);
}

QString uiFontFamily()
{
    // 无 QGuiApplication 时不构造 QFontDatabase（Qt5 在无 GUI 场景下会异常）
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        return preferredUiFontFamily();
    const QStringList candidates = {
#if defined(Q_OS_WIN)
        QStringLiteral("Microsoft YaHei UI"),
        QStringLiteral("Microsoft YaHei"),
        QStringLiteral("Segoe UI"),
#elif defined(Q_OS_MACOS)
        QStringLiteral("PingFang SC"),
        QStringLiteral("Hiragino Sans GB"),
        QStringLiteral("Helvetica Neue"),
#else
        QStringLiteral("Noto Sans CJK SC"),
#endif
    };
    return chooseFontFamily(candidates, QFontDatabase::GeneralFont);
}

QString monoFontFamily()
{
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        return preferredMonoFontFamily();
    const QStringList candidates = {
#if defined(Q_OS_WIN)
        QStringLiteral("Consolas"),
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("Courier New"),
#elif defined(Q_OS_MACOS)
        QStringLiteral("SF Mono"),
        QStringLiteral("Menlo"),
        QStringLiteral("Courier New"),
#else
        QStringLiteral("Noto Sans Mono CJK SC"),
#endif
    };
    return chooseFontFamily(candidates, QFontDatabase::FixedFont);
}

QString styleSheet()
{
    QString qss = QStringLiteral(R"QSS(
QWidget {
    font-family: "@uiFont@";
    font-size: 12px;
    color: @ink@;
}
QMainWindow, QDialog {
    background-color: @window@;
}
QMenuBar {
    background-color: transparent;
    color: @ink@;
    border: none;
    padding: 0;
}
QMenuBar::item {
    background: transparent;
    padding: 2px 8px;
    border-radius: 2px;
}
QLabel#titleBarTitle {
    color: @ink@;
    font-size: 12px;
    font-weight: 600;
}
QLabel#trayMenuHeaderTitle {
    color: @ink@;
    font-weight: 600;
}
QMenuBar::item:selected {
    background-color: @accent@;
    color: @surface@;
}
QMenu {
    background-color: @surface@;
    border: 1px solid @menuBorder@;
    border-radius: 2px;
    padding: 3px;
}
QMenu::item {
    padding: 4px 26px 4px 10px;
    border-radius: 2px;
    color: @ink@;
}
QMenu::item:selected {
    background-color: @accent@;
    color: @surface@;
}
QMenu::item:disabled {
    color: @inkDisabled@;
}
QMenu::separator {
    height: 1px;
    background-color: @divider@;
    margin: 4px 6px;
}
QMenu::indicator {
    width: 12px;
    height: 12px;
}
QWidget#toolBar {
    background-color: @window@;
    border-bottom: 1px solid @border@;
}
QFrame#vDivider {
    background-color: @vDivider@;
    max-width: 1px;
    min-width: 1px;
}
QWidget#statusBar {
    background-color: @window@;
    border-top: 1px solid @border@;
}
QLabel#statusText {
    color: @inkMuted@;
    font-size: 12px;
}
QLabel#statusSpeed {
    color: @ink@;
    font-family: "@monoFont@";
    font-size: 12px;
}
QLabel#statusDotOn {
    background-color: @accent@;
    border-radius: 1px;
}
QLabel#statusDotOff {
    background-color: @danger@;
    border-radius: 1px;
}
QLabel#dialogTitle {
    color: @ink@;
    font-size: 13px;
    font-weight: 600;
}
QLabel#dialogSub {
    color: @inkMuted@;
    font-size: 12px;
}
QLabel#emptyTitle {
    color: @ink@;
    font-size: 13px;
    font-weight: 600;
}
QLabel#emptyDesc {
    color: @inkMuted@;
    font-size: 12px;
}
QWidget#emptyPage {
    background-color: @surface@;
}
QPushButton {
    color: @ink@;
    background-color: @surface@;
    border: 1px solid @borderStrong@;
    border-radius: 2px;
    padding: 4px 12px;
    min-height: 18px;
    font-size: 12px;
}
QPushButton:hover {
    background-color: @hover@;
}
QPushButton:pressed {
    background-color: @pressed@;
}
QPushButton:focus {
    border: 1px solid @accent@;
}
QPushButton:disabled {
    color: @inkDisabled@;
    background-color: @window@;
    border-color: @disabledBorder@;
}
QPushButton#primaryButton {
    color: @surface@;
    background-color: @accent@;
    border: 1px solid @accent@;
    font-weight: 600;
    padding: 4px 14px;
}
QPushButton#primaryButton:hover {
    background-color: @accentHover@;
    border-color: @accentHover@;
}
QPushButton#primaryButton:pressed {
    background-color: @accentPressed@;
    border-color: @accentPressed@;
}
QPushButton#primaryButton:focus {
    border: 1px solid @accentPressed@;
}
QPushButton#primaryButton:disabled {
    background-color: @accentDisabled@;
    border-color: @accentDisabled@;
    color: @window@;
}
QPushButton#ghostButton {
    background-color: transparent;
    border-color: transparent;
    color: @inkMuted@;
}
QPushButton#ghostButton:hover {
    background-color: @ghostHover@;
    color: @ink@;
}
QPushButton#ghostButton:pressed {
    background-color: @ghostPressed@;
}
QLineEdit, QSpinBox, QComboBox {
    background-color: @surface@;
    color: @ink@;
    border: 1px solid @borderStrong@;
    border-radius: 2px;
    padding: 4px 7px;
    min-height: 18px;
    font-size: 12px;
    selection-background-color: @accent@;
    selection-color: @surface@;
}
QLineEdit:hover, QSpinBox:hover, QComboBox:hover {
    border-color: @inputHoverBorder@;
}
QLineEdit:focus, QSpinBox:focus, QComboBox:focus {
    border: 1px solid @accent@;
}
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {
    color: @inkDisabled@;
    background-color: @window@;
}
QLineEdit#monoInput {
    font-family: "@monoFont@";
    font-size: 12px;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
    background: transparent;
}
QComboBox::down-arrow {
    image: url(@chevronDown@);
    width: 10px;
    height: 10px;
}
QComboBox QAbstractItemView {
    background-color: @surface@;
    border: 1px solid @menuBorder@;
    border-radius: 2px;
    padding: 2px;
    selection-background-color: @accent@;
    selection-color: @surface@;
    outline: 0;
}
QSpinBox::up-button, QSpinBox::down-button {
    width: 16px;
    border: none;
    background: transparent;
    subcontrol-origin: border;
}
QSpinBox::up-button {
    subcontrol-position: top right;
    margin: 1px 2px 0 0;
}
QSpinBox::down-button {
    subcontrol-position: bottom right;
    margin: 0 2px 1px 0;
}
QSpinBox::up-arrow {
    image: url(@chevronUp@);
    width: 9px;
    height: 9px;
}
QSpinBox::down-arrow {
    image: url(@chevronDown@);
    width: 9px;
    height: 9px;
}
QCheckBox {
    color: @ink@;
    font-size: 12px;
    spacing: 7px;
}
QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border-radius: 2px;
    border: 1px solid @checkBorder@;
    background-color: @surface@;
}
QCheckBox::indicator:hover {
    border-color: @accent@;
}
QCheckBox::indicator:checked {
    background-color: @accent@;
    border-color: @accent@;
    image: url(:/icons/check.svg);
}
QCheckBox::indicator:disabled {
    background-color: @window@;
    border-color: @checkDisabledBorder@;
}
QListWidget#navList {
    background-color: @window@;
    border: none;
    border-right: 1px solid @border@;
    outline: 0;
    padding: 6px 0;
    font-size: 12px;
}
QListWidget#navList::item {
    padding: 7px 10px 7px 12px;
    color: @inkMuted@;
    border-left: 2px solid transparent;
}
QListWidget#navList::item:hover {
    background-color: @ghostHover@;
    color: @ink@;
}
QListWidget#navList::item:selected {
    background-color: @navSelectedBg@;
    color: @accent@;
    border-left: 2px solid @accent@;
}
QStackedWidget {
    background-color: transparent;
}
QTableView {
    background-color: @surface@;
    border: none;
    outline: 0;
}
QTableView::item {
    border: none;
    padding: 0;
}
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background-color: @scrollHandle@;
    border-radius: 2px;
    min-height: 28px;
    margin: 2px;
}
QScrollBar::handle:vertical:hover {
    background-color: @scrollHandleHover@;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}
QToolTip {
    background-color: @ink@;
    color: @window@;
    border: none;
    border-radius: 2px;
    padding: 4px 6px;
    font-size: 12px;
}
QMessageBox {
    background-color: @window@;
}
QMessageBox QLabel {
    color: @ink@;
    font-size: 12px;
}
)QSS");

    const QString chevronDown = g_dark ? QStringLiteral(":/icons/chevron-down_dark.svg")
                                       : QStringLiteral(":/icons/chevron-down.svg");
    const QString chevronUp = g_dark ? QStringLiteral(":/icons/chevron-up_dark.svg")
                                     : QStringLiteral(":/icons/chevron-up.svg");

    qss.replace(QStringLiteral("@window@"), hex(Window));
    qss.replace(QStringLiteral("@surface@"), hex(Surface));
    qss.replace(QStringLiteral("@inkMuted@"), hex(InkMuted));
    qss.replace(QStringLiteral("@inkDisabled@"), hex(InkDisabled));
    qss.replace(QStringLiteral("@ink@"), hex(Ink));
    qss.replace(QStringLiteral("@accentHover@"), hex(AccentHover));
    qss.replace(QStringLiteral("@accentPressed@"), hex(AccentPressed));
    qss.replace(QStringLiteral("@accentDisabled@"), hex(AccentDisabled));
    qss.replace(QStringLiteral("@accent@"), hex(Accent));
    qss.replace(QStringLiteral("@danger@"), hex(Danger));
    qss.replace(QStringLiteral("@hover@"), hex(Hover));
    qss.replace(QStringLiteral("@pressed@"), hex(Pressed));
    qss.replace(QStringLiteral("@borderStrong@"), token(BorderStrong));
    qss.replace(QStringLiteral("@border@"), token(Border));
    qss.replace(QStringLiteral("@divider@"), token(Divider));
    qss.replace(QStringLiteral("@menuBorder@"), alpha(Ink, 22));
    qss.replace(QStringLiteral("@vDivider@"), alpha(Ink, 16));
    qss.replace(QStringLiteral("@inputHoverBorder@"), alpha(Ink, 38));
    qss.replace(QStringLiteral("@disabledBorder@"), alpha(Ink, 10));
    qss.replace(QStringLiteral("@ghostHover@"), alpha(Ink, 6));
    qss.replace(QStringLiteral("@ghostPressed@"), alpha(Ink, 10));
    qss.replace(QStringLiteral("@checkBorder@"), alpha(Ink, 32));
    qss.replace(QStringLiteral("@checkDisabledBorder@"), alpha(Ink, 12));
    qss.replace(QStringLiteral("@navSelectedBg@"), alpha(Accent, 12));
    qss.replace(QStringLiteral("@scrollHandle@"), alpha(Ink, 20));
    qss.replace(QStringLiteral("@scrollHandleHover@"), alpha(Ink, 34));
    qss.replace(QStringLiteral("@chevronDown@"), chevronDown);
    qss.replace(QStringLiteral("@chevronUp@"), chevronUp);
    qss.replace(QStringLiteral("@uiFont@"), uiFontFamily());
    qss.replace(QStringLiteral("@monoFont@"), monoFontFamily());
    return qss;
}

void apply(QApplication& app)
{
    QFont font(uiFontFamily());
    font.setPixelSize(12);
    app.setFont(font);

    QPalette pal = app.palette();
    pal.setColor(QPalette::Window, Window);
    pal.setColor(QPalette::WindowText, Ink);
    pal.setColor(QPalette::Base, Surface);
    pal.setColor(QPalette::AlternateBase, Window);
    pal.setColor(QPalette::Text, Ink);
    pal.setColor(QPalette::Button, Surface);
    pal.setColor(QPalette::ButtonText, Ink);
    pal.setColor(QPalette::Highlight, Accent);
    pal.setColor(QPalette::HighlightedText, Surface);
    pal.setColor(QPalette::PlaceholderText, InkMuted);
    pal.setColor(QPalette::ToolTipBase, Ink);
    pal.setColor(QPalette::ToolTipText, Window);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, InkDisabled);
    pal.setColor(QPalette::Disabled, QPalette::Text, InkDisabled);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, InkDisabled);
    app.setPalette(pal);
    app.setStyleSheet(styleSheet());
}

} // namespace Theme

#if defined(Q_OS_LINUX)
#include "theme.moc"
#endif
