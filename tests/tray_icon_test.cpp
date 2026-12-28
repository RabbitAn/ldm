// 托盘图标模块测试（不依赖窗口，使用 offscreen 平台）
// 编译（在仓库根目录执行）：
//   mkdir -p tests/tmp
/*   g++ -std=c++17 -fPIC -I src/ldm/src $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core) \
       tests/tray_icon_test.cpp src/ldm/src/ui/trayicon.cpp \
       $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core) -o tests/tmp/tray_icon_test
// 运行：QT_QPA_PLATFORM=offscreen tests/tmp/tray_icon_test */
#include <QApplication>
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QString>
#include <cstdio>

#include "ui/trayicon.h"

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    int fails = 0;
    auto check = [&fails](const char* name, bool cond, const QString& detail = QString()) {
        if (cond) {
            printf("  PASS  %s\n", name);
        } else {
            ++fails;
            printf("  FAIL  %s  %s\n", name, qPrintable(detail));
        }
    };

    // 状态优先级：Active > CompletedFlash > Error > Paused > Idle
    check("优先级 Active 最高",
          trayStateFor(true, true, true, true) == TrayState::Active);
    check("优先级 CompletedFlash 次之",
          trayStateFor(false, true, true, true) == TrayState::CompletedFlash);
    check("优先级 Error 再次之",
          trayStateFor(false, false, true, true) == TrayState::Error);
    check("优先级 Paused 再次之",
          trayStateFor(false, false, false, true) == TrayState::Paused);
    check("全 false 为 Idle",
          trayStateFor(false, false, false, false) == TrayState::Idle);

    // 动画帧不同应生成不同图标
    check("Active 第 0 帧与第 4 帧图标不同",
          makeTrayIcon(0, TrayState::Active).cacheKey()
              != makeTrayIcon(4, TrayState::Active).cacheKey());
    check("Active 第 0 帧与第 4 帧图像不同",
          makeTrayIcon(0, TrayState::Active).pixmap(64, 64).toImage()
              != makeTrayIcon(4, TrayState::Active).pixmap(64, 64).toImage());

    // 不同状态图标应不同
    const qint64 keyIdle = makeTrayIcon().cacheKey();
    const qint64 keyFlash = makeTrayIcon(-1, TrayState::CompletedFlash).cacheKey();
    const qint64 keyError = makeTrayIcon(-1, TrayState::Error).cacheKey();
    const qint64 keyPaused = makeTrayIcon(-1, TrayState::Paused).cacheKey();
    check("完成闪现与空闲图标不同", keyFlash != keyIdle);
    check("错误与空闲图标不同", keyError != keyIdle);
    check("暂停与空闲图标不同", keyPaused != keyIdle);
    check("错误与暂停图标不同", keyError != keyPaused);
    check("完成闪现与错误图标不同", keyFlash != keyError);

    // 底色取值符合固定品牌色（取圆角方块内非字形区域像素）
    auto bgAt = [](TrayState state) {
        return makeTrayIcon(-1, state).pixmap(64, 64).toImage().pixelColor(10, 10);
    };
    check("下载中/空闲底色为深墨蓝", bgAt(TrayState::Idle) == QColor(0x0F, 0x1B, 0x2D));
    check("完成闪现底色为绿", bgAt(TrayState::CompletedFlash) == QColor(0x2E, 0x9E, 0x6B));
    check("错误底色为红", bgAt(TrayState::Error) == QColor(0xC0, 0x56, 0x4A));
    check("暂停底色为灰", bgAt(TrayState::Paused) == QColor(0x6B, 0x71, 0x77));

    // 新图标：标签、箭杆连接处与盒体右面
    const QImage idleImg = makeTrayIcon().pixmap(64, 64).toImage();
    check("LDM 标签为米白",
          idleImg.pixelColor(28, 45) == QColor(0xF4, 0xF1, 0xEA),
          idleImg.pixelColor(28, 45).name());
    const QColor shaft = idleImg.pixelColor(32, 27);
    check("箭杆与箭头连接处为米白（无缺口）",
          shaft.red() > 200 && shaft.green() > 190 && shaft.blue() > 170,
          shaft.name());
    const QColor tip = idleImg.pixelColor(32, 32);
    check("箭杆与 V 尖连接处为米白（无缺口）",
          tip.red() > 200 && tip.green() > 190 && tip.blue() > 170,
          tip.name());
    const QColor boxFace = idleImg.pixelColor(40, 47);
    check("盒体右面为青绿",
          boxFace.red() < 120 && boxFace.green() > 90 && boxFace.blue() > 80,
          boxFace.name());

    // 提示文字
    check("下载中提示文字",
          trayTooltip(true, 2) == QStringLiteral("LDM · 正在下载 2 项"),
          trayTooltip(true, 2));
    check("空闲提示文字为默认文案",
          trayTooltip(false, 0) == QStringLiteral("LDM · 开源跨平台下载器"),
          trayTooltip(false, 0));

    if (fails == 0) {
        printf("ALL PASS\n");
        return 0;
    }
    printf("%d FAILED\n", fails);
    return 1;
}
