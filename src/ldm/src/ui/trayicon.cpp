#include "ui/trayicon.h"

#include <QColor>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QTransform>

namespace {

// 托盘图标固定品牌色（不随界面深浅主题变化）
const QColor kBrandNavy(0x0F, 0x1B, 0x2D);   // 下载中 / 空闲底色（深墨蓝）
const QColor kCream(0xF4, 0xF1, 0xEA);       // LDM 标签米白
const QColor kAccentTeal(0x3E, 0xC6, 0xA8);  // 盒子顶面描边青绿
const QColor kPulseDark(0x2E, 0xA8, 0x8E);   // 下载中盒子脉冲暗端
const QColor kPulseLight(0x8F, 0xF0, 0xDC);  // 下载中盒子脉冲亮端
const QColor kSuccessGreen(0x2E, 0x9E, 0x6B); // 完成闪现
const QColor kErrorRed(0xC0, 0x56, 0x4A);     // 错误
const QColor kPausedGray(0x6B, 0x71, 0x77);   // 暂停
// 下载盒与标签配色
const QColor kBoxLeftTop(0x4F, 0xD5, 0xB5);
const QColor kBoxLeftBottom(0x2B, 0x9C, 0x85);
const QColor kBoxRightTop(0x2F, 0xA5, 0x8D);
const QColor kBoxRightBottom(0x1B, 0x75, 0x65);
const QColor kBoxOpening(0x0A, 0x15, 0x23);
const QColor kShadow(0x05, 0x0A, 0x12);
const QColor kArrowTop(0xFF, 0xFD, 0xF7);
const QColor kArrowBottom(0xE7, 0xE1, 0xD4);
const QColor kRimHighlight(0xDD, 0xF9, 0xF1);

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

    // 1. 圆角方块底与内描边
    p.setPen(Qt::NoPen);
    p.setBrush(stateColor(state));
    p.drawRoundedRect(QRectF(4, 4, 56, 56), 14, 14);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, qRound(255 * 0.08)), 1.0));
    p.drawRoundedRect(QRectF(4.5, 4.5, 55, 55), 13.5, 13.5);

    // 2. 投影椭圆
    p.setPen(Qt::NoPen);
    QColor shadow = kShadow;
    shadow.setAlpha(qRound(255 * 0.45));
    p.setBrush(shadow);
    p.drawEllipse(QPointF(32, 53), 21, 4);

    // 3. 盒子顶面开口菱形
    QPolygonF opening;
    opening << QPointF(13, 33) << QPointF(32, 24)
            << QPointF(51, 33) << QPointF(32, 42);
    p.setBrush(kBoxOpening);
    p.setPen(QPen(kAccentTeal, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolygon(opening);

    // 4. 左/右前面（下载中按帧脉冲）
    QColor leftTop = kBoxLeftTop;
    QColor leftBottom = kBoxLeftBottom;
    QColor rightTop = kBoxRightTop;
    QColor rightBottom = kBoxRightBottom;
    if (state == TrayState::Active) {
        const int frame = phase < 0 ? 0 : phase % 8;
        const qreal pulse = 1.0 - qAbs(frame - 4) / 4.0;
        const QColor c = mixColor(kPulseDark, kPulseLight, pulse);
        leftTop = mixColor(c, kPulseLight, 0.35);
        leftBottom = c;
        rightTop = mixColor(c, kBrandNavy, 0.12);
        rightBottom = mixColor(c, kBrandNavy, 0.35);
    }
    QLinearGradient leftGrad(0, 24, 0, 55);
    leftGrad.setColorAt(0, leftTop);
    leftGrad.setColorAt(1, leftBottom);
    QLinearGradient rightGrad(0, 24, 0, 55);
    rightGrad.setColorAt(0, rightTop);
    rightGrad.setColorAt(1, rightBottom);

    QPolygonF leftFace;
    leftFace << QPointF(13, 33) << QPointF(32, 42)
             << QPointF(32, 55) << QPointF(13, 46);
    QPolygonF rightFace;
    rightFace << QPointF(51, 33) << QPointF(32, 42)
              << QPointF(32, 55) << QPointF(51, 46);
    p.setPen(QPen(Qt::NoPen));
    p.setBrush(leftGrad);
    p.drawPolygon(leftFace);
    p.setBrush(rightGrad);
    p.drawPolygon(rightFace);

    // 5. 顶边高光
    QPainterPath rim;
    rim.moveTo(13, 33);
    rim.lineTo(32, 24);
    rim.lineTo(51, 33);
    QColor rimColor = kRimHighlight;
    rimColor.setAlpha(qRound(255 * 0.55));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(rimColor, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(rim);

    // 6. 米白箭头（箭杆必须到 y=31，避免与箭头 V 尖之间出现缺口）
    QLinearGradient arrowGrad(0, 8, 0, 33);
    arrowGrad.setColorAt(0, kArrowTop);
    arrowGrad.setColorAt(1, kArrowBottom);
    QPainterPath arrow;
    arrow.moveTo(32, 8);
    arrow.lineTo(32, 31);
    arrow.moveTo(21, 22);
    arrow.lineTo(32, 33);
    arrow.lineTo(43, 22);
    p.setPen(QPen(QBrush(arrowGrad), 7.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(arrow);

    // 7. 左侧面米白标签
    QPainterPath label;
    label.moveTo(14.9, 36.1);
    label.lineTo(30.2, 43.3);
    label.lineTo(30.2, 52.2);
    label.lineTo(14.9, 45);
    label.closeSubpath();
    p.setPen(QPen(Qt::NoPen));
    p.setBrush(kCream);
    p.drawPath(label);

    // 8. LDM 字母（透视变换后描边）
    p.save();
    p.setTransform(QTransform(0.994, 0.471, 0, 1.1, 16.4, 39.5));
    QPainterPath lPath;
    lPath.moveTo(0, 0);
    lPath.lineTo(0, 4.6);
    lPath.lineTo(2.2, 4.6);
    QPainterPath dPath;
    dPath.moveTo(3.2, 0);
    dPath.lineTo(4.4, 0);
    dPath.cubicTo(5.6, 0, 6.2, 0.9, 6.2, 2.3);
    dPath.cubicTo(6.2, 3.7, 5.6, 4.6, 4.4, 4.6);
    dPath.lineTo(3.2, 4.6);
    dPath.closeSubpath();
    QPainterPath mPath;
    mPath.moveTo(7.2, 4.6);
    mPath.lineTo(7.2, 0);
    mPath.lineTo(8.6, 2.2);
    mPath.lineTo(10, 0);
    mPath.lineTo(10, 4.6);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kBrandNavy, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(lPath);
    p.drawPath(dPath);
    p.drawPath(mPath);
    p.restore();

    p.end();
    return QIcon(pm);
}

QString trayTooltip(bool active, int activeCount)
{
    if (active)
        return QStringLiteral("LDM · 正在下载 %1 项").arg(activeCount);
    return QStringLiteral("LDM · 开源跨平台下载器");
}
