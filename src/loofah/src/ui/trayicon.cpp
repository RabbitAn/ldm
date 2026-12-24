#include "ui/trayicon.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

// 托盘图标固定品牌色（不随界面深浅主题变化）
const QColor kBrandBlue(0x1D, 0x5F, 0xA8);   // 下载中 / 空闲
const QColor kSuccessGreen(0x2E, 0x7D, 0x4F); // 完成闪现
const QColor kErrorRed(0xA2, 0x3A, 0x2C);     // 错误
const QColor kPausedGray(0x6B, 0x71, 0x77);   // 暂停
const QColor kGlyphWhite(0xFC, 0xFB, 0xF8);   // 字形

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
        return kBrandBlue;
    }
    return kBrandBlue;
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

    // 下载中：箭头及右竖下段按帧上下跳动
    static const qreal kOffsets[8] = {0, 2, 3, 4, 4, 3, 2, 1};
    const bool animated = phase >= 0 && state == TrayState::Active;
    const qreal dy = animated ? kOffsets[phase % 8] : 0.0;

    const QPen pen(kGlyphWhite, 4.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);

    // 字母 N：左竖、斜线、右竖上段
    p.drawLine(QPointF(20.5, 16), QPointF(20.5, 44));
    p.drawLine(QPointF(20.5, 16), QPointF(43.5, 44));
    p.drawLine(QPointF(43.5, 16), QPointF(43.5, 35));

    // 右竖下段与向下箭头（随动画偏移）
    p.drawLine(QPointF(43.5, 35), QPointF(43.5, 39 + dy));
    QPainterPath arrow;
    arrow.moveTo(37, 39.5 + dy);
    arrow.lineTo(43.5, 46 + dy);
    arrow.lineTo(50, 39.5 + dy);
    p.drawPath(arrow);

    p.end();
    return QIcon(pm);
}

QString trayTooltip(bool active, int activeCount)
{
    if (active)
        return QStringLiteral("NeatDM · 正在下载 %1 项").arg(activeCount);
    return QStringLiteral("NeatDM · Neat Download Manager for Linux");
}
