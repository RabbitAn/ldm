# Loofah 改名与品牌重塑实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把项目从 `neatdm-linux` / NeatDM 彻底改名为 Loofah（v2.0.0），替换丝瓜络网纹球图标与绿色品牌色，自动迁移旧版数据与自启，并更新扩展、打包、CI、文档与网站。

**Architecture:** 先在源码树内完成标识重命名（目录、`.pro`、可执行名、运行期路径、UI 文案、系统集成），再替换视觉资产与主题强调色，新增独立的 `Migration` 模块在启动早期复制并改写旧版数据，随后更新 Chrome 扩展、打包脚本/NSIS/CI、E2E 测试与文档，最后合并并发布 `v2.0.0`、重命名 GitHub 仓库。协议层（端口 10007、`neatextension.v1`、`__0NeatPostData9__:`、字段顺序）保持不变。

**Tech Stack:** Qt5 Widgets/Core/Network/Concurrent/Svg（Linux 另加 DBus）、C++17、Python 3（图标/打包/E2E 测试）、Node（扩展协议测试）、Chrome MV3 扩展、NSIS、GitHub Actions、`rsvg-convert`。

**Spec:** `docs/superpowers/specs/2026-12-24-loofah-rename-design.md`

## Global Constraints

- 显示名 `Loofah`，技术标识 `loofah`，版本 `2.0.0`；可执行文件 Linux/macOS `loofah`、Windows `loofah.exe`；macOS Bundle `Loofah.app`，Bundle ID `com.loofah.loofah`。
- 品牌色：墨绿 `#10231C`、米白 `#F6F1E3`、嫩绿 `#7BC47F`、错误红 `#C0564A`、暂停灰 `#6B7177`、完成闪现绿 `#2E7D4F`。
- 协议硬约束：端口 `10007`、路径 `/download`、子协议 `neatextension.v1`、消息字段顺序、`__0NeatPostData9__:` 标记、`protocol.js` 逻辑、扩展权限均不改动。
- 迁移硬约束：按文件独立判断（不按目录存在判断），已有新文件不覆盖；`tempPath` 改写与临时文件复制成对；旧数据保留不删；旧配置不存在按默认临时目录处理；自定义 `TempDirectory` 保留原样。
- 注释与文档使用中文（`README.md` 按既有约定保持英文）；面向 GitHub 的推送/Release 说明不得署名 Claude。
- 不改历史 `docs/superpowers/` 与 `src/loofah/docs/superpowers/` 旧文档内容；不改 `v1.0.0` tag/Release。
- 测试前停止生产进程（原 `~/.local/bin/neatdm-linux --minimized`，改名后 `~/.local/bin/loofah --minimized`），测试完成后重启；测试服务器 `python3 tests/testserver.py --port 18080`；完成后清理临时文件。
- 不扫描 Chrome 扩展数据库/偏好；Chrome E2E 只通过测试专用临时用户目录运行。

## Review Focus

1. 旧用户从未打开设置、没有 `config.ini`，只有 `tasks.json` 与 `.part`/`.parts`：迁移必须把 `tempPath` 改写到新默认临时目录并复制对应文件，续传不丢进度。
2. 旧用户使用自定义 `TempDirectory`，但个别任务 `tempPath` 仍在旧默认临时目录：该任务要改写并复制对应文件，其余任务与配置中的自定义目录保持原样。
3. 第二次启动或部分迁移失败后新目录已存在：已有新 `config.ini`/`tasks.json` 不被覆盖，缺失产物能补迁移，自启不重复写入。
4. Windows/macOS 标识一致性：`%APPDATA%\Loofah\loofah`、`%LOCALAPPDATA%\Loofah\loofah\cache\temp`、Run 值 `Loofah`、`com.loofah.loofah.plist`、`Loofah.app`、`loofah.exe` 在源码、NSIS、CI 中完全一致。
5. 协议兼容：官方扩展与自研扩展仍以 `neatextension.v1` 连接 `127.0.0.1:10007/download`，`__0NeatPostData9__:` 标记与 `ws_client_test.py` 全绿。

---

### Task 1: 源码树、构建与运行期标识改名

**Files:**
- Move: `src/neatdm-linux/` → `src/loofah/`；`src/loofah/neatdm-linux.pro` → `src/loofah/loofah.pro`
- Move: `src/loofah/resources/neatdm-linux.svg` → `loofah.svg`；`neatdm.ico` → `loofah.ico`；`neatdm.icns` → `loofah.icns`
- Modify: `.gitignore`, `src/loofah/loofah.pro`, `src/loofah/resources/Info.plist`, `src/loofah/resources/make_icons.py`
- Modify: `src/loofah/src/main.cpp`, `src/loofah/src/core/networker.cpp`, `src/loofah/src/core/notifier.cpp`, `src/loofah/src/core/autostart.cpp`
- Modify: `src/loofah/src/ui/mainwindow.cpp`, `src/loofah/src/ui/settingsdialog.cpp`
- Test: `tests/autostart_test.cpp`, `tests/notify_test.cpp`, `tests/hls_pause_test.cpp`, `tests/pause_resume_test.cpp`, `tests/hash_verify_test.cpp`, `tests/hash_utils_test.cpp`, `tests/aes128_test.cpp`, `tests/task_json_test.cpp`, `tests/theme_test.cpp`, `tests/tray_icon_test.cpp`

**Interfaces:**
- Produces: 构建目录 `src/loofah/build/loofah`；资源路径 `resources/loofah.{svg,ico,icns}`；`autostartFilePath()` 返回新平台路径/键名；后续任务都基于 `src/loofah/` 路径与 Loofah 标识。

- [ ] **Step 1: 移动目录与文件**

```bash
git mv src/neatdm-linux src/loofah
git mv src/loofah/neatdm-linux.pro src/loofah/loofah.pro
git mv src/loofah/resources/neatdm-linux.svg src/loofah/resources/loofah.svg
git mv src/loofah/resources/neatdm.ico src/loofah/resources/loofah.ico
git mv src/loofah/resources/neatdm.icns src/loofah/resources/loofah.icns
```
（`src/loofah/build/` 为被忽略的旧构建产物，若随目录移动则删除后重新构建。）

- [ ] **Step 2: 更新构建与元数据**

- `.gitignore`：`src/neatdm-linux/build/` → `src/loofah/build/`。
- `src/loofah/loofah.pro`：`TARGET = loofah`；`win32: RC_ICONS = resources/loofah.ico`；`ICON = resources/loofah.icns`；其余不变。
- `src/loofah/resources/Info.plist`：`CFBundleExecutable=loofah`、`CFBundleIdentifier=com.loofah.loofah`、`CFBundleName=Loofah`、`CFBundleDisplayName=Loofah`、`CFBundleIconFile=loofah.icns`、`CFBundleShortVersionString=2.0.0`、`CFBundleVersion=2.0.0`。
- `src/loofah/resources/make_icons.py`：`SVG_PATH` 指向 `loofah.svg`、`ICO_PATH` 指向 `loofah.ico`、`ICNS_PATH` 指向 `loofah.icns`；临时目录前缀改 `loofah-icons-`；文件头注释改为 Loofah。

- [ ] **Step 3: 更新运行期标识与 UI 文案**

- `main.cpp`：`setOrganizationName(QStringLiteral("Loofah"))`；`setApplicationName(QStringLiteral("loofah"))`；`setApplicationVersion(QStringLiteral("2.0.0"))`；`setDesktopFileName(QStringLiteral("loofah"))`；描述改为 `Loofah —— 兼容 NDM 浏览器扩展的跨平台下载器`；单实例名 `loofah-%1`（Unix uid / Windows USERNAME）；stderr 前缀 `[loofah]`；单实例注释与警告中的 NeatDM 改 Loofah。
- `networker.cpp`：`User-Agent` 头改为 `Loofah/2.0`。
- `notifier.cpp`：`desktop-entry`=`loofah`、应用名 `Loofah`、图标 `loofah`。
- `autostart.cpp`：Windows Run 值 `Loofah`（`isAutostartEnabled` 检查 `Loofah`，`setAutostartEnabled` 写入/删除 `Loofah`）；macOS 路径 `~/Library/LaunchAgents/com.loofah.loofah.plist`、plist `Label` `com.loofah.loofah`；Linux 路径 `.../autostart/loofah.desktop`、desktop `Name=Loofah`。
- `mainwindow.cpp`：窗口标题 `Loofah`；标题栏标签 `Loofah`；关于文本 `<b>Loofah</b><br>兼容 NDM 浏览器扩展（neatextension.v1 协议）的跨平台下载器<br><br>监听：127.0.0.1:10007/download<br>在 Chrome / Firefox 中安装官方 NeatDownloadManager 扩展或随附的 Loofah 扩展即可接管下载。`；头部标题 `Loofah`。
- `settingsdialog.cpp:157`：提示改为 `在浏览器中安装官方 NeatDownloadManager 扩展或 Loofah 扩展后，下载会自动交给 Loofah。`

- [ ] **Step 4: 更新现有 C++ 测试到新标识**

- 所有 `tests/*.cpp` 编译注释中的 `src/neatdm-linux/src` → `src/loofah/src`。
- `autostart_test.cpp`：org/app 改 `Loofah`/`loofah`；`exe = "/opt/test/loofah"`；Exec 断言 `Exec="/opt/test/loofah" --minimized`。
- `notify_test.cpp`、`hls_pause_test.cpp`、`pause_resume_test.cpp`、`hash_verify_test.cpp`：`setOrganizationName("Loofah")`、`setApplicationName("loofah")`；`neatdm-hash-test-*` 改 `loofah-hash-test-*`。
- `theme_test.cpp` / `tray_icon_test.cpp`：本任务只改路径注释与标识，颜色/文案断言在 Task 2 更新（Task 1 期间这两个测试会暂时失败，属预期；其他 C++ 测试必须通过）。

- [ ] **Step 5: 构建并运行非视觉测试**

```bash
cd src/loofah && mkdir -p build && cd build && qmake ../loofah.pro && make -j"$(nproc)"
cd /home/Computer/ndm-re && mkdir -p tests/tmp
moc-qt5 src/loofah/src/core/settings.h -o tests/tmp/moc_settings.cpp
g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src -I tests/tmp \
  $(pkg-config --cflags Qt5Core Qt5Widgets) tests/autostart_test.cpp tests/tmp/moc_settings.cpp \
  src/loofah/src/core/settings.cpp src/loofah/src/core/autostart.cpp \
  $(pkg-config --libs Qt5Core Qt5Widgets) -o tests/tmp/autostart_test
XDG_CONFIG_HOME=$(mktemp -d) tests/tmp/autostart_test
g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src $(pkg-config --cflags Qt5Core) \
  tests/aes128_test.cpp src/loofah/src/core/aes128.cpp $(pkg-config --libs Qt5Core) -o tests/tmp/aes128_test
tests/tmp/aes128_test
```
期望：`src/loofah/build/loofah` 生成；`autostart_test`、`aes128_test` 输出 ALL PASS/PASS。其余 C++ 测试（hash_utils/task_json 等）用注释中更新后的命令编译运行通过。
再检查残留：
```bash
grep -rn "neatdm-linux\|NeatDM" src/loofah/src src/loofah/resources/Info.plist src/loofah/loofah.pro || true
```
期望：仅剩兼容性说明中的 `NeatDownloadManager` 或协议相关字样（如 `neatextension.v1`），不再有作为自身名称的 `NeatDM`/`neatdm-linux`。

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "refactor: rename project to Loofah and update runtime identity"
```

---

### Task 2: 丝瓜络网纹球图标、托盘图标与主题配色

**Files:**
- Modify: `src/loofah/resources/loofah.svg`（替换内容）、`docs/assets/icon.svg`（与 `loofah.svg` 相同内容）
- Modify: `src/loofah/resources/loofah.ico`、`loofah.icns`（由脚本重新生成）
- Modify: `extension/chrome/icons/icon16.png`、`icon48.png`、`icon128.png`（由 `loofah.svg` 渲染）
- Modify: `src/loofah/src/ui/trayicon.cpp`、`src/loofah/src/ui/theme.cpp`
- Test: `tests/tray_icon_test.cpp`、`tests/theme_test.cpp`

**Interfaces:**
- Consumes: Task 1 的资源路径 `src/loofah/resources/loofah.{svg,ico,icns}`。
- Produces: 64×64 主 SVG 丝瓜络网纹球；`makeTrayIcon(phase, state)` 新绘制；`trayTooltip` 新文案；`Theme::Accent/AccentHover/AccentPressed/AccentDisabled/SelectedRow` 新值。

- [ ] **Step 1: 绘制主 SVG 图标**

按设计文档“图标规范”编写 `src/loofah/resources/loofah.svg`：
- `viewBox="0 0 64 64"`；圆角底 `<rect x="4" y="4" width="56" height="56" rx="14" fill="#10231C"/>`。
- 中央纤维球中心 `(32,32)`，外接半径约 18–19，线宽 4.5–5，`stroke-linecap="round"`、`fill="none"`；至少 2 条纵向经线弧 + 2 条横向纬线弧交织成网孔；1 条弧用 `#7BC47F`，其余用 `#F6F1E3`。不含任何字母、箭头、下载符号。
- 用 `rsvg-convert -w 16 -h 16 src/loofah/resources/loofah.svg -o /tmp/loofah16.png` 等渲染 16/32/48/128/256 检查：16px 仍能看出网纹球且不糊成实心圆。若 16px 糊，减少弧线数量/加粗线条，必要时在 SVG 中用简单 4 条粗弧（仍保持 64×64 主图完整网纹）。
- 复制同一内容到 `docs/assets/icon.svg`。

- [ ] **Step 2: 生成 ICO/ICNS 与扩展图标**

```bash
cd src/loofah/resources && python3 make_icons.py
cd /home/Computer/ndm-re
for s in 16 48 128; do
  rsvg-convert -w $s -h $s src/loofah/resources/loofah.svg -o extension/chrome/icons/icon$s.png
done
python3 - <<'PY'
import struct
for p in ["src/loofah/resources/loofah.ico"]:
    d=open(p,"rb").read(); assert d[:4]==b"\x00\x00\x01\x00"; print(p, struct.unpack_from("<H", d, 4)[0], "sizes")
d=open("src/loofah/resources/loofah.icns","rb").read(); assert d[:4]==b"icns"; print("icns", len(d))
PY
```
期望：ICO 含 7 个尺寸，ICNS 有效，三张 PNG 生成。

- [ ] **Step 3: 重绘托盘图标并更新 tooltip**

`src/loofah/src/ui/trayicon.cpp`：
- 颜色常量：`kInkGreen(0x10,0x23,0x1C)`、`kCream(0xF6,0xF1,0xE3)`、`kFreshGreen(0x7B,0xC4,0x7F)`、`kSuccessGreen(0x2E,0x7D,0x4F)`、`kErrorRed(0xC0,0x56,0x4A)`、`kPausedGray(0x6B,0x71,0x77)`。
- `stateColor`：Active/Idle → `kInkGreen`；CompletedFlash → `kSuccessGreen`；Error → `kErrorRed`；Paused → `kPausedGray`。
- `makeTrayIcon`：圆角方块底 `QRectF(4,4,56,56)` rx 14 用状态底色；用 `QPainterPath` 画与主 SVG 同构的网纹球（中心 32,32，半径约 18，线宽约 4.5，圆头），主色 `kCream`，点缀弧线 `kFreshGreen`（完成/错误/暂停状态仍保留点缀色或按状态可读性用 `kCream`，但 Active 必须随 phase 变化）。Active 动画：用现有 `phase`（0..7）让点缀弧线沿球面旋转/相位移动或整体脉动 0..2px，保证 `phase 0` 与 `phase 4` 渲染图像不同。不得再出现字母 N 或向下箭头。
- `trayTooltip`：`active` → `Loofah · 正在下载 %1 项`；否则 `Loofah · 开源跨平台下载器`。

- [ ] **Step 4: 更新主题强调色**

`src/loofah/src/ui/theme.cpp`：
- `lightTokens()`：`accent=#10231C`、`accentHover=#1B3A2E`、`accentPressed=#0A1712`、`accentDisabled=#A7B8AF`、`selectedRow=#E2E9E3`。
- `darkTokens()`：`accent=#7BC47F`、`accentHover=#93D096`、`accentPressed=#A8DDA9`、`accentDisabled=#3E5A46`、`selectedRow=#2A3A31`。
- 其余 token 不变；注释如“Surface 叠 12% 强调色”保持一致。

- [ ] **Step 5: 更新视觉测试**

- `tests/tray_icon_test.cpp`：底色断言改为 Idle `QColor(0x10,0x23,0x1C)`、CompletedFlash `QColor(0x2E,0x7D,0x4F)`、Error `QColor(0xC0,0x56,0x4A)`、Paused `QColor(0x6B,0x71,0x77)`；tooltip 断言改 `Loofah · 正在下载 2 项` 与 `Loofah · 开源跨平台下载器`；保留帧差异与状态差异断言。
- `tests/theme_test.cpp`：Light Accent/Hover/Pressed/Disabled 改为新值（`#10231C`/`#1B3A2E`/`#0A1712`/`#A7B8AF`），Dark Accent/Hover/Pressed/Disabled 改为新值（`#7BC47F`/`#93D096`/`#A8DDA9`/`#3E5A46`），SelectedRow 断言同步更新；如测试断言 accent hex 出现在 QSS 中则同步更新。

- [ ] **Step 6: 编译并运行视觉测试**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp
g++ -std=c++17 -fPIC -I src/loofah/src $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core) \
  tests/tray_icon_test.cpp src/loofah/src/ui/trayicon.cpp \
  $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core) -o tests/tmp/tray_icon_test
QT_QPA_PLATFORM=offscreen tests/tmp/tray_icon_test
moc src/loofah/src/ui/theme.cpp -o tests/tmp/theme.moc
g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src -I tests/tmp \
  $(pkg-config --cflags Qt5Widgets Qt5Gui Qt5Core Qt5DBus) \
  tests/theme_test.cpp src/loofah/src/ui/theme.cpp \
  $(pkg-config --libs Qt5Widgets Qt5Gui Qt5Core Qt5DBus) -o tests/tmp/theme_test
tests/tmp/theme_test
```
期望：两个测试 ALL PASS / PASS。

- [ ] **Step 7: Commit**

```bash
git add -A
git commit -m "feat: replace icon with loofah mesh ball and green brand palette"
```

---

### Task 3: 旧版数据与自启迁移

**Files:**
- Create: `src/loofah/src/core/migration.h`、`src/loofah/src/core/migration.cpp`
- Modify: `src/loofah/loofah.pro`（`SOURCES`/`HEADERS` 加入 migration）
- Modify: `src/loofah/src/main.cpp`（单实例锁之后、`Settings::instance().load()` 之前调用 `Migration::migrateIfNeeded()` 并输出 warnings）
- Create: `tests/migration_test.cpp`

**Interfaces:**
- Consumes: `setAutostartEnabled(bool, const QString&)`、`autostartFilePath()`（Task 1 新名称）；`Settings` 的 `config.ini` 键 `TempDirectory`、`AppAutoStart`；`tasks.json` 数组对象的 `tempPath` 字段。
- Produces:
```cpp
// src/loofah/src/core/migration.h
namespace Migration {
struct Paths {
    QString configFile;      // 旧/新 config.ini 完整路径
    QString tasksFile;       // 旧/新 tasks.json 完整路径
    QString tempDir;         // 旧/新默认临时目录
    QString autostartEntry;  // 旧入口路径（Windows 为 Run 值名）
};
struct Result {
    bool configMigrated = false;
    bool tasksMigrated = false;
    bool tempCopied = false;
    bool autostartMigrated = false;
    QStringList warnings;
};
Result migrateLegacyData(const Paths& oldPaths, const Paths& newPaths, const QString& exePath);
Result migrateIfNeeded();
}
```

- [ ] **Step 1: 写迁移测试（先失败）**

创建 `tests/migration_test.cpp`，使用 `QTemporaryDir` 构造旧/新路径（不依赖真实用户目录；Linux 自启用 `XDG_CONFIG_HOME` 指向临时目录），覆盖：
1. 旧 `config.ini`（`TempDirectory=<old>/temp`）+ 旧 `tasks.json`（任务 A `tempPath=<old>/temp/a.part`、任务 B 已完成 `tempPath=<old>/temp/b.part`）+ 旧临时文件 `a.part`、`a.parts/seg0`、`b.part` → 迁移后新配置 `TempDirectory=<new>/temp`，任务 `tempPath` 前缀改为新目录，`a.part`/`a.parts/seg0`/`b.part` 均复制到新目录，`configMigrated/tasksMigrated/tempCopied` 为真，旧文件仍存在。
2. 旧配置不存在、仅有 `tasks.json` 与临时文件 → 按默认临时目录改写 `tempPath` 并复制文件。
3. 旧配置 `TempDirectory=<custom>`，任务 C `tempPath=<custom>/c.part`、任务 D `tempPath=<old>/temp/d.part` → 配置 `TempDirectory` 保持 `<custom>`，任务 C 不变且 `<custom>` 不复制，任务 D 改写为新默认并复制 `d.part`。
4. 新 `config.ini` 已存在、旧 `config.ini` 不同 → 不覆盖、`configMigrated=false`；新 `tasks.json` 不存在时仍迁移任务。
5. 新 `tasks.json` 已存在 → 不覆盖；目标临时文件已存在且内容不同 → 不覆盖。
6. 旧自启文件存在（或旧配置 `AppAutoStart=true`）→ 新自启文件生成（含当前 exe 路径与 `--minimized`），旧自启文件被删除；旧入口不存在且旧配置未开启 → 不创建新自启。
7. 连续调用 `migrateLegacyData` 两次结果稳定（第二次不覆盖/不重复标记）。

- [ ] **Step 2: 运行测试确认失败**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp
g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src $(pkg-config --cflags Qt5Core) \
  tests/migration_test.cpp src/loofah/src/core/migration.cpp src/loofah/src/core/autostart.cpp \
  $(pkg-config --libs Qt5Core) -o tests/tmp/migration_test
```
期望：因 `migration.cpp` 尚未实现而编译失败。

- [ ] **Step 3: 实现 `migration.h/.cpp`**

实现要点（严格按设计文档“旧数据迁移设计”）：
- 按文件独立判断：旧配置存在且新配置不存在才迁移配置；旧任务存在且新任务不存在才迁移任务；自启独立判断。不检查目录存在。
- 旧配置不存在视为默认临时目录；旧配置 `TempDirectory` 等于旧默认临时目录（路径归一化比较）时改写为新默认临时目录，否则保留。
- 解析 `tasks.json`（`QJsonDocument::fromJson`），逐任务检查 `tempPath` 字符串是否位于旧默认临时目录下（`== oldTemp` 或以 `oldTemp + "/"` 开头），改写为新默认临时目录前缀；`QSaveFile` 原子写回新任务文件，保留其他字段与格式合法性（`QJsonDocument::Indented`）。
- 临时文件复制：只要发生至少一次任务 `tempPath` 改写或配置 `TempDirectory` 从旧默认改写到新默认，就递归复制旧默认临时目录到新默认临时目录（含 `.parts` 目录）；目标已存在则跳过；失败记入 `warnings` 不中断。
- 自启：旧自启入口存在（`QFile::exists(oldPaths.autostartEntry)`，Windows 查 `Run\NeatDM`）或旧配置 `AppAutoStart=true` 时调用 `setAutostartEnabled(true, exePath)`，随后删除旧入口（Linux/macOS 删除文件，Windows `QSettings` 删除 `Run\NeatDM`）；旧入口不存在且未开启时不创建新自启。
- `migrateIfNeeded()`：临时切换 `QCoreApplication` org/app 为旧值 `NeatDM`/`neatdm-linux` 计算旧 `AppConfigLocation`、`AppDataLocation`、`CacheLocation`、`ConfigLocation`，再恢复 `Loofah`/`loofah` 计算新路径；旧自启按平台：Linux `ConfigLocation + "/autostart/neatdm-linux.desktop"`、macOS `home + "/Library/LaunchAgents/com.neatdm.neatdm-linux.plist"`、Windows `"NeatDM"`；调用 `migrateLegacyData`，返回结果。
- `main.cpp`：在 `instanceLock.tryLock(0)` 成功、单实例服务创建之后、`Settings::instance().load()` 之前调用 `Migration::migrateIfNeeded()`；对每个 warning 输出 `[loofah] 警告：旧版数据迁移失败：...`，继续启动。
- `loofah.pro` 加入 `src/core/migration.cpp` 与 `src/core/migration.h`。

- [ ] **Step 4: 运行迁移测试与构建**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp
g++ -std=c++17 -fPIC -Wall -Wextra -I src/loofah/src $(pkg-config --cflags Qt5Core) \
  tests/migration_test.cpp src/loofah/src/core/migration.cpp src/loofah/src/core/autostart.cpp \
  $(pkg-config --libs Qt5Core) -o tests/tmp/migration_test
XDG_CONFIG_HOME=$(mktemp -d) tests/tmp/migration_test
cd src/loofah/build && qmake ../loofah.pro && make -j"$(nproc)"
```
期望：`migration_test` ALL PASS/PASS，应用构建成功。

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "feat: migrate legacy NeatDM config, tasks, temp files and autostart"
```

---

### Task 4: Chrome 扩展改名与打包脚本

**Files:**
- Modify: `extension/chrome/manifest.json`（version `2.0.0`）
- Modify: `extension/chrome/_locales/en/messages.json`、`_locales/zh_CN/messages.json`
- Modify: `extension/chrome/popup.html`、`extension/chrome/popup.css`
- Modify: `extension/chrome/content.js`、`extension/chrome/bg.js`、`extension/chrome/protocol.js`（仅注释）
- Modify: `extension/package_extension.sh`

**Interfaces:**
- Consumes: Task 2 生成的 `extension/chrome/icons/icon{16,48,128}.png`。
- Produces: 扩展 zip `dist/loofah-chrome-extension-2.0.0.zip`；面板宿主 id `loofah-panel-host`；所有用户可见文案 `Loofah`。

- [ ] **Step 1: 更新扩展文案与版本**

- `manifest.json`：`version` 改 `"2.0.0"`；其余权限、`__MSG_*__`、内容脚本配置不变。
- `_locales/en/messages.json`：11 处 NeatDM 改 Loofah（`NeatDM`→`Loofah`、`Sends downloads to NeatDM`→`Sends downloads to Loofah`、`Download with NeatDM`→`Download with Loofah`、`Download media with NeatDM`→`Download media with Loofah`、`Connected to NeatDM`→`Connected to Loofah`、`NeatDM not running`→`Loofah not running`、`NeatDM is waiting for downloads`→`Loofah is waiting for downloads`、`Start NeatDM to take over downloads.`→`Start Loofah to take over downloads.`、`NeatDM Media`→`Loofah Media`、`Sent to NeatDM`→`Sent to Loofah`、`NeatDM not connected`→`Loofah not connected`）。
- `_locales/zh_CN/messages.json`：对应 11 处改 `Loofah`（`将浏览器下载交给 Loofah`、`使用 Loofah 下载`、`使用 Loofah 下载媒体`、`已连接 Loofah`、`未连接 Loofah 桌面程序`、`Loofah 正在等待下载`、`启动 Loofah 桌面程序后可接管下载。`、`Loofah 媒体`、`已发送到 Loofah`、`Loofah 未连接`）。
- `popup.html`：`<title>Loofah</title>`、`#ext-name` 文本 `Loofah`。
- `popup.css`：`color: #1d5fa8` → `#10231C`；`accent-color: #1d5fa8` → `#2E7D4F`。
- `content.js`：注释改 Loofah；`getElementById("neatdm-panel-host")` 与 `host.id = "neatdm-panel-host"` 改 `loofah-panel-host`；fallback `t("panelTitle", "NeatDM")` → `"Loofah"`；`t("panelSent", "Sent to NeatDM")` → `"Sent to Loofah"`；`t("panelFailed", "NeatDM not connected")` → `"Loofah not connected"`。
- `bg.js`：注释改 Loofah；context menu fallback `"Download with NeatDM"` → `"Download with Loofah"`、`"Download media with NeatDM"` → `"Download media with Loofah"`。
- `protocol.js`：仅首行注释改 Loofah，逻辑与常量（含 `neatextension.v1` 相关构造）不变。

- [ ] **Step 2: 更新扩展打包脚本**

`extension/package_extension.sh`：注释与 `NAME="loofah-chrome-extension-2.0.0.zip"`；输出 `dist/loofah-chrome-extension-2.0.0.zip` 与 `.sha256`；`required` 列表保持必要文件校验（含 `popup.css`、`popup.js`、三张图标、locales）。

- [ ] **Step 3: 验证**

```bash
cd /home/Computer/ndm-re
node tests/extension_protocol_test.mjs
bash extension/package_extension.sh
unzip -l dist/loofah-chrome-extension-2.0.0.zip
```
期望：协议测试通过；生成 `dist/loofah-chrome-extension-2.0.0.zip` 与 `.sha256`；zip 内文件完整。

- [ ] **Step 4: Commit**

```bash
git add -A
git commit -m "feat: rebrand Chrome extension and package as loofah 2.0.0"
```

---

### Task 5: 安装/打包脚本、NSIS 与 CI workflow

**Files:**
- Modify: `src/loofah/package.sh`、`src/loofah/package_deb.sh`、`src/loofah/install.sh`、`src/loofah/uninstall.sh`
- Move+Modify: `packaging/windows/neatdm.nsi` → `packaging/windows/loofah.nsi`
- Modify: `.github/workflows/release.yml`

**Interfaces:**
- Consumes: 构建产物 `src/loofah/build/loofah`（Windows `loofah.exe`、macOS `loofah.app`）、资源 `loofah.svg/ico/icns`、扩展 zip `loofah-chrome-extension-2.0.0.zip`。
- Produces: 发布产物名 `loofah-2.0.0-linux-x86_64.tar.gz`、`loofah_2.0.0_amd64.deb`、`loofah-2.0.0-windows-x64.zip`、`loofah-2.0.0-windows-x64-setup.exe`、`loofah-2.0.0-macos-x86_64.dmg`、`loofah-chrome-extension-2.0.0.zip` 及各自 `.sha256`。

- [ ] **Step 1: 更新 Linux 脚本**

- `package.sh`：`VERSION="${VERSION:-2.0.0}"`；`PKG_NAME="loofah-$VERSION-linux-x86_64"`；安装二进制 `loofah`、图标 `loofah.svg`；README.txt 中品牌/路径/命令改 Loofah；产物 `dist/$PKG_NAME.tar.gz` + `.sha256`。
- `package_deb.sh`：`VERSION="${VERSION:-2.0.0}"`；`DEB_NAME="loofah_${VERSION}_${ARCH}.deb"`；control `Package: loofah`、`Homepage: https://github.com/RabbitAn/loofah`、Description 改 Loofah；安装 `/usr/bin/loofah`、`/usr/share/icons/hicolor/scalable/apps/loofah.svg`、`/usr/share/applications/loofah.desktop`；desktop 文件 `Name=Loofah`、`Comment=兼容 NDM 浏览器扩展的下载器`、`Exec=loofah`、`Icon=loofah`、`StartupWMClass=loofah`；postinst/postrm 等逻辑适配新包名与文件名。
- `install.sh`：安装 `$PREFIX/bin/loofah`、`loofah.svg`、`loofah.desktop`；自启 `loofah.desktop`（`Name=Loofah`、`Exec="$EXE_PATH" --minimized`）；自动构建路径 `src/loofah`（脚本内相对定位）与 `qmake loofah.pro`；输出提示改 Loofah。
- `uninstall.sh`：删除 `loofah` 二进制、`loofah.svg`、`loofah.desktop`、自启 `loofah.desktop`；提示“已卸载 loofah”。

- [ ] **Step 2: 更新 NSIS 脚本**

`git mv packaging/windows/neatdm.nsi packaging/windows/loofah.nsi` 后修改：
- `APP_NAME "Loofah"`；`InstallDir "$LOCALAPPDATA\Programs\Loofah"`；`InstallDirRegKey ... "Uninstall\Loofah"`。
- 安装 `loofah.exe`（`File` 源路径保持 `STAGE_DIR` 内文件名 `loofah.exe`）。
- 快捷方式 `$SMPROGRAMS\Loofah\Loofah.lnk`、`$DESKTOP\Loofah.lnk`。
- 卸载注册表键 `Uninstall\Loofah`，`DisplayName`/`DisplayVersion`/`Publisher`/`InstallLocation`/`UninstallString`/`DisplayIcon` 指向 Loofah/`loofah.exe`。
- 删除 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\Loofah`；卸载保留 `%APPDATA%\Loofah`（并保持 `SetOutPath "$TEMP"` 在 Uninstall 段开头）。
- `OUTFILE "loofah-${VERSION}-windows-x64-setup.exe"`；`!ifndef VERSION/STAGE_DIR/OUTFILE` 默认值同步。

- [ ] **Step 3: 更新 GitHub Actions workflow**

`.github/workflows/release.yml`：
- `workflow_dispatch` 输入默认 `v2.0.0`，描述示例改 `v2.0.0`。
- 所有 `cd src/neatdm-linux` / `src\neatdm-linux` 改 `src/loofah` / `src\loofah`。
- Windows：查找/复制 `loofah.exe`；stage README.txt 改 `Loofah for Windows（loofah）`、运行 `loofah.exe`、安装 `loofah-2.0.0-windows-x64-setup.exe`、默认安装到 `%LOCALAPPDATA%\Programs\Loofah`、卸载说明 `Loofah`、数据保留 `%APPDATA%\Loofah`；zip 名 `loofah-2.0.0-windows-x64`；NSIS 调用 `packaging\windows\loofah.nsi` 与 `-DVERSION=2.0.0`；产物路径与上传名改 `loofah-2.0.0-windows-x64.zip(.sha256)`、`loofah-2.0.0-windows-x64-setup.exe(.sha256)`。
- macOS：`macdeployqt build/loofah.app`、`test -f build/loofah.app/.../libqsvg.dylib`、`test -d build/loofah.app/Contents/Frameworks/QtSvg.framework`、`codesign`/`codesign --verify` `build/loofah.app`、stage 复制 `build/loofah.app`、`hdiutil create -volname Loofah ... build/loofah.dmg`、产物 `dist/loofah-2.0.0-macos-x86_64.dmg` + `.sha256`。
- Linux：产物名改 `loofah-2.0.0-linux-x86_64.tar.gz`、`loofah_2.0.0_amd64.deb` 及 `.sha256`（脚本已输出，上传路径同步）。
- 扩展：上传 `dist/loofah-chrome-extension-2.0.0.zip` + `.sha256`。
- publish job：`--title "Loofah $TAG" --notes "Loofah $TAG"`；保留 `TAG` 环境变量、tag==HEAD 校验与 `gh release view/create/upload --clobber` 逻辑。

- [ ] **Step 4: 本地验证脚本**

```bash
cd /home/Computer/ndm-re
bash src/loofah/package.sh
bash src/loofah/package_deb.sh
bash extension/package_extension.sh
ls -l dist/loofah-*
mkdir -p /tmp/loofah-deb-check && cd /tmp/loofah-deb-check
ar x /home/Computer/ndm-re/dist/loofah_2.0.0_amd64.deb
tar -xzf data.tar.gz && find . -maxdepth 4 -type f | sort
tar -xzf control.tar.gz && grep -E "^(Package|Version|Homepage|Description):" control
grep -E "^(Name|Exec|Icon|StartupWMClass)=" usr/share/applications/loofah.desktop
cd /home/Computer/ndm-re && rm -rf /tmp/loofah-deb-check
```
期望：tar.gz/deb 生成；deb 内含 `/usr/bin/loofah`、`loofah.svg`、`loofah.desktop`；control `Package: loofah`；desktop 字段正确。另检查 `release.yml` 与 `loofah.nsi` 中无残留 `neatdm`/`NeatDM`（除 `notes/`、历史文档外）。

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "build: update packaging, NSIS and release workflow for Loofah 2.0.0"
```

---

### Task 6: Python E2E 测试更新到新名称与路径

**Files:**
- Modify: `tests/ws_client_test.py`、`tests/hls_test.py`、`tests/chrome_e2e.py`、`tests/chrome_extension_e2e.py`

**Interfaces:**
- Consumes: Task 1 构建产物 `src/loofah/build/loofah`；Task 4 扩展文案/面板 id `loofah-panel-host` 与新 locale 文案；Task 1 新配置/数据路径 `config/Loofah/loofah`、`data/Loofah/loofah/tasks.json`。
- Produces: 全部 Python E2E 测试在 Loofah 名称下通过。

- [ ] **Step 1: 更新测试常量**

- 四个脚本中的 `APP` 路径改 `src/loofah/build/loofah`；配置/数据临时路径中的 `NeatDM/neatdm-linux` 改 `Loofah/loofah`；`tasks.json` 路径同步。
- `chrome_extension_e2e.py`：`DISCONNECTED_TEXTS` 改 `["Loofah not running", "未连接 Loofah 桌面程序"]`；`CONNECTED_TEXTS` 中 NeatDM 改 Loofah；面板宿主选择器 `neatdm-panel-host` → `loofah-panel-host`；错误提示文案中的 `NeatDM` 改 `Loofah`（与 `settingsdialog.cpp`/`main.cpp` 新文案一致）；扩展 locale 期望文案同步为 Loofah。
- `ws_client_test.py` / `hls_test.py` / `chrome_e2e.py`：所有 `NeatDM`/`neatdm` 进程/路径/文案引用改 `loofah`；协议常量（`neatextension.v1`、`__0NeatPostData9__:`、10007、字段顺序）不得改动。
- `tests/testserver.py` 若无需改动则保持原样。

- [ ] **Step 2: 停止生产进程并运行测试**

```bash
pkill -f "neatdm-linux --minimized" 2>/dev/null || true
pkill -f "loofah --minimized" 2>/dev/null || true
cd /home/Computer/ndm-re
python3 tests/testserver.py --port 18080 >/tmp/loofah-testserver.log 2>&1 &
sleep 1
python3 tests/ws_client_test.py
python3 tests/hls_test.py
python3 tests/chrome_e2e.py
python3 tests/chrome_extension_e2e.py
```
期望：四个测试脚本全部通过（`chrome_e2e.py` 若本地缺少官方扩展 artifacts 则按仓库说明跳过/记录，但不得因改名引入失败）。测试后结束 testserver 进程并清理 `/tmp/loofah-testserver.log` 及测试临时目录。

- [ ] **Step 3: Commit**

```bash
git add -A
git commit -m "test: update browser and protocol E2E tests for Loofah"
```

---

### Task 7: README 与落地页更新

**Files:**
- Modify: `README.md`、`README.zh-CN.md`、`docs/index.html`

**Interfaces:**
- Consumes: 新名称、路径、产物名、仓库地址 `https://github.com/RabbitAn/loofah`、Pages `https://rabbitan.github.io/loofah/`、新图标与配色。
- Produces: 品牌一致的英文/中文 README 与落地页，含旧版迁移说明。

- [ ] **Step 1: 更新中英文 README**

- 标题与简介：Loofah — 跨平台开源下载器（英文保持英文）；兼容性说明保留 “compatible with the official NeatDownloadManager browser extension / 兼容官方 NeatDownloadManager 浏览器扩展”，但自身名称不再用 NeatDM/neatdm-linux。
- 全文替换构建命令/路径（`src/loofah`、`qmake loofah.pro`、`build/loofah`、`build/loofah.app`、`loofah.exe`）、安装/卸载命令（`loofah`、`loofah_2.0.0_amd64.deb`、`loofah-2.0.0-*`、`sudo apt remove loofah`）、配置/数据/缓存/自启路径（`Loofah/loofah`、`loofah.desktop`、`com.loofah.loofah.plist`、Run 值 `Loofah`）、扩展名与 zip 名、脚本表格路径、链接与版本 `2.0.0`。
- 新增升级迁移章节（中英文各一段）：推荐顺序“先安装并首次启动 Loofah 完成自动迁移，再卸载旧版 neatdm-linux/NeatDM”；说明配置、任务、临时文件、自启自动迁移、旧数据保留可手动清理、Chrome 扩展需重新加载；若先卸载旧版且旧配置不存在，自启需在设置中手动重新开启。
- 保留历史/兼容说明中必要的 NeatDownloadManager 字样，不保留自身旧名。

- [ ] **Step 2: 更新落地页 `docs/index.html`**

- `<title>`、meta description、og:title、logo、hero、模拟界面、安装卡片（Linux/Windows/macOS/Chrome 扩展）、FAQ、页脚中的自身名称全部改 Loofah；链接改 `https://github.com/RabbitAn/loofah` 与 `/releases/latest`。
- 配色按设计文档：`--accent: #7bc47f`、`--accent-2: #4f9a63`、`--accent-soft: rgba(123, 196, 127, 0.14)`；模拟界面 `.tb-menu span.on` 等蓝色高亮改深绿/墨绿；其余布局不变。
- 图标引用 `assets/icon.svg`（Task 2 已替换内容）；产物 chips 改为 `loofah_2.0.0_amd64.deb`、`loofah-2.0.0-linux-x86_64.tar.gz`、`loofah-2.0.0-windows-x64.zip`、`loofah-2.0.0-windows-x64-setup.exe`、`loofah-2.0.0-macos-x86_64.dmg`、`loofah-chrome-extension-2.0.0.zip`；安装路径 `%LOCALAPPDATA%\Programs\Loofah`、`%APPDATA%\Loofah`、`com.loofah.loofah.plist`；补充升级迁移说明；保留“第三方兼容实现，与 Neat Download Manager 官方无关”和官方扩展兼容说明。

- [ ] **Step 3: 验证残留与链接**

```bash
cd /home/Computer/ndm-re
grep -n -i "neatdm" README.md README.zh-CN.md docs/index.html
grep -n "RabbitAn/neatdm-linux\|rabbitan.github.io/neatdm-linux" README.md README.zh-CN.md docs/index.html || true
grep -n "loofah" docs/index.html | head -20
```
期望：前两条仅剩兼容性说明（NeatDownloadManager 官方扩展）或升级迁移章节中的旧名；无旧仓库链接；页面正常引用新图标与产物名。

- [ ] **Step 4: Commit**

```bash
git add -A
git commit -m "docs: rebrand README and landing page to Loofah"
```

---

### Task 8: 合并、仓库改名、发布 v2.0.0 与线上验证

**Files:**
- Modify: GitHub 仓库设置、tag `v2.0.0`、Release、Pages（无本地源码改动）

**Interfaces:**
- Consumes: master 上全部前序任务；CI `.github/workflows/release.yml`；本地构建与测试结果。
- Produces: `https://github.com/RabbitAn/loofah`、`https://rabbitan.github.io/loofah/`、`v2.0.0` Release 及 12 个资产。

- [ ] **Step 1: 合并前完整回归**

在功能分支/worktree 完成全部任务并通过 Task 1–6 测试后，合并回 master；在 master 重新构建并运行全部 C++ 与 Python 测试（含 `migration_test`、`theme_test`、`tray_icon_test`、`autostart_test`、`ws_client_test.py`、`hls_test.py`、`chrome_e2e.py`、`chrome_extension_e2e.py`、`node tests/extension_protocol_test.mjs`），全部通过后再发布。

- [ ] **Step 2: 重命名 GitHub 仓库并更新本地 remote**

```bash
gh repo rename loofah --repo RabbitAn/neatdm-linux
git remote set-url origin https://github.com/RabbitAn/loofah.git
git remote -v
```
期望：仓库名为 `RabbitAn/loofah`；旧链接由 GitHub 重定向。

- [ ] **Step 3: 推送 master 与 tag `v2.0.0`**

```bash
git push origin master
git tag -a v2.0.0 -m "Loofah v2.0.0"
git push origin v2.0.0
```
期望：推送成功（GitHub 网络不稳定时重试，不使用 IP 固定等绕过方式）；Actions 触发 release workflow。

- [ ] **Step 4: 等待 CI 并验证 Release 资产**

```bash
gh run list --repo RabbitAn/loofah --limit 3
gh run watch <run-id> --repo RabbitAn/loofah --exit-status
gh release view v2.0.0 --repo RabbitAn/loofah --json name,assets,tagName
```
期望：5 个 job（linux/windows/macos/extension/publish）全部成功；`v2.0.0` Release 含 12 个资产：`loofah-2.0.0-linux-x86_64.tar.gz`、`loofah_2.0.0_amd64.deb`、`loofah-2.0.0-windows-x64.zip`、`loofah-2.0.0-windows-x64-setup.exe`、`loofah-2.0.0-macos-x86_64.dmg`、`loofah-chrome-extension-2.0.0.zip` 及各自 `.sha256`。将 Release 标题改为 `Loofah v2.0.0`，说明使用中文且不署名 Claude；下载校验 deb 与扩展 zip 的 sha256 与 `.sha256` 文件一致；确认旧 `v1.0.0` Release 未被改动。

- [ ] **Step 5: 验证 Pages 与本地生产程序**

- 访问 `https://rabbitan.github.io/loofah/`，确认页面标题、图标、绿色主题、产物名与新仓库链接生效。
- 在本地安装新版本（deb 或 `install.sh`），停止旧进程后启动 `~/.local/bin/loofah --minimized`，确认端口 10007 监听、托盘图标与窗口品牌为 Loofah、配置/数据写入 `~/.config/Loofah/loofah` 与 `~/.local/share/Loofah/loofah`；如有旧 `NeatDM/neatdm-linux` 数据，确认已自动迁移且任务列表/临时文件可用。
- 清理所有临时文件、测试目录与构建残留；确认生产进程运行正常。
