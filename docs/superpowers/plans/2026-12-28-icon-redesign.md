# LDM 图标重设计（下载盒 + LDM 标签）Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 用“下载盒 + LDM 标签”方案替换 LDM 当前图标，覆盖静态图标、托盘/窗口/通知图标、Chrome 扩展、Windows/macOS 图标、落地页与文档文案，并重新安装运行中的生产程序。

**Architecture:** 以 `src/ldm/resources/ldm.svg` 为唯一静态源，复制到 `docs/assets/icon.svg`，再用 `rsvg-convert` 生成 Chrome PNG 和 `.ico`/`.icns`。托盘图标继续由 `trayicon.cpp` 的 `makeTrayIcon()` 用 `QPainter` 实时绘制（不依赖 SVG 渲染器），几何与源 SVG 一致，并保留现有托盘状态底色与 Active 脉冲逻辑（脉冲从 M 改为盒子）。

**Tech Stack:** SVG + `rsvg-convert`、Python 标准库、Qt 5 Widgets/Gui（`QPainter`、`QLinearGradient`、`QTransform`）、C++17、qmake/make、GTK 图标缓存。

**Spec:** `docs/superpowers/specs/2026-12-28-icon-redesign-design.md`

## Global Constraints

- 回复用中文；代码注释和文档用中文；`README.md` 保持英文，`README.zh-CN.md` 用中文。
- 提交/推送不署名 Claude，只使用 GitHub 账户名。
- 测试/回归前停止运行中的生产程序 `~/.local/bin/ldm`，完成后重启 `~/.local/bin/ldm --minimized`。
- 清理 `/tmp` 临时文件；禁止扫描 Chrome 扩展数据库/偏好。
- 不新增依赖；本机生成 `.ico`/`.icns`/PNG 需要 `rsvg-convert`，生成物提交入库。
- 保留 `trayStateFor` 的优先级与托盘状态底色：Idle/Active `#0F1B2D`、CompletedFlash `#2E9E6B`、Error `#C0564A`、Paused `#6B7177`。
- 图标箭头必须使用 `M32 8 V31`，避免箭头与 V 尖之间出现缺口。

## Review Focus

1. **16px 可读性**：LDM 标签缩成色块后，向下箭头 + 盒形仍要能辨认；由 Task 2 渲染 16px 预览并目视检查。
2. **箭头连接处**：箭杆必须在 `(32,27)` 处是米白而不是深色缺口；由 Task 1 的 `grep` 与 Task 3 的像素测试覆盖。
3. **托盘状态与脉冲**：Active 第 0/4 帧不同，完成/错误/暂停图标彼此不同且底色正确；由 Task 3 的现有测试覆盖。
4. **LDM 标签**：标签中心 `(25,45)` 为米白、透视字母不越出标签；由 Task 3 的像素测试 + 目视检查覆盖。
5. **安装后的真实程序**：托盘/窗口图标编译进 `~/.local/bin/ldm`，只替换 SVG 不够；由 Task 5 的 `cmp` 与重启验证覆盖。

---

### Task 1: 替换源 SVG 与落地页 SVG

**Files:**
- Modify: `src/ldm/resources/ldm.svg`
- Modify: `docs/assets/icon.svg`

**Interfaces:**
- Consumes: 设计文档“视觉规范（源 SVG）”中的完整 SVG 参考（注意箭杆是 `M32 8 V31`）。
- Produces: 新的 64×64 主 SVG；`docs/assets/icon.svg` 与它逐字节一致，供落地页 favicon/logo 和 Task 2 的生成脚本使用。

- [ ] **Step 1: 写入新的 `src/ldm/resources/ldm.svg`**

用设计文档“完整 SVG 参考”代码块替换整个文件，确认保留 XML 声明、`width="64" height="64" viewBox="0 0 64 64"`、四个渐变（`tile`、`tealL`、`tealR`、`cream`）、盒子、`M32 8 V31` 箭杆、`M21 22 L32 33 L43 22` 箭头、LDM 标签和透视字母路径。

- [ ] **Step 2: 同步 `docs/assets/icon.svg`**

```bash
cp src/ldm/resources/ldm.svg docs/assets/icon.svg
```

- [ ] **Step 3: 验证 SVG 内容与渲染**

Run:
```bash
cmp src/ldm/resources/ldm.svg docs/assets/icon.svg
grep -q 'M32 8 V31' src/ldm/resources/ldm.svg
grep -q 'M14.9 36.1 L30.2 43.3 L30.2 52.2 L14.9 45 Z' src/ldm/resources/ldm.svg
rsvg-convert -w 256 -h 256 src/ldm/resources/ldm.svg -o /tmp/ldm-icon-256.png
rsvg-convert -w 48 -h 48 src/ldm/resources/ldm.svg -o /tmp/ldm-icon-48.png
rsvg-convert -w 16 -h 16 src/ldm/resources/ldm.svg -o /tmp/ldm-icon-16.png
file /tmp/ldm-icon-256.png /tmp/ldm-icon-48.png /tmp/ldm-icon-16.png
```
Expected: `cmp`/`grep` 退出码 0；三个 PNG 均为对应尺寸的 PNG；打开 256px 预览确认箭头无缺口、LDM 标签在盒子左侧面、盒子有顶面/左右面和投影。

- [ ] **Step 4: 清理临时预览并提交**

```bash
rm -f /tmp/ldm-icon-256.png /tmp/ldm-icon-48.png /tmp/ldm-icon-16.png
git add src/ldm/resources/ldm.svg docs/assets/icon.svg
git commit -m "feat: 更新 LDM 图标为下载盒方案"
```

---

### Task 2: 重新生成 Windows/macOS 图标与 Chrome 扩展图标

**Files:**
- Modify: `src/ldm/resources/ldm.ico`
- Modify: `src/ldm/resources/ldm.icns`
- Modify: `extension/chrome/icons/icon16.png`
- Modify: `extension/chrome/icons/icon48.png`
- Modify: `extension/chrome/icons/icon128.png`

**Interfaces:**
- Consumes: Task 1 的 `src/ldm/resources/ldm.svg`。
- Produces: 与源 SVG 一致的 `.ico`（7 个尺寸）、`.icns`（7 个块）和 Chrome 16/48/128 PNG；`manifest.json`/`popup.html` 路径无需改动。

- [ ] **Step 1: 重新生成 `.ico` 与 `.icns`**

Run:
```bash
python3 src/ldm/resources/make_icons.py
```
Expected: 输出“已生成：...ldm.ico（7 个尺寸）...ldm.icns（7 个块）”。

- [ ] **Step 2: 重新渲染 Chrome 扩展图标**

```bash
for s in 16 48 128; do
  rsvg-convert -w "$s" -h "$s" src/ldm/resources/ldm.svg -o "extension/chrome/icons/icon${s}.png"
done
```

- [ ] **Step 3: 验证生成物格式与尺寸**

Run:
```bash
file src/ldm/resources/ldm.ico src/ldm/resources/ldm.icns \
     extension/chrome/icons/icon16.png extension/chrome/icons/icon48.png extension/chrome/icons/icon128.png
python3 - <<'PY'
import struct
for path, size in [
    ("extension/chrome/icons/icon16.png", 16),
    ("extension/chrome/icons/icon48.png", 48),
    ("extension/chrome/icons/icon128.png", 128),
]:
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    w, h = struct.unpack(">II", data[16:24])
    assert (w, h) == (size, size), (path, w, h)
ico = open("src/ldm/resources/ldm.ico", "rb").read()
assert ico[:4] == b"\x00\x00\x01\x00"
assert struct.unpack("<H", ico[4:6])[0] == 7
icns = open("src/ldm/resources/ldm.icns", "rb").read()
assert icns[:4] == b"icns"
print("icons ok")
PY
```
Expected: `file` 识别 ICO/ICNS/PNG；Python 输出 `icons ok`；打开 16px PNG 确认仍能看出向下箭头 + 盒子。

- [ ] **Step 4: 提交**

```bash
git add src/ldm/resources/ldm.ico src/ldm/resources/ldm.icns \
        extension/chrome/icons/icon16.png extension/chrome/icons/icon48.png extension/chrome/icons/icon128.png
git commit -m "chore: 重新生成各平台图标与扩展图标"
```

---

### Task 3: 重写托盘/窗口图标绘制并补充测试

**Files:**
- Modify: `tests/tray_icon_test.cpp`
- Modify: `src/ldm/src/ui/trayicon.cpp`

**Interfaces:**
- Consumes: `TrayState`、`trayStateFor(bool, bool, bool, bool)`、`QIcon makeTrayIcon(int phase = -1, TrayState state = TrayState::Idle)`（均保持不变）。
- Produces: 与源 SVG 同构的 QPainter 绘制；`trayicon.h`、`mainwindow.cpp` 无需修改。

- [ ] **Step 1: 在 `tests/tray_icon_test.cpp` 写失败测试**

在“底色取值符合固定品牌色”检查之后、“提示文字”之前加入：

```cpp
    // 新图标：标签、箭杆连接处与盒体右面
    const QImage idleImg = makeTrayIcon().pixmap(64, 64).toImage();
    check("LDM 标签为米白",
          idleImg.pixelColor(25, 45) == QColor(0xF4, 0xF1, 0xEA),
          idleImg.pixelColor(25, 45).name());
    const QColor shaft = idleImg.pixelColor(32, 27);
    check("箭杆与箭头连接处为米白（无缺口）",
          shaft.red() > 200 && shaft.green() > 190 && shaft.blue() > 170,
          shaft.name());
    const QColor boxFace = idleImg.pixelColor(40, 47);
    check("盒体右面为青绿",
          boxFace.red() < 120 && boxFace.green() > 90 && boxFace.blue() > 80,
          boxFace.name());
```

- [ ] **Step 2: 编译并运行，确认新测试失败**

```bash
mkdir -p tests/tmp
g++ -std=c++17 -fPIC -I src/ldm/src $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core) \
    tests/tray_icon_test.cpp src/ldm/src/ui/trayicon.cpp \
    $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core) -o tests/tmp/tray_icon_test
QT_QPA_PLATFORM=offscreen tests/tmp/tray_icon_test
```
Expected: 旧的 `trayicon.cpp` 下，新增的“LDM 标签为米白”“箭杆与箭头连接处为米白”“盒体右面为青绿”三项 FAIL，其余旧断言 PASS。

- [ ] **Step 3: 按设计文档重写 `makeTrayIcon()`**

只改 `src/ldm/src/ui/trayicon.cpp` 的绘制部分，保留 `stateColor`、`mixColor`、`trayStateFor`、`trayTooltip`。实现要点：

- 在匿名命名空间加入颜色常量：
  - `kBoxLeftTop(0x4F, 0xD5, 0xB5)`、`kBoxLeftBottom(0x2B, 0x9C, 0x85)`
  - `kBoxRightTop(0x2F, 0xA5, 0x8D)`、`kBoxRightBottom(0x1B, 0x75, 0x65)`
  - `kBoxOpening(0x0A, 0x15, 0x23)`、`kShadow(0x05, 0x0A, 0x12)`
  - `kArrowTop(0xFF, 0xFD, 0xF7)`、`kArrowBottom(0xE7, 0xE1, 0xD4)`
  - `kRimHighlight(0xDD, 0xF9, 0xF1)`
- 绘制顺序与设计文档“托盘图标实现（QPainter）”一致：
  1. 圆角方块底 `QRectF(4, 4, 56, 56)` rx 14，填充 `stateColor(state)`；内描边 `rgba(255,255,255,.08)`。
  2. 投影椭圆 `cx=32 cy=53 rx=21 ry=4`，`kShadow` alpha 45%。
  3. 盒子顶面菱形 `(13,33) (32,24) (51,33) (32,42)`，填充 `kBoxOpening`，描边 `kAccentTeal` 2.2、圆角连接。
  4. 左/右前面多边形填充 `QLinearGradient(0, 24, 0, 55)`：
     - Idle/CompletedFlash/Error/Paused 使用固定青绿渐变（左面 `kBoxLeftTop→kBoxLeftBottom`，右面 `kBoxRightTop→kBoxRightBottom`）。
     - Active 使用 `frame = phase < 0 ? 0 : phase % 8`、`pulse = 1 - qAbs(frame - 4) / 4.0`、`c = mixColor(kPulseDark, kPulseLight, pulse)`；左面 `mixColor(c, kPulseLight, 0.35) → c`，右面 `mixColor(c, kBrandNavy, 0.12) → mixColor(c, kBrandNavy, 0.35)`。
  5. 顶边高光 `M13 33 L32 24 L51 33`，`kRimHighlight` alpha 55%，宽 1.4。
  6. 箭头：`QPen(QBrush(QLinearGradient(0, 8, 0, 33)), 7.5, SolidLine, RoundCap, RoundJoin)`，渐变 `kArrowTop → kArrowBottom`；绘制 `M32 8 V31` 与 `M21 22 L32 33 L43 22`。
  7. 标签平行四边形 `M14.9 36.1 L30.2 43.3 L30.2 52.2 L14.9 45 Z`，填充 `kCream`。
  8. 保存 painter 状态，应用 `QTransform(0.994, 0.471, 0, 1.1, 16.4, 39.5)`，用 `QPen(kBrandNavy, 1.2, SolidLine, RoundCap, RoundJoin)` 绘制 LDM 三条字母路径（L、D、M，路径见设计文档），再恢复状态。

- [ ] **Step 4: 重新编译并运行托盘测试**

```bash
g++ -std=c++17 -fPIC -I src/ldm/src $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core) \
    tests/tray_icon_test.cpp src/ldm/src/ui/trayicon.cpp \
    $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core) -o tests/tmp/tray_icon_test
QT_QPA_PLATFORM=offscreen tests/tmp/tray_icon_test
```
Expected: 全部 PASS，输出 `ALL PASS`。

- [ ] **Step 5: 提交**

```bash
git add tests/tray_icon_test.cpp src/ldm/src/ui/trayicon.cpp
git commit -m "feat: 托盘图标改为下载盒与 LDM 标签"
```

---

### Task 4: 更新落地页与 README 中的图标描述

**Files:**
- Modify: `docs/index.html:642`
- Modify: `docs/en/index.html:642`
- Modify: `README.md:29`
- Modify: `README.zh-CN.md:32`

**Interfaces:**
- Consumes: 设计文档“需要同步的图标触点”与 Task 3 的最终外观（盒子脉动、完成绿、错误红、暂停灰）。
- Produces: 与图标一致的描述文案；不改布局和其他文案。

- [ ] **Step 1: 更新中文落地页与中文 README**

`docs/index.html` 中该段改为：
```html
          <p>收到下载请求与下载完成都会弹出系统通知。托盘图标为「下载盒 + LDM 标签」：下载中盒子青绿脉动，完成闪现绿色，暂停灰色、错误红色，一眼可辨。</p>
```

`README.zh-CN.md` 中该条开头改为：
```markdown
- **托盘与自启**：下载盒 + LDM 标签托盘图标，按状态变色（下载中青绿盒子脉动循环、完成绿色闪现、出错红色、暂停灰色、空闲静止）；托盘菜单顶部显示应用图标与 LDM 标题；收到下载请求、下载完成与校验失败时弹出系统桌面通知（Linux 通过 `org.freedesktop.Notifications` D-Bus 服务，不可用时回退托盘气泡；Windows/macOS 使用托盘气泡/系统通知中心；`--headless` 模式不弹）；关闭窗口最小化到托盘、开机自启（Linux XDG autostart / Windows 注册表 Run 键 / macOS LaunchAgent）
```

- [ ] **Step 2: 更新英文落地页与英文 README**

`docs/en/index.html` 中该段改为：
```html
          <p>System notifications appear when a download request arrives and when a download completes. The tray icon is a download box with an LDM label: the box pulses teal while downloading, flashes green on completion, and shows grey for paused and red for errors, recognizable at a glance.</p>
```

`README.md` 中该条开头改为：
```markdown
- **Tray and autostart**: download-box tray icon with an LDM label that changes color by state (teal box pulsing while downloading, green flash on completion, red on error, gray when paused, static when idle); tray menu header shows the app icon and LDM title. System notifications appear on incoming download requests, download completion and verification failure (via `org.freedesktop.Notifications` D-Bus on Linux, falling back to tray balloons; not shown in `--headless` mode). Closing the window minimizes to the tray; optional launch at login (XDG autostart on Linux, registry Run key on Windows, LaunchAgent on macOS).
```

- [ ] **Step 3: 验证旧描述已清除**

Run:
```bash
if grep -n 'M 字母脉动\|M pulses while downloading\|mesh-ball\|丝瓜络网纹球' \
    docs/index.html docs/en/index.html README.md README.zh-CN.md; then
  echo "仍有旧图标描述"; exit 1
fi
grep -n '下载盒 + LDM 标签' docs/index.html README.zh-CN.md
grep -n 'download box with an LDM label' docs/en/index.html
grep -n 'download-box tray icon' README.md
```
Expected: 第一个 `if` 不输出且退出 0；后面四行都能找到新描述。

- [ ] **Step 4: 提交**

```bash
git add docs/index.html docs/en/index.html README.md README.zh-CN.md
git commit -m "docs: 同步下载盒图标描述"
```

---

### Task 5: 停止生产程序、测试、构建、重新安装并重启

**Files:**
- Verify: `src/ldm/build/ldm`、`~/.local/bin/ldm`、`~/.local/share/icons/hicolor/scalable/apps/ldm.svg`
- 无源码改动。

**Interfaces:**
- Consumes: Task 1–4 的全部改动。
- Produces: 运行中的 `~/.local/bin/ldm --minimized` 使用新二进制；桌面菜单/托盘/窗口图标均为新图。

- [ ] **Step 1: 停止运行中的生产程序**

```bash
pkill -f '[.]local/bin/ldm' || true
sleep 1
! pgrep -f '[.]local/bin/ldm'
```
Expected: `pgrep` 无输出（退出码 0）。

- [ ] **Step 2: 运行托盘测试与构建**

```bash
mkdir -p tests/tmp
g++ -std=c++17 -fPIC -I src/ldm/src $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core) \
    tests/tray_icon_test.cpp src/ldm/src/ui/trayicon.cpp \
    $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core) -o tests/tmp/tray_icon_test
QT_QPA_PLATFORM=offscreen tests/tmp/tray_icon_test
mkdir -p src/ldm/build
cd src/ldm/build && qmake ../ldm.pro && make -j"$(nproc)"
```
Expected: 测试输出 `ALL PASS`；`make` 成功生成 `src/ldm/build/ldm`。

- [ ] **Step 3: 重新安装程序与图标**

```bash
cd /home/Computer/ndm-re
src/ldm/install.sh
cmp src/ldm/build/ldm "$HOME/.local/bin/ldm"
cmp src/ldm/resources/ldm.svg "$HOME/.local/share/icons/hicolor/scalable/apps/ldm.svg"
```
Expected: `install.sh` 输出安装路径；两个 `cmp` 无输出且退出码 0。

- [ ] **Step 4: 验证 GTK 能解析到新图标**

```bash
python3 - <<'PY'
import gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk
theme = Gtk.IconTheme.get_default()
info = theme.lookup_icon("ldm", 48, 0)
assert info is not None, "lookup_icon('ldm') 返回空"
print(info.get_filename())
PY
```
Expected: 输出包含 `~/.local/share/icons/hicolor/scalable/apps/ldm.svg` 的路径。

- [ ] **Step 5: 重启生产程序并确认进程**

```bash
nohup "$HOME/.local/bin/ldm" --minimized >/dev/null 2>&1 &
sleep 1
pgrep -af '[.]local/bin/ldm'
```
Expected: 输出包含 `~/.local/bin/ldm --minimized` 的进程行。

- [ ] **Step 6: 清理临时文件并检查工作区**

```bash
rm -rf tests/tmp
rm -f /tmp/ldm-icon-*.png
git status --short
```
Expected: 工作区干净；若 `tests/tmp` 被忽略也可，但不要留下未跟踪的临时文件。
