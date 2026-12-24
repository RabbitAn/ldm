# Loofah 项目改名与品牌重塑设计

日期：2026-12-24
状态：待用户批准

## 背景与意图

项目最初以 `neatdm-linux` 命名，图标沿用 Neat Download Manager（NDM）的蓝色 “N + 箭头” 视觉，定位是 Linux 上兼容 NDM 浏览器扩展的下载器。现在项目已经覆盖 Linux / Windows / macOS 三个平台，并自带 Chrome 扩展，继续沿用 NDM 的名字和图标会带来两个问题：

1. **身份混淆**：用户容易把它当成 NDM 的 Linux 移植版或官方产品，而它实际是独立实现；图标与 NDM 高度相似，也容易在桌面/托盘/商店场景中被误认。
2. **品牌限制**：名字里带 “Linux” 与 “NDM” 已经不能代表当前的三平台、自带扩展的产品形态。

因此要换一个独立的名字与图标，把产品、仓库、安装包、配置目录、扩展全部统一到新品牌 **Loofah**（丝瓜络）。同时，老用户已经在 `NeatDM` 名下积累了配置、下载任务列表、未完成的临时文件与开机自启设置，升级时不能丢。

### 为什么是 Loofah

- 含义贴合：丝瓜络是天然的多孔纤维网，用来“刷洗、清理”，和下载管理器清理浏览器下载的定位有轻松的联想；网纹球图形在 16px 下仍可辨认，且与 “N + 箭头” 完全不同。
- 读音简短，中文用户可用“丝瓜络 / Loofah”记忆。
- 已知同名项目（Ruby gem `loofah`、npm `loofah`、PyPI `loofah`）都不在桌面下载器领域，不构成实际冲突。

## 目标

- 应用显示名统一为 **Loofah**；技术标识统一为 **loofah**（全小写，用于可执行文件、目录、包名、desktop/registry/plist 标识）。
- 新图标：丝瓜络网纹球，彻底替换现有 NDM 风格的 “N + 箭头” 图标（应用图标、托盘图标、Windows ICO、macOS ICNS、Chrome 扩展图标、落地页图标）。
- 彻底改名范围（用户选 A）：
  - 源码目录、`.pro`、可执行文件名、资源文件名、安装/打包脚本、NSIS 脚本、CI workflow、发布产物名。
  - Qt 组织名/应用名、配置/数据/缓存目录、单实例名、自启入口、桌面入口、通知 D-Bus 名、User-Agent。
  - Chrome 扩展的显示名、文案、面板宿主 id、扩展 zip 名；协议层保持兼容。
  - README（英文 + 中文）、落地页 `docs/index.html`。
  - GitHub 仓库改名为 `RabbitAn/loofah`，Pages 地址变为 `https://rabbitan.github.io/loofah/`。
- 首次启动自动迁移老版本 `NeatDM/neatdm-linux` 的配置、任务列表、临时文件与开机自启设置；迁移幂等、失败不破坏旧数据。
- 版本号升级到 **2.0.0**，通过 CI 发布 `v2.0.0`，产物名统一为 `loofah-*`；保留旧 `v1.0.0` Release 不动。
- 协议兼容：端口 `10007`、路径 `/download`、子协议 `neatextension.v1`、消息字段顺序、`__0NeatPostData9__:` 标记全部不变，官方 NeatDownloadManager 浏览器扩展仍可接入。

## 非目标

- 不改变下载引擎、WebSocket 协议、HLS 逻辑、校验逻辑、界面布局与交互（除品牌文案和图标外）。
- 不做老版本安装文件（`~/.local/bin/neatdm-linux`、旧 `.deb`、旧 NSIS 程序）的自动卸载；README 说明升级前先卸载旧版。旧数据目录在迁移后保留（复制而非删除），旧自启入口会被移除。
- 不重命名历史设计/计划文档 `docs/superpowers/` 与 `src/neatdm-linux/docs/superpowers/` 中的旧名称（历史记录保持原样；目录本身随源码目录改名移动）。
- 不改 GitHub 上已有的 `v1.0.0` tag、Release 资产与历史提交信息。
- 不改扩展权限、WebSocket 协议、端口，不做商店上架/签名/公证。
- 不做自动更新、品牌动画宣传片等额外工作。

## 约束

- 全局约束：回复与文档/注释使用中文（英文 README 按既有约定保持英文）；提交与推送 GitHub 时不署名 Claude，只用 GitHub 账户名；清理临时文件；不扫描 Chrome 扩展数据库/偏好；测试/回归前停止生产进程 `~/.local/bin/neatdm-linux --minimized`，完成后重启（改名后对应 `loofah`）。
- 平台：Linux（Qt5 Widgets + D-Bus）、Windows（MSVC 2019 / Qt 5.15.2）、macOS（clang / Qt 5.15.2）；CI 由 GitHub Actions 构建三平台。
- 仅使用现有依赖；图标生成脚本 `resources/make_icons.py` 保持只用 Python 标准库 + 本机 `rsvg-convert` 渲染 PNG，生成物提交入库。
- 兼容性硬约束：`__0NeatPostData9__:` 标记、子协议 `neatextension.v1`、端口 `10007`、WebSocket 消息字段顺序、`notes/PROTOCOL.md` 2.3 描述的格式不得改动。
- 文档中可保留 “兼容 NDM / NeatDownloadManager 浏览器扩展” 这类兼容性说明，但产品自称、按钮、标题、提示不得再出现 `NeatDM` 作为自身名称。

## 方案比较（Approaches）

### A. 彻底改名 + 旧配置迁移 + 仓库改名 + v2.0.0（已选）

产品、包、目录、仓库、扩展、文档全部改为 Loofah；首次启动把旧 `NeatDM/neatdm-linux` 数据迁移到新目录；仓库改名为 `RabbitAn/loofah`，发布 `v2.0.0`。

- 优点：品牌彻底独立，用户不再看到 “neatdm-linux” 这种混杂名字；老用户升级无感保留任务与配置；旧链接由 GitHub 自动重定向。
- 代价：改动面大（源码目录、脚本、CI、测试、文档、扩展）；需要写迁移逻辑和迁移测试；用户需重新安装/更新桌面快捷方式与扩展；仓库 URL 变更。

### B. 只换品牌展示层（UI 名称、图标、扩展文案），内部标识保持 `neatdm-linux`

- 优点：改动小、风险低，配置目录、可执行文件名、CI 资产名都不变，无需迁移。
- 缺点：可执行文件、配置目录、包名、仓库名仍带 `neatdm`，与 “别用 ndm 了” 的意图相违背；新旧名字长期混杂，文档和安装说明难以统一。

### C. 彻底改名但不迁移旧数据，也不改仓库名

- 优点：省掉迁移代码和仓库改名，实现最快。
- 缺点：老用户升级后配置、任务列表、未完成临时文件全部丢失，属于不可接受的体验回退；仓库仍叫 `neatdm-linux`，与新产品名不一致。

**结论**：用户选择 A。A 能同时满足“彻底不用 NDM 名字”和“老用户升级不丢数据”，代价是工作量大，但项目已有完整测试与 CI 兜底，可控。

## 命名与视觉规范

### 名称

| 项 | 值 |
|---|---|
| 显示名 | `Loofah` |
| 技术标识 | `loofah` |
| Qt 组织名 | `Loofah` |
| Qt 应用名 | `loofah` |
| 版本号 | `2.0.0` |
| 可执行文件名 | Linux/macOS `loofah`，Windows `loofah.exe` |
| macOS Bundle | `Loofah.app`，Bundle ID `com.loofah.loofah` |
| User-Agent | `Loofah/2.0` |
| 单实例名 | Unix `loofah-<uid>`，Windows `loofah-<USERNAME>` |
| 仓库 | `https://github.com/RabbitAn/loofah` |
| Pages | `https://rabbitan.github.io/loofah/` |

### 配色

| 用途 | 颜色 |
|---|---|
| 品牌墨绿（图标底、标题强调） | `#10231C` |
| 米白（网纹主色） | `#F6F1E3` |
| 嫩绿（网纹点缀 / 下载中状态） | `#7BC47F` |
| 错误红 | `#C0564A` |
| 暂停灰 | `#6B7177` |
| 完成闪现绿 | `#2E7D4F` |

配色应用范围（设计者的取舍）：新绿色品牌色应用到所有品牌露出面，布局与交互不变。

- 应用界面强调色（`theme.cpp`）：浅色主题 `accent=#10231C`（hover `#1B3A2E`、pressed `#0A1712`、disabled `#A7B8AF`）；深色主题 `accent=#7BC47F`（hover `#93D096`、pressed `#A8DDA9`、disabled `#3E5A46`）。其余背景/文字/边框 token 不变。深色背景上不使用墨绿做强调色（对比度不足），改用嫩绿。
- 落地页 `docs/index.html`：`--accent` 改 `#7BC47F`、`--accent-2` 改 `#4F9A63`、`--accent-soft` 改 `rgba(123, 196, 127, 0.14)`，模拟界面中的蓝色高亮（如 `.tb-menu span.on`）改为墨绿/深绿系，其余样式与布局不变。
- Chrome 扩展 `popup.css`：文字强调色 `#1d5fa8` 改 `#10231C`，`accent-color` 改 `#2E7D4F`。
- 托盘与图标状态色使用上表；`标题强调` 在深色背景（落地页、深色主题）上使用嫩绿 `#7BC47F`，在浅色背景/图标底上使用墨绿 `#10231C`。

### 图标规范（丝瓜络网纹球）

- 造型：墨绿圆角方块底（SVG 64×64，`rect x=4 y=4 width=56 height=56 rx=14`，填充 `#10231C`），中央为米白与嫩绿粗弧线交织成的镂空纤维球（丝瓜络网纹球）。**不使用字母、箭头、下载符号**，也不沿用蓝色。
- 几何约束：
  - 纤维球大致位于中心，外接半径约 18–19（64 坐标系），线宽约 4.5–5，圆头圆角。
  - 用 4–6 条交织弧线形成“经纬网”感：至少 2 条纵向弧（经线）+ 2 条横向弧（纬线），彼此交叉处视觉上形成网孔；其中 1 条用嫩绿 `#7BC47F` 作点缀，其余米白 `#F6F1E3`。
  - 16px 下必须仍能看出“网纹球”而非实心圆：细线在 16px 会糊成一团，因此线条要粗、弧线数量要少；允许在 `make_icons.py` 或图标源中提供 16/24 的简化版（4 条粗弧），但 64×64 主 SVG 保持完整网纹。
  - 图标四周留出与现有图标相近的安全边距；圆角底在托盘/任务栏/桌面小尺寸下保持清晰。
- 交付文件：
  - `src/loofah/resources/loofah.svg`（主图标，同时作为 `docs/assets/icon.svg` 的内容）。
  - `src/loofah/resources/loofah.ico`（16/24/32/48/64/128/256 七档，由 `make_icons.py` 生成）。
  - `src/loofah/resources/loofah.icns`（icp4..ic10，由 `make_icons.py` 生成）。
  - `extension/chrome/icons/icon16.png`、`icon48.png`、`icon128.png`（由 `loofah.svg` 用 `rsvg-convert` 渲染）。
  - 托盘/窗口图标：`trayicon.cpp` 用 `QPainter` 程序化重绘同一网纹球（不再画 N/箭头）。
- 托盘图标状态：
  - Idle / Active：墨绿圆角底 + 米白网纹，Active 时嫩绿点缀弧线；下载动画沿用现有 phase 机制（0..7 帧），改为点缀弧线/整体轻微脉动（例如点缀弧线在球面上相位移动或球体缩放 0..2px），不引入新定时器架构。
  - CompletedFlash：完成闪现绿底 `#2E7D4F` + 米白网纹。
  - Error：错误红底 `#C0564A` + 米白网纹。
  - Paused：暂停灰底 `#6B7177` + 米白网纹。
  - `trayTooltip`：下载中 `Loofah · 正在下载 %1 项`；否则 `Loofah · 开源跨平台下载器`。
- 标题栏/窗口图标继续复用 `makeTrayIcon()` 生成的图标；UI 中其他小图标（check/chevron/plus/settings）不变。

## 完整改名映射

### 源码与构建

| 旧 | 新 |
|---|---|
| `src/neatdm-linux/` | `src/loofah/` |
| `src/neatdm-linux/neatdm-linux.pro` | `src/loofah/loofah.pro`（`TARGET = loofah`） |
| `src/neatdm-linux/resources/neatdm-linux.svg` | `src/loofah/resources/loofah.svg` |
| `src/neatdm-linux/resources/neatdm.ico` | `src/loofah/resources/loofah.ico` |
| `src/neatdm-linux/resources/neatdm.icns` | `src/loofah/resources/loofah.icns` |
| `resources/make_icons.py` 中的文件名 | 指向 `loofah.svg` / `loofah.ico` / `loofah.icns` |
| `packaging/windows/neatdm.nsi` | `packaging/windows/loofah.nsi` |
| `.gitignore` `src/neatdm-linux/build/` | `src/loofah/build/` |

`.pro` 中 `win32: RC_ICONS = resources/loofah.ico`，`macx: ICON = resources/loofah.icns`、`QMAKE_INFO_PLIST = resources/Info.plist`；`Info.plist` 更新 `CFBundleExecutable=loofah`、`CFBundleIdentifier=com.loofah.loofah`、`CFBundleName/CFBundleDisplayName=Loofah`、`CFBundleIconFile=loofah.icns`、版本 `2.0.0`。`main.cpp` 中 `setOrganizationName("Loofah")`、`setApplicationName("loofah")`、`setApplicationVersion("2.0.0")`、`setDesktopFileName("loofah")`、命令行描述改为 `Loofah —— 兼容 NDM 浏览器扩展的跨平台下载器`、日志前缀 `[loofah]`、单实例名 `loofah-*`。`networker.cpp` User-Agent 改为 `Loofah/2.0`。

### 运行期路径与系统集成

| 用途 | 旧 | 新 |
|---|---|---|
| Linux 配置 | `~/.config/NeatDM/neatdm-linux/config.ini` | `~/.config/Loofah/loofah/config.ini` |
| Linux 数据 | `~/.local/share/NeatDM/neatdm-linux/tasks.json` | `~/.local/share/Loofah/loofah/tasks.json` |
| Linux 缓存 | `~/.cache/NeatDM/neatdm-linux/temp/` | `~/.cache/Loofah/loofah/temp/` |
| Linux 自启 | `~/.config/autostart/neatdm-linux.desktop` | `~/.config/autostart/loofah.desktop` |
| Linux 桌面入口 | `/usr/share/applications/neatdm-linux.desktop` | `loofah.desktop`（`Name=Loofah`、`Exec=loofah`、`Icon=loofah`、`StartupWMClass=loofah`） |
| Linux 可执行/图标 | `/usr/bin/neatdm-linux`、`neatdm-linux.svg` | `/usr/bin/loofah`、`loofah.svg` |
| Windows 安装目录 | `%LOCALAPPDATA%\Programs\NeatDM` | `%LOCALAPPDATA%\Programs\Loofah` |
| Windows 卸载键 | `...\Uninstall\NeatDM` | `...\Uninstall\Loofah` |
| Windows 自启 Run 值 | `NeatDM` | `Loofah` |
| Windows 配置/数据 | `%APPDATA%\NeatDM\neatdm-linux\` | `%APPDATA%\Loofah\loofah\` |
| Windows 缓存 | `%LOCALAPPDATA%\NeatDM\neatdm-linux\cache\temp\` | `%LOCALAPPDATA%\Loofah\loofah\cache\temp\` |
| macOS 配置 | `~/Library/Preferences/NeatDM/neatdm-linux/config.ini` | `~/Library/Preferences/Loofah/loofah/config.ini` |
| macOS 数据 | `~/Library/Application Support/NeatDM/neatdm-linux/tasks.json` | `~/Library/Application Support/Loofah/loofah/tasks.json` |
| macOS 缓存 | `~/Library/Caches/NeatDM/neatdm-linux/temp/` | `~/Library/Caches/Loofah/loofah/temp/` |
| macOS LaunchAgent | `~/Library/LaunchAgents/com.neatdm.neatdm-linux.plist` | `~/Library/LaunchAgents/com.loofah.loofah.plist`（Label `com.loofah.loofah`） |
| 通知 D-Bus | `desktop-entry=neatdm-linux`、app name `NeatDM`、icon `neatdm-linux` | `desktop-entry=loofah`、app name `Loofah`、icon `loofah` |

### UI 文案

- 主窗口标题：`Loofah`；标题栏品牌文字：`Loofah`；左侧头部标题：`Loofah`。
- 关于文本：`<b>Loofah</b><br>兼容 NDM 浏览器扩展（neatextension.v1 协议）的跨平台下载器<br><br>监听：127.0.0.1:10007/download<br>在 Chrome / Firefox 中安装官方 NeatDownloadManager 扩展或随附的 Loofah 扩展即可接管下载。`
- 设置页扩展提示：`在浏览器中安装官方 NeatDownloadManager 扩展或 Loofah 扩展后，下载会自动交给 Loofah。`
- 托盘菜单顶部名称：`Loofah`；tooltip 见上。
- 错误/提示里出现的 `NeatDM` 自身名称全部改为 `Loofah`（如“请先停止正在运行的 Loofah”）。

### 打包、CI 与发布

- `src/loofah/package.sh`：默认 `VERSION=2.0.0`，`PKG_NAME="loofah-$VERSION-linux-x86_64"`，README.txt 品牌与路径改为 Loofah；产物 `dist/loofah-2.0.0-linux-x86_64.tar.gz` + `.sha256`。
- `src/loofah/package_deb.sh`：`DEB_NAME="loofah_${VERSION}_${ARCH}.deb"`，`Package: loofah`，`Homepage: https://github.com/RabbitAn/loofah`，安装路径与 desktop/icon 名改 loofah。
- `src/loofah/install.sh` / `uninstall.sh`：安装 `loofah`、`loofah.svg`、`loofah.desktop`、`loofah.desktop` 自启；卸载提示“已卸载 loofah”。
- `.github/workflows/release.yml`：所有 `src/neatdm-linux`、`neatdm-linux.exe`、`neatdm-linux.app`、`neatdm-linux.dmg`、`packaging\windows\neatdm.nsi` 改为 loofah 对应路径；默认 tag `v2.0.0`；版本号 `2.0.0`；Windows 产物 `loofah-2.0.0-windows-x64.zip`、`loofah-2.0.0-windows-x64-setup.exe`；macOS 产物 `loofah-2.0.0-macos-x86_64.dmg`；`-volname Loofah`；扩展产物 `loofah-chrome-extension-2.0.0.zip`；Release 标题/说明 `Loofah $TAG`；Windows README.txt 文案、安装路径、数据路径改为 Loofah。`v2.0.0` 不硬编码为唯一 tag（保留 `workflow_dispatch` 的 tag 输入与 tag==HEAD 校验）。
- `extension/package_extension.sh`：输出 `dist/loofah-chrome-extension-2.0.0.zip`；校验条目名同步（`manifest.json`、`bg.js`、`content.js`、`protocol.js`、`popup.html`、`popup.js`、`popup.css`、`icons/icon16.png` 等）。
- NSIS：`APP_NAME "Loofah"`，`InstallDir "$LOCALAPPDATA\Programs\Loofah"`，`InstallDirRegKey` 指向 `Uninstall\Loofah`，快捷方式 `Loofah.lnk`，卸载注册表键 `Uninstall\Loofah`，清理 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\Loofah`，卸载保留 `%APPDATA%\Loofah`，`OUTFILE "loofah-${VERSION}-windows-x64-setup.exe"`。
- Chrome 扩展：`manifest.json` 版本 `2.0.0`；`_locales/en` 与 `_locales/zh_CN` 中 11 处 `NeatDM` 文案改为 `Loofah`（如 `Sends downloads to Loofah`、`将浏览器下载交给 Loofah`、`Connected to Loofah`、`未连接 Loofah 桌面程序`、`Loofah Media`、`Loofah 媒体`、`Sent to Loofah`、`已发送到 Loofah` 等）；`popup.html` 标题与 `#ext-name` 改 `Loofah`；`content.js` 注释、面板宿主 id 改 `loofah-panel-host`、标题与提示 fallback 改 `Loofah` / `Sent to Loofah` / `Loofah not connected`；`bg.js` 注释同步。`neatextension.v1`、`ws://127.0.0.1:10007/download`、`__0NeatPostData9__:` 与 `protocol.js` 逻辑不变。

### 文档与网站

- `README.md`（英文）与 `README.zh-CN.md`（中文）：标题、简介、平台矩阵、构建命令（`src/loofah`、`qmake loofah.pro`）、安装/卸载命令、包名、可执行名、配置/数据/缓存路径、自启路径、扩展名与 zip 名、产物名、链接全部改为 Loofah；新增 “Migrating from NeatDM / neatdm-linux” 章节：升级前卸载旧版，首次启动自动迁移，旧数据保留，扩展需重新加载；兼容性说明保留 “compatible with the official NeatDownloadManager browser extension”。
- `docs/index.html`：标题、meta、logo/hero/界面示意、安装卡片（4 张）、产物 chips、FAQ、链接全部改为 Loofah 与新仓库地址；图标用新的 `docs/assets/icon.svg`；文案中作为自身名称的 `NeatDM` 全部改 `Loofah`，兼容性描述保留官方 NeatDownloadManager 扩展说明。
- 历史 `docs/superpowers/` 与 `src/loofah/docs/superpowers/` 文档内容不修改。

## 旧数据迁移设计

### 触发条件与时机

- 在 `main.cpp` 设置新组织名/应用名之后、获取单实例锁之后、`Settings::instance().load()` 之前调用一次 `Migration::migrateIfNeeded()`（新增 `src/core/migration.h/.cpp`）。
- **按产物（文件）独立判断，不按目录是否存在判断**：`DownloadManager::stateFilePath()` 每次启动都会 `mkpath` 新数据目录，目录存在不能代表已有新数据。
  - `config.ini`：旧配置存在且新配置不存在时迁移。
  - `tasks.json`：旧任务存在且新任务不存在时迁移。
  - 开机自启：旧自启入口存在或旧配置 `AppAutoStart=true` 时迁移。
  - 已经存在的新文件一律不覆盖；某个产物迁移失败不会阻止其他产物，下次启动时只重试仍然缺失的产物。
- 旧目录完全不存在（全新用户）时什么都不做。
- 迁移失败只向 stderr 打印 `[loofah] 警告：旧版数据迁移失败：...`，继续以默认配置启动；不删除旧数据。

### 路径计算

- 旧路径按旧 org/app（`NeatDM` / `neatdm-linux`）计算，新路径按新 org/app（`Loofah` / `loofah`）计算。实现方式：在迁移函数内临时保存当前 org/app，调用 `QCoreApplication::setOrganizationName/ setApplicationName` 切换到旧值后，用 `QStandardPaths::writableLocation()` 取 `AppConfigLocation`、`AppDataLocation`、`CacheLocation`、`ConfigLocation`，再恢复新值；旧自启路径按平台分别使用旧文件名（Linux `autostart/neatdm-linux.desktop`、Windows Run 值 `NeatDM`、macOS `~/Library/LaunchAgents/com.neatdm.neatdm-linux.plist`），新自启通过 `setAutostartEnabled` 写入。
- 旧默认临时目录 = 旧 `CacheLocation + "/temp"`；新默认临时目录 = 新 `CacheLocation + "/temp"`。
- 可测试性：暴露一个接收显式路径结构的实现（如 `migrateLegacyData(const LegacyPaths& oldPaths, const LegacyPaths& newPaths, const QString& currentExePath)`），`migrateIfNeeded()` 只负责计算真实路径并调用它；单测直接传临时目录，不依赖 `QStandardPaths` 环境缓存。

### 迁移内容

1. **配置 `config.ini`**：旧配置存在且新配置不存在时，复制到新配置路径（创建父目录）。若旧配置中的 `TempDirectory` 等于旧默认临时目录，则把新配置中的该值改写为新默认临时目录；若旧配置不存在或未设置 `TempDirectory`，按默认处理（无需改写，新默认即新路径）；若为自定义路径，则原样保留。
2. **任务 `tasks.json`**：旧任务存在且新任务不存在时复制到新数据路径。**逐任务判断**：`tempPath` 位于旧默认临时目录下的任务，把前缀改写为新默认临时目录（保留文件名与 `.parts` 目录对应关系）；`tempPath` 位于自定义临时目录下的任务保持原样。写回时保持合法 JSON（使用 `QSaveFile` 原子写入）。旧配置不存在时同样按“旧默认临时目录”处理。
3. **临时文件**：只要第 2 步改写了至少一个任务的 `tempPath`（或第 1 步把 `TempDirectory` 从旧默认改写到新默认），就把旧默认临时目录递归复制到新默认临时目录（包含 `<id>.part` 与 `<id>.parts` 目录）；目标已存在的文件不覆盖，只补齐缺失项。旧配置使用自定义临时目录、且没有任务指向旧默认临时目录时，不复制临时文件。复制失败记录警告但不中断其余迁移。这样每个被改写的 `tempPath` 都有对应文件被复制到新位置，不存在“路径改了但文件没复制”的情况。
4. **开机自启**：检查旧自启入口是否存在（Linux 旧 `.desktop` 文件；Windows 旧 `Run\NeatDM` 值；macOS 旧 LaunchAgent plist）或旧配置 `AppAutoStart=true`。若存在/为真：调用 `setAutostartEnabled(true, QCoreApplication::applicationFilePath())` 写入新入口（覆盖为当前 Loofah 可执行文件路径）；随后删除旧自启入口（Linux 删除旧 `.desktop`；Windows 删除 `Run\NeatDM`；macOS 删除旧 plist）。若旧入口不存在且旧配置未开启自启，则不动新自启（默认不启用）。旧入口已删除后再次启动不会重复触发。
5. 旧目录、旧 `tasks.json`、旧 `config.ini` 与旧临时文件保留不删，作为回退备份；旧安装的可执行文件不处理。

### 幂等与边界

- 各产物独立判断，已有新文件不覆盖；再次启动时所有已迁移产物被跳过，缺失产物会重试，因此重复调用结果稳定。
- 若旧目录不存在（全新用户），什么都不做，直接使用新默认路径。
- 迁移过程中单实例锁已持有，避免同进程重复迁移；若旧版应用正在运行，README 提示先退出旧版再启动 Loofah。
- `tasks.json` 中处于 `Probing`/`Downloading` 的任务沿用现有 `loadState` 逻辑重置为 `Queued`；已完成任务保持完成。
- **升级顺序与自启**：README 推荐的升级流程为“先安装/首次启动 Loofah（触发迁移并写入新自启），再卸载旧版”，避免旧版 `uninstall.sh` 先删掉旧自启文件导致无从判断。若用户已先卸载旧版，旧配置中 `AppAutoStart=true` 仍可触发新自启；若旧配置也不存在（旧版从未打开过设置），自启无法自动恢复，README 说明可在设置中手动重新开启。

### 测试

- 新增 `tests/migration_test.cpp`：用临时目录构造旧版 `NeatDM/neatdm-linux` 配置、任务、临时文件与旧自启文件，直接调用可注入路径的 `migrateLegacyData(oldPaths, newPaths, currentExePath)`，断言：
  - 配置、任务复制到新路径；
  - `TempDirectory` 与任务 `tempPath` 前缀被正确改写；自定义 `TempDirectory` 不被改写、临时文件不复制；
  - 旧配置不存在时按默认临时目录改写任务 `tempPath` 并复制临时文件；
  - 自定义 `TempDirectory` 但个别任务 `tempPath` 位于旧默认临时目录时，该任务被改写且对应文件被复制，其他任务保持原样；
  - `.part` 与 `.parts` 被复制，已存在的目标文件不被覆盖；
  - 新配置/新任务已存在时不被覆盖、不重复迁移；仅新配置存在时仍会迁移缺失的新任务；
  - 旧自启存在（或旧配置 `AppAutoStart=true`）时新自启生成且旧自启被删除；
  - 重复调用不破坏结果。
- 现有测试全部更新到新名称并保持通过（见下）。

## 兼容性

- 协议层零改动：端口 `10007`、路径 `/download`、子协议 `neatextension.v1`、WebSocket 握手与消息格式、`__0NeatPostData9__:` 标记、`notes/PROTOCOL.md` 字段顺序、最大 118784 字节限制。
- 官方 NeatDownloadManager 浏览器扩展、第三方兼容客户端仍可连接 Loofah；随附 Chrome 扩展改名后同样使用原协议。
- 旧版 `tasks.json` 字段结构不变；迁移只改写 `tempPath` 路径前缀。
- 旧仓库 URL 由 GitHub 重定向到 `RabbitAn/loofah`；旧 Release `v1.0.0` 保留。

## 仓库、发布与验证

1. 在功能分支完成全部代码/文档改动并通过测试后合并回 master。
2. 重命名 GitHub 仓库：`gh repo rename loofah --repo RabbitAn/neatdm-linux`；更新本地 `origin` URL；确认 Pages 在 `https://rabbitan.github.io/loofah/` 可访问。
3. 推送 master 与 tag `v2.0.0`，触发 `.github/workflows/release.yml`；确认 5 个 job 全部成功，`v2.0.0` Release 含 12 个资产（`loofah-2.0.0-*` 与 `loofah-chrome-extension-2.0.0.zip` 及各自 `.sha256`）；Release 标题为 `Loofah v2.0.0`，说明用中文且不署名 Claude。
4. 本地验证：
   - `qmake && make` 构建通过；全部 C++ 单测（autostart/notify/tray_icon/hash_utils/hls_pause/pause_resume/aes128/migration 等）通过。
   - 启动 `tests/testserver.py --port 18080`，运行 `tests/ws_client_test.py`、`tests/hls_test.py`、`tests/chrome_e2e.py`、`tests/chrome_extension_e2e.py` 全绿（测试内路径/文案更新为 Loofah）。
   - `package.sh`、`package_deb.sh`、`extension/package_extension.sh` 本地生成产物，校验文件名、control 信息、desktop 文件、图标存在；用 `ar x` + `tar -xzf` 检查 deb。
   - 实际启动新二进制：确认窗口标题/图标、托盘图标与 tooltip、关于文本、配置/数据路径为 `Loofah/loofah`；在存在旧 `NeatDM/neatdm-linux` 数据的模拟环境验证自动迁移后任务列表与未完成任务续传。
   - 运行 `tests/chrome_extension_e2e.py` 验证扩展新名称与面板正常。
   - 停止测试进程，重新启动生产程序（`~/.local/bin/loofah --minimized`，安装新版本后），确认端口 10007 正常监听。

## 已做的取舍（构建者可直接照做）

- 迁移用“复制 + 改写路径”而不是移动/删除旧数据：失败可回退，旧版仍可用；代价是磁盘上保留一份旧数据，README 说明可手动清理。
- 迁移函数同时提供可注入路径的内部实现（供单测直接传临时目录），`migrateIfNeeded()` 负责按平台计算真实旧/新路径；避免测试依赖 `QStandardPaths` 缓存与环境变量。
- 不自动卸载旧版安装文件，避免在用户不知情时删除二进制/包；旧自启入口会清理以免开机同时拉起旧版。
- 新品牌色不只用于图标和托盘，也同步应用到应用主题强调色、落地页和扩展弹窗的蓝色强调处，避免绿色图标与蓝色界面割裂；只换颜色 token，不改布局与交互。
- 迁移按文件独立判断而不是按目录判断，避免新数据目录被 `mkpath` 后误判为“已迁移”；临时文件与 `tempPath` 改写成对处理，杜绝路径已改但文件未复制。
- README 升级流程建议先启动 Loofah 完成迁移再卸载旧版，以保留旧自启信息。
- 历史设计文档不改名，避免大规模无意义改动；新设计文档记录改名决策。
- 版本直接升到 `2.0.0`（破坏性标识变更），不保留 1.x 兼容层。
- 托盘动画沿用现有 8 帧 phase 机制，仅替换绘制内容与配色，不重构动画框架。
- 扩展面板宿主 id 改为 `loofah-panel-host`，相关 E2E 选择器同步更新。

## 留给构建者

- 丝瓜络网纹球 SVG 的具体贝塞尔路径与 16px 简化策略，在满足上述视觉约束与可辨识度前提下自行绘制并通过 16/32/48/128/256 渲染检查。
- 托盘图标各状态的网纹绘制细节与 Active 动画具体形态（脉动或点缀弧线相位移动）。
- 迁移代码的目录复制实现（`QDirIterator`/递归复制、错误收集方式）与 `QSaveFile` 细节。
- 落地页/README 的具体文案措辞（保持现有语气与结构，只替换品牌与必要说明）。
- 测试断言与新增迁移测试的具体结构（遵循现有测试风格）。
