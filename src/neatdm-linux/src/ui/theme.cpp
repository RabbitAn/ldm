#include "theme.h"

#include <QApplication>
#include <QFont>
#include <QPalette>

namespace Theme {

const QColor Window(0xF4, 0xF3, 0xEF);
const QColor Surface(0xFC, 0xFB, 0xF8);
const QColor Ink(0x1E, 0x22, 0x26);
const QColor InkMuted(0x5C, 0x62, 0x68);
const QColor Accent(0x1D, 0x5F, 0xA8);
const QColor Danger(0xA2, 0x3A, 0x2C);
const QColor Hover(0xF0, 0xEE, 0xE8);
const QColor Pressed(0xE6, 0xE3, 0xDB);
const QColor Track(0xE3, 0xE0, 0xD8);
const QColor Border(30, 34, 38, 36);          // 墨 14%
const QColor BorderStrong(30, 34, 38, 64);    // 墨 25%
const QColor SelectedRow(0xE1, 0xE8, 0xEE);   // Surface 叠 12% 强调色
const QColor Divider(30, 34, 38, 28);         // 墨 11%

QString styleSheet()
{
    return QStringLiteral(R"QSS(
QWidget {
    font-family: "Noto Sans CJK SC";
    font-size: 12px;
    color: #1E2226;
}
QMainWindow, QDialog {
    background-color: #F4F3EF;
}
QMenuBar {
    background-color: transparent;
    color: #1E2226;
    border: none;
    padding: 0;
}
QMenuBar::item {
    background: transparent;
    padding: 2px 8px;
    border-radius: 2px;
}
QLabel#titleBarTitle {
    color: #1E2226;
    font-size: 12px;
    font-weight: 600;
}
QMenuBar::item:selected {
    background-color: #1D5FA8;
    color: #FCFBF8;
}
QMenu {
    background-color: #FCFBF8;
    border: 1px solid rgba(30, 34, 38, 22%);
    border-radius: 2px;
    padding: 3px;
}
QMenu::item {
    padding: 4px 26px 4px 10px;
    border-radius: 2px;
    color: #1E2226;
}
QMenu::item:selected {
    background-color: #1D5FA8;
    color: #FCFBF8;
}
QMenu::item:disabled {
    color: #9AA0A4;
}
QMenu::separator {
    height: 1px;
    background-color: rgba(30, 34, 38, 10%);
    margin: 4px 6px;
}
QMenu::indicator {
    width: 12px;
    height: 12px;
}
QWidget#toolBar {
    background-color: #F4F3EF;
    border-bottom: 1px solid rgba(30, 34, 38, 14%);
}
QFrame#vDivider {
    background-color: rgba(30, 34, 38, 16%);
    max-width: 1px;
    min-width: 1px;
}
QWidget#statusBar {
    background-color: #F4F3EF;
    border-top: 1px solid rgba(30, 34, 38, 14%);
}
QLabel#statusText {
    color: #5C6268;
    font-size: 12px;
}
QLabel#statusSpeed {
    color: #1E2226;
    font-family: "Noto Sans Mono CJK SC";
    font-size: 12px;
}
QLabel#statusDotOn {
    background-color: #1D5FA8;
    border-radius: 1px;
}
QLabel#statusDotOff {
    background-color: #A23A2C;
    border-radius: 1px;
}
QLabel#dialogTitle {
    color: #1E2226;
    font-size: 13px;
    font-weight: 600;
}
QLabel#dialogSub {
    color: #5C6268;
    font-size: 12px;
}
QLabel#emptyTitle {
    color: #1E2226;
    font-size: 13px;
    font-weight: 600;
}
QLabel#emptyDesc {
    color: #5C6268;
    font-size: 12px;
}
QWidget#emptyPage {
    background-color: #FCFBF8;
}
QPushButton {
    color: #1E2226;
    background-color: #FCFBF8;
    border: 1px solid rgba(30, 34, 38, 24%);
    border-radius: 2px;
    padding: 4px 12px;
    min-height: 18px;
    font-size: 12px;
}
QPushButton:hover {
    background-color: #F0EEE8;
}
QPushButton:pressed {
    background-color: #E6E3DB;
}
QPushButton:focus {
    border: 1px solid #1D5FA8;
}
QPushButton:disabled {
    color: #9AA0A4;
    background-color: #F4F3EF;
    border-color: rgba(30, 34, 38, 10%);
}
QPushButton#primaryButton {
    color: #FCFBF8;
    background-color: #1D5FA8;
    border: 1px solid #1D5FA8;
    font-weight: 600;
    padding: 4px 14px;
}
QPushButton#primaryButton:hover {
    background-color: #1A5496;
    border-color: #1A5496;
}
QPushButton#primaryButton:pressed {
    background-color: #164A85;
    border-color: #164A85;
}
QPushButton#primaryButton:focus {
    border: 1px solid #123C6E;
}
QPushButton#primaryButton:disabled {
    background-color: #9DB6D3;
    border-color: #9DB6D3;
    color: #F4F3EF;
}
QPushButton#ghostButton {
    background-color: transparent;
    border-color: transparent;
    color: #5C6268;
}
QPushButton#ghostButton:hover {
    background-color: rgba(30, 34, 38, 6%);
    color: #1E2226;
}
QPushButton#ghostButton:pressed {
    background-color: rgba(30, 34, 38, 10%);
}
QLineEdit, QSpinBox, QComboBox {
    background-color: #FCFBF8;
    color: #1E2226;
    border: 1px solid rgba(30, 34, 38, 24%);
    border-radius: 2px;
    padding: 4px 7px;
    min-height: 18px;
    font-size: 12px;
    selection-background-color: #1D5FA8;
    selection-color: #FCFBF8;
}
QLineEdit:hover, QSpinBox:hover, QComboBox:hover {
    border-color: rgba(30, 34, 38, 38%);
}
QLineEdit:focus, QSpinBox:focus, QComboBox:focus {
    border: 1px solid #1D5FA8;
}
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {
    color: #9AA0A4;
    background-color: #F4F3EF;
}
QLineEdit#monoInput {
    font-family: "Noto Sans Mono CJK SC";
    font-size: 12px;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
    background: transparent;
}
QComboBox::down-arrow {
    image: url(:/icons/chevron-down.svg);
    width: 10px;
    height: 10px;
}
QComboBox QAbstractItemView {
    background-color: #FCFBF8;
    border: 1px solid rgba(30, 34, 38, 22%);
    border-radius: 2px;
    padding: 2px;
    selection-background-color: #1D5FA8;
    selection-color: #FCFBF8;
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
    image: url(:/icons/chevron-up.svg);
    width: 9px;
    height: 9px;
}
QSpinBox::down-arrow {
    image: url(:/icons/chevron-down.svg);
    width: 9px;
    height: 9px;
}
QCheckBox {
    color: #1E2226;
    font-size: 12px;
    spacing: 7px;
}
QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border-radius: 2px;
    border: 1px solid rgba(30, 34, 38, 32%);
    background-color: #FCFBF8;
}
QCheckBox::indicator:hover {
    border-color: #1D5FA8;
}
QCheckBox::indicator:checked {
    background-color: #1D5FA8;
    border-color: #1D5FA8;
    image: url(:/icons/check.svg);
}
QCheckBox::indicator:disabled {
    background-color: #F4F3EF;
    border-color: rgba(30, 34, 38, 12%);
}
QListWidget#navList {
    background-color: #F4F3EF;
    border: none;
    border-right: 1px solid rgba(30, 34, 38, 14%);
    outline: 0;
    padding: 6px 0;
    font-size: 12px;
}
QListWidget#navList::item {
    padding: 7px 10px 7px 12px;
    color: #5C6268;
    border-left: 2px solid transparent;
}
QListWidget#navList::item:hover {
    background-color: rgba(30, 34, 38, 6%);
    color: #1E2226;
}
QListWidget#navList::item:selected {
    background-color: rgba(29, 95, 168, 12%);
    color: #1D5FA8;
    border-left: 2px solid #1D5FA8;
}
QStackedWidget {
    background-color: transparent;
}
QTableView {
    background-color: #FCFBF8;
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
    background-color: rgba(30, 34, 38, 20%);
    border-radius: 2px;
    min-height: 28px;
    margin: 2px;
}
QScrollBar::handle:vertical:hover {
    background-color: rgba(30, 34, 38, 34%);
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}
QToolTip {
    background-color: #1E2226;
    color: #F4F3EF;
    border: none;
    border-radius: 2px;
    padding: 4px 6px;
    font-size: 12px;
}
QMessageBox {
    background-color: #F4F3EF;
}
QMessageBox QLabel {
    color: #1E2226;
    font-size: 12px;
}
)QSS");
}

void apply(QApplication& app)
{
    QFont font(QStringLiteral("Noto Sans CJK SC"));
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
    app.setPalette(pal);
    app.setStyleSheet(styleSheet());
}

} // namespace Theme
