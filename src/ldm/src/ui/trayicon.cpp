#include "ui/trayicon.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

// 托盘图标固定品牌色（不随界面深浅主题变化）
const QColor kBrandNavy(0x0F, 0x1B, 0x2D);   // 下载中 / 空闲底色（深墨蓝）
const QColor kCream(0xF4, 0xF1, 0xEA);       // L / D 字母主色（米白）
const QColor kAccentTeal(0x3E, 0xC6, 0xA8);  // M 字母强调色（青绿）
const QColor kPulseDark(0x2E, 0xA8, 0x8E);   // 下载中 M 脉冲暗端
const QColor kPulseLight(0x8F, 0xF0, 0xDC);  // 下载中 M 脉冲亮端
const QColor kSuccessGreen(0x2E, 0x9E, 0x6B); // 完成闪现
const QColor kErrorRed(0xC0, 0x56, 0x4A);     // 错误
const QColor kPausedGray(0x6B, 0x71, 0x77);   // 暂停

QColor stateColor(TrayState state)
{
    switch (state) {
    case TrayState::CompletedFlash:
        return kSuccessGreen;
    case TrayState::Error:
        return kErrorRed;
    case TrayState::Paused:
        return kPausedGray;
    case TrayState::Active:
    case TrayState::Idle:
        return kBrandNavy;
    }
    return kBrandNavy;
}

QColor mixColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal k = qBound<qreal>(0.0, t, 1.0);
    return QColor(qRound(a.red() + (b.red() - a.red()) * k),
                  qRound(a.green() + (b.green() - a.green()) * k),
                  qRound(a.blue() + (b.blue() - a.blue()) * k));
}

} // namespace

TrayState trayStateFor(bool active, bool flash, bool error, bool paused)
{
    if (active)
        return TrayState::Active;
    if (flash)
        return TrayState::CompletedFlash;
    if (error)
        return TrayState::Error;
    if (paused)
        return TrayState::Paused;
    return TrayState::Idle;
}

QIcon makeTrayIcon(int phase, TrayState state)
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 圆角方块底
    p.setPen(Qt::NoPen);
    p.setBrush(stateColor(state));
    p.drawRoundedRect(QRectF(4, 4, 56, 56), 14, 14);

    // L / D 字母（米白）
    QPainterPath ld;
    ld.moveTo(12, 19);
    ld.lineTo(12, 43);
    ld.lineTo(21, 43);
    ld.moveTo(26, 19);
    ld.lineTo(31, 19);
    ld.cubicTo(36, 19, 39, 23, 39, 31);
    ld.cubicTo(39, 39, 36, 43, 31, 43);
    ld.lineTo(26, 43);
    ld.closeSubpath();
    p.setPen(QPen(kCream, 4.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(ld);

    // M 字母（青绿）；下载中按帧脉冲明暗
    QColor mColor = kAccentTeal;
    if (state == TrayState::Active) {
        const int frame = phase < 0 ? 0 : phase % 8;
        const qreal pulse = 1.0 - qAbs(frame - 4) / 4.0;
        mColor = mixColor(kPulseDark, kPulseLight, pulse);
    }
    QPainterPath m;
    m.moveTo(44, 43);
    m.lineTo(44, 20);
    m.lineTo(50, 32);
    m.lineTo(56, 20);
    m.lineTo(56, 43);
    p.setPen(QPen(mColor, 4.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(m);

    p.end();
    return QIcon(pm);
}

QString trayTooltip(bool active, int activeCount)
{
    if (active)
        return QStringLiteral("LDM · 正在下载 %1 项").arg(activeCount);
    return QStringLiteral("LDM · 开源跨平台下载器");
}
