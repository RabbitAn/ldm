# LDM 图标重设计（下载盒 + LDM 标签）设计文档

日期：2026-12-28
状态：方案 F 已选定，待批准后进入实现计划

## 意图与原因

现有图标是深墨蓝圆角方块里的 LDM 字母标，品牌清楚，但看不出“下载”。用户希望增加设计感，让人一眼看出这是下载工具，同时保留 LDM 元素。

经过两轮方案讨论，用户选定 **F · 下载盒 + LDM 标签**：

- 等距打开的盒子 + 向下落入的箭头，直接表达“下载到容器”；
- 盒子的体积、顶面、侧面、投影和高光提供设计感；
- 盒子左侧面贴一张米白标签，印着 LDM，品牌元素自然融入“包裹”；
- 继续使用深墨蓝 / 米白 / 青绿品牌色，与现有界面和落地页一致。

## 目标

- 用 F 方案替换当前图标，统一应用菜单、托盘/窗口/通知/标题栏、Chrome 扩展、Windows `.ico`、macOS `.icns`、落地页 favicon/OG 与 logo。
- 托盘图标保持现有状态语义：空闲/下载中深墨蓝底、完成闪现绿底、错误红底、暂停灰底；下载中盒子做明暗脉冲。
- 保持 16px 可辨识：即使 LDM 标签在小尺寸下糊成色块，向下箭头 + 盒形仍然清楚。
- 不新增依赖，不改变托盘状态优先级、菜单文案或窗口布局。

## 非目标

- 不改应用 UI、主题或落地页布局；只更新与托盘图标外观直接相关的描述文案，避免页面继续写“M 字母脉动”或“丝瓜络网纹球”。
- 不重命名产品，不改版本号。
- 不新增 16px 专用简化图标文件；本轮用同一份 64×64 视觉缩放到各尺寸。
- 不处理 Windows/macOS 的代码签名或安装器逻辑。
- 不新增 PNG 格式的社交分享图；`og:image` 继续指向 `docs/assets/icon.svg`（既有做法，本次不改）。

## 已考虑方案

| 方案 | 描述 | 取舍 |
|------|------|------|
| E · LDM + 双色折叠箭头 | 上方 LDM 字标，下方米白/青绿对折箭头 | 干净、16px 清楚，但仍是通用向下箭头，设计感较克制 |
| **F · 下载盒 + LDM 标签（选定）** | 等距盒子 + 向下箭头 + 侧面 LDM 标签 | 体积感最强，下载含义直接，LDM 与“包裹”结合自然；16px 标签会糊成色块 |
| G · 文件叠层 + LDM | 叠放文件 + 负形箭头 + 进度条 + 文件顶部 LDM | 最像“下载文件”，细节最多，16px 下细节容易合并 |
| H · 进度环 + LDM | 进度环内放 LDM 与向下箭头 | 紧凑、现代，但 LDM 最小，16px 基本只剩环和箭头 |

选择 F 的原因：同时满足“设计感”“看得出来是下载”“有 LDM 元素”三点，且 3D 盒形在启动器和落地页大尺寸下最有辨识度。

## 视觉规范（源 SVG）

所有静态图标以 `src/ldm/resources/ldm.svg` 为唯一源文件，64×64 viewBox：

- 圆角方块：`x=4 y=4 width=56 height=56 rx=14`，垂直渐变 `#172B46 → #0B1422`；内描边 `rgba(255,255,255,.08)`。
- 盒子：
  - 顶面开口菱形 `(13,33) (32,24) (51,33) (32,42)`，填充 `#0A1523`，描边 `#3EC6A8` 2.2，圆角连接。
  - 左前面 `(13,33) (32,42) (32,55) (13,46)`，渐变 `#4FD5B5 → #2B9C85`。
  - 右前面 `(51,33) (32,42) (32,55) (51,46)`，渐变 `#2FA58D → #1B7565`。
  - 顶边高光 `M13 33 L32 24 L51 33`，`#DDF9F1` 55% 透明度，宽 1.4。
  - 投影椭圆 `cx=32 cy=53 rx=21 ry=4`，`#050A12` 45% 透明度。
- 箭头：米白渐变 `#FFFDF7 → #E7E1D4`，线宽 7.5，圆头圆角。
  - 箭杆 `M32 8 V31`（**必须到 y=31**，否则与箭头 V 尖之间会出现一个小缺口）。
  - 箭头 `M21 22 L32 33 L43 22`。
- LDM 标签：
  - 米白平行四边形 `M14.9 36.1 L30.2 43.3 L30.2 52.2 L14.9 45 Z`，填充 `#F4F1EA`。
  - LDM 字母用路径绘制，应用透视矩阵 `matrix(0.994 0.471 0 1.1 16.4 39.5)`，描边 `#0F1B2D` 1.2，圆头圆角：
    - L：`M0 0 V4.6 H2.2`
    - D：`M3.2 0 H4.4 C5.6 0 6.2 .9 6.2 2.3 C6.2 3.7 5.6 4.6 4.4 4.6 H3.2 Z`
    - M：`M7.2 4.6 V0 L8.6 2.2 L10 0 V4.6`

完整 SVG 参考：

```xml
<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">
  <defs>
    <linearGradient id="tile" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="64">
      <stop offset="0" stop-color="#172B46"/>
      <stop offset="1" stop-color="#0B1422"/>
    </linearGradient>
    <linearGradient id="tealL" gradientUnits="userSpaceOnUse" x1="0" y1="24" x2="0" y2="55">
      <stop offset="0" stop-color="#4FD5B5"/>
      <stop offset="1" stop-color="#2B9C85"/>
    </linearGradient>
    <linearGradient id="tealR" gradientUnits="userSpaceOnUse" x1="0" y1="24" x2="0" y2="55">
      <stop offset="0" stop-color="#2FA58D"/>
      <stop offset="1" stop-color="#1B7565"/>
    </linearGradient>
    <linearGradient id="cream" gradientUnits="userSpaceOnUse" x1="0" y1="7" x2="0" y2="34">
      <stop offset="0" stop-color="#FFFDF7"/>
      <stop offset="1" stop-color="#E7E1D4"/>
    </linearGradient>
  </defs>
  <rect x="4" y="4" width="56" height="56" rx="14" fill="url(#tile)"/>
  <rect x="4.5" y="4.5" width="55" height="55" rx="13.5" fill="none" stroke="#FFFFFF" stroke-opacity=".08"/>
  <ellipse cx="32" cy="53" rx="21" ry="4" fill="#050A12" opacity=".45"/>
  <g stroke-linejoin="round" stroke-linecap="round">
    <path d="M13 33 L32 24 L51 33 L32 42 Z" fill="#0A1523" stroke="#3EC6A8" stroke-width="2.2"/>
    <path d="M13 33 L32 42 L32 55 L13 46 Z" fill="url(#tealL)"/>
    <path d="M51 33 L32 42 L32 55 L51 46 Z" fill="url(#tealR)"/>
    <path d="M13 33 L32 24 L51 33" fill="none" stroke="#DDF9F1" stroke-opacity=".55" stroke-width="1.4"/>
    <path d="M32 8 V31" fill="none" stroke="url(#cream)" stroke-width="7.5"/>
    <path d="M21 22 L32 33 L43 22" fill="none" stroke="url(#cream)" stroke-width="7.5"/>
  </g>
  <!-- 左侧面的品牌标签 -->
  <path d="M14.9 36.1 L30.2 43.3 L30.2 52.2 L14.9 45 Z" fill="#F4F1EA"/>
  <g transform="matrix(0.994 0.471 0 1.1 16.4 39.5)" fill="none" stroke="#0F1B2D" stroke-width="1.2" stroke-linecap="round" stroke-linejoin="round">
    <path d="M0 0 V4.6 H2.2"/>
    <path d="M3.2 0 H4.4 C5.6 0 6.2 .9 6.2 2.3 C6.2 3.7 5.6 4.6 4.4 4.6 H3.2 Z"/>
    <path d="M7.2 4.6 V0 L8.6 2.2 L10 0 V4.6"/>
  </g>
</svg>
```

## 托盘图标实现（QPainter）

`src/ldm/src/ui/trayicon.cpp` 的 `makeTrayIcon(int phase, TrayState state)` 继续用 `QPainter` 绘制 64×64 `QPixmap`，不依赖 SVG 渲染器；几何与上面的 SVG 一致，但为了兼容现有状态语义与 `tests/tray_icon_test.cpp`，托盘底色规则保持现状：

- 圆角方块底：`drawRoundedRect(QRectF(4, 4, 56, 56), 14, 14)`，填充 `stateColor(state)` 纯色：
  - Idle / Active：`#0F1B2D`
  - CompletedFlash：`#2E9E6B`
  - Error：`#C0564A`
  - Paused：`#6B7177`
- 内描边 `rgba(255,255,255,.08)`，位置 `(4.5, 4.5, 55, 55)` rx 13.5，不覆盖 `(10,10)` 采样点。
- 投影、盒子顶面/左右面、顶边高光、米白箭头、米白标签和 LDM 字母路径与 SVG 相同。
- 盒子颜色：
  - Idle / CompletedFlash / Error / Paused：固定品牌青绿渐变（左面 `#4FD5B5 → #2B9C85`，右面 `#2FA58D → #1B7565`）。
  - Active：盒子随 `phase` 脉冲；沿用现有公式 `frame = phase < 0 ? 0 : phase % 8`、`pulse = 1 - |frame - 4| / 4`，基准色 `c = mixColor(kPulseDark, kPulseLight, pulse)`；左面 `top = mixColor(c, kPulseLight, 0.35) → bottom = c`，右面 `top = mixColor(c, kBrandNavy, 0.12) → bottom = mixColor(c, kBrandNavy, 0.35)`。保证第 0 帧与第 4 帧图像不同。
- 箭头用 `QPen` + `QLinearGradient` 绘制，`RoundCap`/`RoundJoin`；箭杆 `M32 8 V31`，箭头 `M21 22 L32 33 L43 22`。
- 标签和 LDM 字母：先填充平行四边形，再用 `QTransform(0.994, 0.471, 0, 1.1, 16.4, 39.5)` 变换后绘制三条字母路径。
- `trayicon.h`、`trayStateFor`、`trayTooltip`、`mainwindow.cpp` 的调用保持不变。
- `tests/tray_icon_test.cpp` 现有断言应继续通过（底色采样、Active 0/4 帧差异、状态差异、提示文字）；不需要改测试，除非实现时发现 QPainter 抗锯齿影响采样点，届时只调整采样点到盒子外、标签外的纯底色区域，不改变测试意图。

## 需要同步的图标触点

| 位置 | 处理 |
|------|------|
| `src/ldm/resources/ldm.svg` | 替换为上面的完整 SVG |
| `docs/assets/icon.svg` | 复制 `ldm.svg`，落地页中英文的 favicon 与页面 logo 自动更新；`og:image` 仍指向同一 SVG（既有做法，本次不新增 PNG） |
| `src/ldm/resources/ldm.ico`、`ldm.icns` | 运行 `python3 src/ldm/resources/make_icons.py` 重新生成（依赖本机 `rsvg-convert`） |
| `extension/chrome/icons/icon16.png`、`icon48.png`、`icon128.png` | 用 `rsvg-convert -w N -h N src/ldm/resources/ldm.svg -o extension/chrome/icons/iconN.png` 重新渲染 |
| `src/ldm/src/ui/trayicon.cpp` | 按“托盘图标实现”重写 `makeTrayIcon` 的绘制部分 |
| `docs/index.html`、`docs/en/index.html` | 更新“系统通知与托盘动效”卡片里对托盘图标的描述：从“LDM 字母标识 / M 字母脉动”改为“下载盒 + LDM 标签 / 盒子脉动”；不改布局与其他文案 |
| `README.md`、`README.zh-CN.md` | 把托盘图标描述从“mesh-ball / 丝瓜络网纹球”更新为“下载盒 + LDM 标签”及对应状态颜色 |
| `src/ldm/install.sh`、`package.sh`、`package_deb.sh` | 无需改脚本；它们已经引用 `resources/ldm.svg`，重装后自动更新 |
| 本机生产程序与图标 | 测试后停止运行中的 `~/.local/bin/ldm`，运行 `src/ldm/install.sh` 重新安装二进制与图标（脚本会同步刷新桌面与图标缓存，并重写同内容的 `.desktop` / 自启项），再启动 `~/.local/bin/ldm --minimized`，确认托盘图标也换成新图 |

## 验证

1. `rsvg-convert -w 256 -h 256 src/ldm/resources/ldm.svg -o /tmp/ldm-icon-check.png`，目视确认：箭头无缺口、LDM 标签清晰、盒体层次正确。
2. 渲染 48/32/16px 预览，确认 16px 仍能辨认“向下箭头 + 盒子”，LDM 糊成标签色块可接受。
3. 运行 `python3 src/ldm/resources/make_icons.py`，用 `file` 检查 `.ico`/`.icns` 格式；检查 Chrome 三个 PNG 尺寸。
4. 编译并运行 `tests/tray_icon_test.cpp`（命令见文件头注释），确认全部 PASS；测试使用 offscreen。按项目约定，测试与回归前先停止运行中的生产程序 `~/.local/bin/ldm`。
5. 构建完整程序并做一次 `--headless`/启动检查。
6. 运行 `src/ldm/install.sh` 重新安装生产程序（`~/.local/bin/ldm`）、图标并刷新缓存，随后启动 `~/.local/bin/ldm --minimized`；用 GTK 查询确认 `lookup_icon('ldm')` 指向新图标，并确认托盘/标题栏/通知使用新图。
7. 检查 `git diff` 只包含上述图标、托盘绘制与图标描述文案改动；提交并推送后确认 GitHub Pages 的 `docs/assets/icon.svg`、中英文页面文案与线上一致。

## 已知取舍与风险

- **16px 的 LDM**：标签字母在 16px 下不可读，作为纹理存在；下载符号仍清楚。如果后续觉得小尺寸品牌不够，可再增加 16px 简化托盘/扩展图标，本轮不做。
- **托盘状态底色**：保留“底色变绿/红/灰”的旧行为，因此绿色底上青绿盒子对比度不高；箭头和标签仍是米白，状态仍可区分。若实现后目视不可接受，再改为“深墨蓝底 + 盒子变色”，并同步更新测试，但默认按本文档保留旧行为。
- **托盘与 SVG 底色差异**：SVG 用深墨蓝渐变，托盘用纯色 `#0F1B2D`（沿用测试与现有行为）；在 16–24px 下差异不可辨。
- **生成物**：`.ico`/`.icns`/PNG 为提交入库的生成物，需要本机有 `rsvg-convert` 才能重新生成；CI 构建不依赖该工具。
- **社交分享图**：`og:image` 继续是 SVG，部分社交平台不会渲染；这是既有做法，本次不扩大范围新增 PNG OG 图。
- **重新安装**：托盘/窗口/通知图标编译进 `~/.local/bin/ldm`，只覆盖 SVG 不会更新正在运行的程序；因此必须按验证步骤重新安装并重启生产程序。
