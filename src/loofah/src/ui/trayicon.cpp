#include "ui/trayicon.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTransform>
#include <QtMath>

namespace {

// 托盘图标固定品牌色（不随界面深浅主题变化）
const QColor kInkGreen(0x10, 0x23, 0x1C);     // 下载中 / 空闲底色（墨绿）
const QColor kCream(0xF6, 0xF1, 0xE3);        // 网纹主色（米白）
const QColor kFreshGreen(0x7B, 0xC4, 0x7F);   // 下载中点缀弧线（嫩绿）
const QColor kSuccessGreen(0x2E, 0x7D, 0x4F); // 完成闪现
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
        return kInkGreen;
    }
    return kInkGreen;
}

// 构造椭圆弧线：Qt 角度以 3 点钟为 0°、逆时针为正，起点显式 moveTo 避免连线到原点
QPainterPath arcPath(const QRectF& rect, qreal startAngle, qreal sweepLength)
{
    QPainterPath path;
    const QPointF center = rect.center();
    const qreal rx = rect.width() / 2.0;
    const qreal ry = rect.height() / 2.0;
    const qreal startRad = qDegreesToRadians(startAngle);
    path.moveTo(center.x() + rx * qCos(startRad), center.y() - ry * qSin(startRad));
    path.arcTo(rect, startAngle, sweepLength);
    return path;
}

// 与主 SVG 同构的丝瓜络网纹球路径：外轮廓 + 2 条经线弧 + 2 条纬线弧
struct MeshBallPaths {
    QPainterPath outline;
    QPainterPath leftMeridian;
    QPainterPath rightMeridian;
    QPainterPath upperParallel;
    QPainterPath lowerParallel;
};

MeshBallPaths meshBallPaths()
{
    MeshBallPaths paths;
    paths.outline.addEllipse(QPointF(32, 32), 18, 18);
    // 经线：椭圆 rx=9、ry=18，从顶点 (32,14) 分别向左/向右弯到底点 (32,50)
    const QRectF meridianRect(23, 14, 18, 36);
    paths.leftMeridian = arcPath(meridianRect, 90, 180);
    paths.rightMeridian = arcPath(meridianRect, 90, -180);
    // 纬线：椭圆 rx=18、ry=9，从左端 (14,32) 分别向上/向下弯到右端 (50,32)
    const QRectF parallelRect(14, 23, 36, 18);
    paths.upperParallel = arcPath(parallelRect, 180, -180);
    paths.lowerParallel = arcPath(parallelRect, 180, 180);
    return paths;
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

    const MeshBallPaths mesh = meshBallPaths();
    const QPen meshPen(kCream, 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(meshPen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(mesh.outline);
    p.drawPath(mesh.leftMeridian);
    p.drawPath(mesh.rightMeridian);
    p.drawPath(mesh.upperParallel);
    p.drawPath(mesh.lowerParallel);

    // 下载中：嫩绿点缀弧线沿球面旋转（phase 0 与 phase 4 分别为上、下纬线弧）
    if (state == TrayState::Active) {
        const int frame = phase < 0 ? 0 : phase % 8;
        const qreal angle = -45.0 * frame;
        QTransform rotate;
        rotate.translate(32, 32);
        rotate.rotate(angle);
        rotate.translate(-32, -32);
        const QPainterPath accent = rotate.map(mesh.upperParallel);
        const QPen accentPen(kFreshGreen, 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(accentPen);
        p.drawPath(accent);
    }

    p.end();
    return QIcon(pm);
}

QString trayTooltip(bool active, int activeCount)
{
    if (active)
        return QStringLiteral("Loofah · 正在下载 %1 项").arg(activeCount);
    return QStringLiteral("Loofah · 开源跨平台下载器");
}
