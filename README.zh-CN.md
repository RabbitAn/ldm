# LDM — 跨平台开源下载器

[English](README.md) | 简体中文

LDM 是跨平台桌面下载器：Qt5/C++ 桌面界面 + 多连接下载引擎 + HLS（m3u8）下载与合并 + 内置 MD5 / SHA-256 校验 + 与官方 NeatDownloadManager 浏览器扩展协议兼容的 WebSocket 服务端。支持 Linux、Windows 与 macOS，并附带自研 Manifest V3 Chrome 扩展（下载接管、右键菜单、页面媒体嗅探面板与弹窗状态）。

本程序在 `127.0.0.1:10007` 承接扩展发来的下载请求（`ws://127.0.0.1:10007/download`，子协议 `neatextension.v1`）。

> 本项目是第三方兼容实现，与 Neat Download Manager 官方无关。

## 功能

- **多连接分段下载**：先发 `Range: bytes=0-0` 探测，支持 Range 时按连接数（默认 8）均分分段并发下载，写入预分配的临时文件
- **断点续传**：暂停/继续、程序异常退出后重启自动恢复、分段级续传（从各分段已完成偏移继续请求）
- **非分段场景**：服务器忽略 Range 时自动回退单连接；支持 chunked（未知长度）、重定向（最多 10 跳）、POST 表单提交
- **探测失败自动重试**：探测阶段遇到瞬时连接关闭 / 5xx 自动重试（最多 3 次，1/2/3 秒退避），并带 30 秒传输超时
- **全局限速**（令牌桶，`BandWidthLimit` 字节/秒）
- **下载失败自动重试**（最多 5 次，间隔 1 秒）
- **任务持久化**（`tasks.json`）与崩溃恢复
- **HLS（m3u8）下载与合并**：兼容官方扩展的 `6:hls` 请求（`6:media` 直链按普通下载处理），
  支持 master 播放列表选码率、`EXT-X-BYTERANGE`、`EXT-X-MAP` fMP4 分片、AES-128-CBC 解密，
  并发下载分片并合并输出 `.ts`（或 fMP4 的 `.mp4`）；支持暂停/续传（跳过已完成分片），
  完成后自动清理临时分片目录
- **MD5 / SHA-256 校验**：下载完成后后台单遍计算 MD5 与 SHA-256；新建下载可填写期望校验值，也会自动读取 HTTP 200 响应头的 `Content-MD5` / `Digest` / `Repr-Digest` 摘要；有期望值时比对，不一致标为错误、保留文件并弹出「校验失败」通知，右键可「重新校验」或「重新下载」；无期望值时记录结果，可在任务悬浮提示查看、右键复制；设置中提供开关「下载完成后校验 MD5 / SHA-256」（配置键 `VerifyHash`，默认开启）
- **桌面界面**：
  - 自绘无边框窗口：自定义标题栏（应用图标、菜单、最小化/最大化/关闭按钮），支持标题栏拖动、双击最大化、窗口四边与四角缩放
  - 深色主题：默认跟随系统深浅色（Linux 通过桌面门户检测并实时响应切换），设置中可切换「跟随系统 / 浅色 / 深色」（配置键 `ThemeMode`），标题栏、表格、菜单、对话框统一配色
  - 原生桌面工具风格：真实列头（文件名 / 大小 / 进度 / 速度 / 状态 / 描述·地址）、10 格分段进度条 + 等宽百分比、状态栏（活动统计、总速度、扩展服务连接状态）
  - 多选任务：Ctrl / Shift 多选、Ctrl+A 全选、Delete 键删除，批量继续 / 暂停 / 删除（删除含已完成或校验失败任务时统一确认是否同时删除文件）
  - 新建下载对话框（可填写期望的 MD5 / SHA-256 校验值）、分类导航的设置对话框、空列表引导页
  - 单实例保护：同一用户只运行一个实例，重复启动时唤醒已有主窗口（从托盘/最小化恢复）后退出，避免端口冲突与重复托盘图标
- **托盘与自启**：下载盒 + LDM 标签托盘图标，按状态变色（下载中青绿盒子脉动循环、完成绿色闪现、出错红色、暂停灰色、空闲静止）；托盘菜单顶部显示应用图标与 LDM 标题；收到下载请求、下载完成与校验失败时弹出系统桌面通知（Linux 通过 `org.freedesktop.Notifications` D-Bus 服务，不可用时回退托盘气泡；Windows/macOS 使用托盘气泡/系统通知中心；`--headless` 模式不弹）；关闭窗口最小化到托盘、开机自启（Linux XDG autostart / Windows 注册表 Run 键 / macOS LaunchAgent）
- **安装 / 卸载 / 打包脚本**：`install.sh`、`uninstall.sh`、`package.sh`、`package_deb.sh`、`extension/package_extension.sh`
- **Chrome 扩展（`extension/chrome/`，Manifest V3，中英双语）**：
  - 接管浏览器下载：桌面程序已连接且弹窗中「接管浏览器下载」开启时，`chrome.downloads.onCreated` 捕获的 http/https 下载发送给 LDM 并取消 Chrome 原生下载；桌面程序未运行、接管开关关闭、非 http(s)（如 `blob:` / `data:`）或消息超过 118784 字节时不接管，回退浏览器原生下载
  - 右键菜单：「使用 LDM 下载」（链接 / 图片 / 视频 / 音频 / 页面）与「使用 LDM 下载媒体」（视频 / 音频 / 链接）；`.m3u8` 链接按 `6:hls` 发送，其余链接 `6:normal`，音视频元素按 `6:media` 发送
  - 页面媒体嗅探面板：内容脚本注入页面（Shadow DOM，可拖动 / 关闭），汇总网络响应（`video/*`、`audio/*`、HLS/DASH MIME 或媒体扩展名）与页面 `<video>/<audio>/<source>` 候选，一键发送到 LDM
  - 弹窗：显示连接状态（已连接 / 未连接 / 等待）、版本号、「接管浏览器下载」开关、当前标签页媒体候选数量与使用提示；未连接时工具栏角标显示 `!`
  - 中英双语（`_locales/en`、`_locales/zh_CN`）
- **浏览器扩展协议兼容**：
  - WebSocket 服务端 `127.0.0.1:10007`，路径 `/download`，子协议 `neatextension.v1`
  - 连接后发送 `WinVersion1424`、`waiting`（有活动浏览器任务时）、`ShowPanelChrome/Fox/Edge=1|0`
  - 广播 `waiting` / `nowaiting`，扩展据此决定是否在消息末尾追加 `7:`/`8:` 字段
  - 解析 `1:方法`、`2:URL`、`6:类型`、`4/9:描述`、`5:页面URL`、`7:大小`、`8:Content-Type`、`10:`、`11:` 及 `Origin/Referer/Cookie/X-*` 等请求头，`__0NeatPostData9__:` 后的 POST 请求体
  - 透传 Cookie / Referer / Origin / X-* 头；未指定 UA 时使用设置中的默认 UA（与 NDM 一致的 Chrome 107 UA）
  - 同时兼容随附的 LDM Chrome 扩展与官方 NeatDownloadManager 扩展（Chrome / Edge / Firefox）
- **配置文件键名与 NDM 一致**：`DownloadDirectory`、`TempDirectory`、`MaxConnections`、`ConnectionsAtOnce`、`BandWidthLimit`、`UseUAgent`、`DefaultAgent`、`_ProxyType`（0 无 / 1 HTTP / 2 SOCKS5）、`_ProxyAddress`、`_ProxyPort`、`_UserName`、`_PassWord`、`ChromePanel`、`FoxPanel`、`EdgePanel`、`CompletionDialog`、`MinimizeToTray`、`AppAutoStart`、`ThemeMode`、`VerifyHash`

## 下载与安装

全部发布产物及对应 `.sha256` 校验文件见 [GitHub Releases](https://github.com/RabbitAn/ldm/releases/latest)（版本 `3.0.1`）。项目主页：[https://rabbitan.github.io/ldm/](https://rabbitan.github.io/ldm/)。产物列表：

| 平台 | 产物 |
| --- | --- |
| Linux x86_64 | `ldm-3.0.1-linux-x86_64.tar.gz`、`ldm_3.0.1_amd64.deb` |
| Windows x64 | `ldm-3.0.1-windows-x64.zip`、`ldm-3.0.1-windows-x64-setup.exe` |
| macOS x86_64 | `ldm-3.0.1-macos-x86_64.dmg` |
| Chrome 扩展 | `ldm-chrome-extension-3.0.1.zip` |

### Linux（x86_64）

**Debian `.deb`（系统级安装，推荐 Debian 12+ / Ubuntu 22.04+）：**

```bash
sudo apt install ./ldm_3.0.1_amd64.deb
# 或：sudo dpkg -i ldm_3.0.1_amd64.deb && sudo apt-get -f install
```

- 需要 glibc `>= 2.35`（Debian 12+ / Ubuntu 22.04+）、Qt5 运行时库（`libqt5core5a`、`libqt5gui5`、`libqt5widgets5`、`libqt5network5`、`libqt5dbus5`、`libqt5concurrent5`、`libqt5svg5`，新版 Ubuntu 提供 `t64` 替代包），并推荐安装 `fonts-noto-cjk`（中文界面字体）。
- 安装 `/usr/bin/ldm`、桌面菜单项与矢量图标；正式发布的 `.deb` 由 CI 在 Ubuntu 22.04 上构建。
- 卸载：`sudo apt remove ldm`，配置、任务状态与下载文件会保留。

**便携 `tar.gz`（当前用户安装，无需 root）：**

```bash
tar xzf ldm-3.0.1-linux-x86_64.tar.gz
cd ldm-3.0.1-linux-x86_64
./install.sh      # 安装到 ~/.local（支持 PREFIX / XDG_DATA_HOME / XDG_CONFIG_HOME / DESTDIR）
ldm
```

`install.sh` 会安装以下文件：

- 程序：`~/.local/bin/ldm`
- 图标：`~/.local/share/icons/hicolor/scalable/apps/ldm.svg`
- 应用菜单项：`~/.local/share/applications/ldm.desktop`
- 开机自启项：`~/.config/autostart/ldm.desktop`（`--minimized` 启动到托盘）

便携包需要系统提供 Qt 5.15 运行时及 Qt SVG 图片插件（Debian/Ubuntu 运行时包：`libqt5core5a libqt5gui5 libqt5widgets5 libqt5network5 libqt5dbus5 libqt5concurrent5 libqt5svg5`；Arch：`qt5-base` / `qt5-svg`；`qtbase5-dev` / `libqt5svg5-dev` 等开发包仅构建时需要）。安装后可从应用菜单启动 “LDM”。开机自启也可在「设置」对话框中通过「开机自动启动（最小化到托盘）」复选框启用或关闭。`uninstall.sh` 仅删除上述四个文件，不删除配置、任务状态与下载数据。发布包内的 `README.txt` 有同样的说明。

### Windows（x64）

**绿色 ZIP（免安装）：** 下载 `ldm-3.0.1-windows-x64.zip` 并解压，双击顶层目录 `ldm-3.0.1-windows-x64` 内的 `ldm.exe` 即可运行（包含 Qt 运行时 DLL/插件与 `README.txt`）；整个目录可移动到任意位置。

**NSIS 安装程序：** 运行 `ldm-3.0.1-windows-x64-setup.exe`。按当前用户安装（无需管理员权限），默认安装到 `%LOCALAPPDATA%\Programs\LDM`，并创建开始菜单与桌面快捷方式。

- **卸载：** 打开「设置 → 应用 → 已安装的应用 → LDM → 卸载」（或运行 `%LOCALAPPDATA%\Programs\LDM\Uninstall.exe`）。卸载器会删除安装目录、快捷方式、卸载注册表项以及开机自启值 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM`；`%APPDATA%\LDM` 中的用户配置与任务状态以及已下载文件会保留。
- **未签名提示：** 可执行文件与安装程序未签名，首次运行可能出现 SmartScreen 提示，选择「更多信息 → 仍要运行」。

### macOS（x86_64）

下载 `ldm-3.0.1-macos-x86_64.dmg`，打开后将 `ldm.app` 拖入 `/Applications`。

- 应用为 ad-hoc 签名，**未公证**。首次打开会被 Gatekeeper 拦截：右键应用 → **打开**（或在「系统设置 → 隐私与安全性」中选择「仍要打开」）。也可以直接移除隔离属性：

  ```bash
  xattr -dr com.apple.quarantine /Applications/ldm.app
  ```

- **Apple Silicon（M1/M2/M3 等）：** 当前仅提供 x86_64 构建，需先安装 Rosetta 2：

  ```bash
  softwareupdate --install-rosetta
  ```

- 最低系统版本 macOS 10.13；CI 在 `macos-15-intel` 上使用 Qt 5.15.2 `clang_64` 构建。
- **卸载：** 退出 LDM，删除 `/Applications/ldm.app`；如启用过开机自启，再删除 `~/Library/LaunchAgents/com.ldm.ldm.plist`。可选清理用户数据：`~/Library/Application Support/LDM`、`~/Library/Preferences/LDM` 与 `~/Library/Caches/LDM`。

### Chrome 扩展

下载 `ldm-chrome-extension-3.0.1.zip`（ZIP 根目录直接是 `manifest.json`，解压后即可加载），或使用源码仓库中的 `extension/chrome` 目录：

1. 在 Chrome（或 Edge）地址栏打开 `chrome://extensions`（Edge 为 `edge://extensions`）。
2. 打开右上角「开发者模式」。
3. 点击「加载已解压的扩展程序」，选择解压后的 ZIP 目录（含 `manifest.json` 的那一层）或源码目录 `extension/chrome`。
4. 启动 LDM 桌面程序，扩展会自动连接 `ws://127.0.0.1:10007/download`；弹窗显示「已连接 LDM」，工具栏角标消失。

说明：

- 扩展未发布到 Chrome Web Store，需按上述开发者模式加载。官方 NeatDownloadManager 扩展同样兼容本桌面程序，两者安装其一即可，避免重复接管。
- 桌面程序未运行或弹窗中的「接管浏览器下载」关闭时，下载自动回退为 Chrome 原生下载。
- **权限说明**：`webRequest` / `webNavigation` 观察下载与媒体响应，以还原请求方法、POST 请求体、Content-Type 及 Referer / Origin / User-Agent / Cookie / X-* 头；`cookies` 为下载地址附带 Cookie；`downloads` 检测并在接管后取消浏览器原生下载；`contextMenus` 添加两个 LDM 右键菜单项；`storage` 保存接管开关与面板状态；`tabs` 向页面内容脚本推送媒体候选；`<all_urls>` 与 `http://*/*`、`https://*/*` 内容脚本用于在任意站点嗅探媒体并渲染页面面板。所有通信仅限本机回环 `127.0.0.1:10007`。
- 页面面板可按标签页关闭；桌面端设置中关闭 Chrome 面板开关时会广播 `ShowPanelChrome=0`。

## 从旧版 Loofah / NeatDM 升级

LDM 3.0.1 是 Loofah Download Manager 的正式名称，同时兼容从 Loofah 2.x 与旧版 `NeatDM` / `neatdm-linux` 升级。可执行文件名、包名、安装路径以及配置/数据目录均已变化。升级前请先退出旧版，并推荐按以下顺序操作：**先安装并首次启动 LDM 完成自动迁移，再卸载旧版 Loofah / NeatDM**。首次启动时，LDM 会按 `Loofah` 优先、`NeatDM` 其次的顺序查找旧数据，把旧的 `config.ini`、`tasks.json` 与未完成的临时文件复制到新的 `LDM/ldm` 位置（同时改写所复制配置与任务中的默认临时目录），并把开机自启迁移为 `ldm.desktop` / `Run\LDM` / `com.ldm.ldm.plist`（同时删除旧自启入口）。已存在的新文件不会被覆盖；旧 `Loofah/loofah` 与 `NeatDM/neatdm-linux` 数据都会保留作为回退备份，确认一切正常后可手动删除。Chrome 扩展名称与清单已变更，需重新加载 `ldm-chrome-extension-3.0.1.zip`（或源码 `extension/chrome`）。若先卸载了旧版且旧配置已不存在（旧自启入口也已删除），自启无法自动判断，请在 LDM 的「设置」中手动重新开启「开机自动启动」。

## 构建

依赖：Qt 5.15（Core / Gui / Widgets / Network / Concurrent，Linux 另需 DBus，含 Qt SVG 图片插件）、g++（C++17）、qmake 与 `make`（Windows 为 `nmake`）。AES-128-CBC 解密已内置实现，不再调用 OpenSSL 做分片解密；但 **Windows 上 Qt 5.15 的 HTTPS/TLS 网络栈仍需在运行时加载 OpenSSL 1.1 的 `libssl-1_1-x64.dll` 与 `libcrypto-1_1-x64.dll`**（OpenSSL 3.x 的 `libssl-3-x64.dll` 不兼容）。

### Linux

```bash
# Debian / Ubuntu
sudo apt install qtbase5-dev libqt5svg5-dev g++ make
# Arch Linux
sudo pacman -S qt5-base qt5-svg gcc make

cd src/ldm
mkdir -p build && cd build
qmake ../ldm.pro
make -j"$(nproc)"
cd ..
# 生成 build/ldm
```

### Windows（MSVC 2019 x64）

使用 MSVC x64 开发者环境与 Qt 5.15.2 `win64_msvc2019_64`（含 `qtbase`、`qtsvg`、`qttools`）。CI 通过 `aqtinstall` 安装：

```powershell
pip install aqtinstall
aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 --archives qtbase qtsvg qttools -O C:\Qt
$env:PATH = "C:\Qt\5.15.2\msvc2019_64\bin;$env:PATH"

cd src\ldm
if (-not (Test-Path build)) { mkdir build }
cd build
qmake ..\ldm.pro CONFIG+=release CONFIG-=debug CONFIG-=debug_and_release
nmake
cd ..
```

部署运行时（绿色包或安装程序暂存目录）：

```powershell
windeployqt --release --compiler-runtime --no-translations --dir <stage> <path>\build\ldm.exe
```

确保 `platforms\qwindows.dll`、`imageformats\qsvg.dll`、`Qt5Svg.dll` 与 `styles\qwindowsvistastyle.dll` 存在（发布工作流会在缺失时从 Qt 安装目录复制）。

`windeployqt` 不会部署 OpenSSL 1.1。在 MSVC x64 开发环境（Developer PowerShell）中运行 `packaging/windows/prepare_openssl.ps1` 构建并取出运行库，再把两个 DLL 放到 `ldm.exe` 同级目录（否则所有 HTTPS 下载都会报 `TLS initialization failed`）：

```powershell
pwsh -File packaging\windows\prepare_openssl.ps1 -OutputDir dist\openssl-runtime
Copy-Item dist\openssl-runtime\libssl-1_1-x64.dll, dist\openssl-runtime\libcrypto-1_1-x64.dll <stage>
```

### macOS（Qt 5.15.2 clang_64，x86_64）

```bash
pip3 install aqtinstall
aqt install-qt mac desktop 5.15.2 clang_64 --archives qtbase qtsvg qttools -O "$HOME/Qt"
export PATH="$HOME/Qt/5.15.2/clang_64/bin:$PATH"

cd src/ldm
mkdir -p build && cd build
qmake ../ldm.pro
make -j"$(sysctl -n hw.ncpu)"
cd ..
```

部署运行时、ad-hoc 签名并生成 DMG（与发布工作流一致）：

```bash
macdeployqt build/ldm.app
codesign --force --deep --sign - build/ldm.app
stage="$(mktemp -d)"
cp -R build/ldm.app "$stage/"
ln -s /Applications "$stage/Applications"
hdiutil create -volname LDM -srcfolder "$stage" -ov -format UDZO build/ldm.dmg
```

## 运行

```bash
./build/ldm                                   # 启动 GUI
./build/ldm "https://example.com/f.zip"       # 启动并直接添加任务
./build/ldm --add URL --dir ~/Downloads --file name.bin --connections 8
./build/ldm --headless --quit-when-done --add URL --dir /tmp/out   # 无界面模式（自动化测试用）
./build/ldm --minimized                       # 启动后隐藏到托盘
```

Windows 下可执行文件为 `build\ldm.exe`；macOS 下运行 `build/ldm.app/Contents/MacOS/ldm` 或打开 `build/ldm.app`。

命令行选项：

| 选项 | 说明 |
| --- | --- |
| `[url]` | 可选的位置参数下载地址 |
| `--add <url>` | 直接添加下载地址 |
| `--dir <dir>` | 保存目录 |
| `--file <name>` | 文件名 |
| `--connections <n>` | 该任务的连接数 |
| `--headless` | 不显示界面（自动化测试用） |
| `--quit-when-done` | 所有任务完成后退出（配合 `--headless`） |
| `--minimized` | 启动后隐藏主窗口（系统托盘可用时） |
| `--screenshot <file>` | 启动后截图保存并退出（测试用） |
| `--help` / `--version` | 显示帮助 / 版本号（`3.0.1`） |

浏览器集成：安装随附的 LDM Chrome 扩展或官方 NeatDownloadManager 扩展即可，扩展会自动连接 `ws://127.0.0.1:10007/download`，无需额外配置。若本程序未运行，扩展回退为浏览器原生下载。

## 配置与数据位置

路径遵循 Qt `QStandardPaths`，组织名 `LDM`、应用名 `ldm`：

| 平台 | 配置（`config.ini`） | 任务状态（`tasks.json`） | 默认临时文件 | 开机自启 |
| --- | --- | --- | --- | --- |
| Linux | `~/.config/LDM/ldm/config.ini`（`XDG_CONFIG_HOME`） | `~/.local/share/LDM/ldm/tasks.json`（`XDG_DATA_HOME`） | `~/.cache/LDM/ldm/temp/`（`XDG_CACHE_HOME`） | `~/.config/autostart/ldm.desktop` |
| Windows | `%APPDATA%\LDM\ldm\config.ini` | `%APPDATA%\LDM\ldm\tasks.json` | `%LOCALAPPDATA%\LDM\ldm\cache\temp\` | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM` |
| macOS | `~/Library/Preferences/LDM/ldm/config.ini` | `~/Library/Application Support/LDM/ldm/tasks.json` | `~/Library/Caches/LDM/ldm/temp/` | `~/Library/LaunchAgents/com.ldm.ldm.plist` |

临时文件默认命名为 `<任务ID>.part`；HLS 任务使用 `<任务ID>.parts/` 分片目录，完成后自动删除。可在设置中修改 `TempDirectory`。

配置键：`DownloadDirectory`、`TempDirectory`、`MaxConnections`、`ConnectionsAtOnce`、`BandWidthLimit`、`UseUAgent`、`DefaultAgent`、`_ProxyType`、`_ProxyAddress`、`_ProxyPort`、`_UserName`、`_PassWord`、`ChromePanel`、`FoxPanel`、`EdgePanel`、`CompletionDialog`、`MinimizeToTray`、`AppAutoStart`、`ThemeMode`、`VerifyHash`。

## 打包

在 `src/ldm` 下运行（扩展脚本在仓库根目录）：

| 脚本 | 产物 / 用途 |
| --- | --- |
| `src/ldm/install.sh` | 安装到当前用户（默认前缀 `~/.local`，无需 root；未构建时自动 qmake && make）：程序、图标、桌面入口与 XDG 自启项。支持 `PREFIX`、`XDG_DATA_HOME`、`XDG_CONFIG_HOME`、`DESTDIR`。 |
| `src/ldm/uninstall.sh` | 卸载（仅删除上述四个文件，保留配置、任务状态与下载数据）。 |
| `src/ldm/package.sh` | 打包发布版：`dist/ldm-<版本>-linux-x86_64.tar.gz`（含可执行文件、图标、`install.sh`、`uninstall.sh`、`README.txt` 与 `.sha256`）。 |
| `src/ldm/package_deb.sh` | 生成 `dist/ldm_<版本>_<架构>.deb` 及 `.sha256`（仅用 `ar`/`tar`，不依赖 `dpkg-deb`）。支持 `VERSION`（默认 `3.0.1`）、`ARCH`（默认 `amd64`）、`DIST_DIR`。 |
| `extension/package_extension.sh` | 将 `extension/chrome/` 打包为 `dist/ldm-chrome-extension-3.0.1.zip` 及 `.sha256`，ZIP 根目录为 `manifest.json`。支持 `DIST_DIR`。 |

Windows 与 macOS 产物由 [`.github/workflows/release.yml`](.github/workflows/release.yml) 在 `v*` tag 推送、手动 `workflow_dispatch`（`tag` 输入）或向 `master` 提交 PR 时构建（PR 只构建验证并运行 HTTPS 冒烟测试，不执行 `publish` 发布）：

- Linux（`ubuntu-22.04`）：安装 Qt5 开发包、构建，运行 `package_deb.sh` 与 `package.sh`，上传 `.deb`、`.tar.gz` 与 `.sha256`。
- Windows（`windows-2022`）：MSVC 2019 x64 + Qt 5.15.2 `msvc2019_64`，qmake/nmake 构建，`windeployqt` 部署并附带 OpenSSL 1.1 运行库，生成绿色包 `ldm-3.0.1-windows-x64.zip` 与 NSIS 安装程序 `ldm-3.0.1-windows-x64-setup.exe`（脚本 [`packaging/windows/ldm.nsi`](packaging/windows/ldm.nsi)），两者各生成 `.sha256`，并在无外部 OpenSSL PATH 环境下对两者分别做 HTTPS 下载冒烟测试。
- macOS（`macos-15-intel`）：Qt 5.15.2 `clang_64`，qmake/make，`macdeployqt`，ad-hoc `codesign`，生成 `ldm-3.0.1-macos-x86_64.dmg` 及 `.sha256`。
- 扩展（`ubuntu-22.04`）：运行 `extension/package_extension.sh` 并上传 ZIP 及 `.sha256`。
- 发布 job：下载全部产物并用 `gh release upload --clobber` 上传到 GitHub Release。

## 平台功能差异

| 能力 | Linux | Windows | macOS |
| --- | --- | --- | --- |
| 系统通知 | `org.freedesktop.Notifications` D-Bus 服务；不可用时回退托盘气泡 | `QSystemTrayIcon::showMessage`（托盘气泡 / Toast） | `QSystemTrayIcon::showMessage`（通知中心） |
| 开机自启 | XDG autostart `~/.config/autostart/ldm.desktop`（`--minimized`） | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM` = `"<程序路径>" --minimized` | LaunchAgent `~/Library/LaunchAgents/com.ldm.ldm.plist`（`RunAtLoad=true`，`--minimized`） |
| 主题检测 | XDG Desktop Portal `org.freedesktop.portal.Settings`（`org.freedesktop.appearance color-scheme`），通过 `SettingChanged` 实时切换；失败回退平台调色板 | 注册表 `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` 的 `AppsUseLightTheme`（0 深色 / 1 浅色）；缺失回退调色板 | `/usr/bin/defaults read -g AppleInterfaceStyle`（输出 `Dark` 为深色）；失败视为浅色/调色板 |
| 系统主题刷新 | 通过门户实时生效 | 重启应用（或将 ThemeMode 切到其他模式再切回「跟随系统」）后重新检测 | 重启应用（或将 ThemeMode 切到其他模式再切回「跟随系统」）后重新检测（不监听实时切换） |
| 界面字体 | `Noto Sans CJK SC`、`Noto Sans Mono CJK SC` | `Microsoft YaHei UI` / `Microsoft YaHei` / `Segoe UI`；`Consolas` / `Cascadia Mono` / `Courier New` | `PingFang SC` / `Hiragino Sans GB` / `Helvetica Neue`；`SF Mono` / `Menlo` / `Courier New` |
| 单实例 | 运行目录锁文件 + 本地套接字（`uid`） | 锁文件 + 命名管道 `ldm-<USERNAME>` | 运行目录锁文件 + 本地套接字（`uid`） |
| 代码签名 | 不适用 | 未签名（首次运行 SmartScreen 提示） | ad-hoc 签名、未公证（Gatekeeper，右键打开或 `xattr`） |
| 发布架构 | x86_64 | x64 | 仅 x86_64（Apple Silicon 需 Rosetta 2） |

说明：

- `--headless` 模式不弹出系统通知。
- 手动主题（浅色 / 深色）在所有平台始终可用；「跟随系统」只影响自动解析结果。
- Windows 与 macOS 由 CI（`windows-2022` / `macos-15-intel`）完成编译与打包；这两个平台的运行时行为基于 Qt 跨平台 API，可能需要真实机器反馈。
- Windows 与 macOS 不在本地运行自动化测试；共享下载引擎由 Linux 上的 C++/Python 测试验证。

## 与 Windows 原版的差异 / 限制

- 桌面端不做视频嗅探（检测由浏览器扩展的媒体面板完成；随附 Chrome 扩展提供自己的页面面板；`6:media` 直链按普通下载处理）
- 不支持直播 HLS（无 `#EXT-X-ENDLIST` 的播放列表按当前快照下载一次）、不支持 SAMPLE-AES / DRM 加密
- 不做 TS→MP4 转封装、不调用 ffmpeg；无 WebM→MKV 混流
- 不支持 NTLM / Kerberos 认证、PAC 自动代理
- 不读取 Windows 注册表作为配置（仅用于主题检测与开机自启）；扩展协议中未使用的 `3:` 字段被忽略
- 浏览器面板（`ShowPanel*`）只维护开关状态并广播，桌面端不绘制页面悬浮面板（随附 Chrome 扩展的内容脚本会渲染自己的页面面板）

## 测试

测试脚本与独立测试程序位于 `tests/`：

```bash
python3 tests/testserver.py --port 18080 &   # 本地测试 HTTP 服务器（Range/重定向/chunked/echo/HLS 等端点）
python3 tests/ws_client_test.py              # 模拟官方扩展的 WebSocket 协议测试（37 项）
python3 tests/hls_test.py                    # HLS 下载/解析/AES 解密/错误处理测试（34 项）
python3 tests/chrome_extension_e2e.py        # 真实无头 Chrome + 自研扩展端到端测试
python3 tests/chrome_e2e.py                  # 真实无头 Chrome + 官方 NDM 扩展端到端测试（需 artifacts/extension/ext_chrome）
node tests/extension_protocol_test.mjs       # Chrome 扩展协议/消息构造单元测试
```

> 注意：`ws_client_test.py` / `hls_test.py` 会启动独立的测试实例并占用 `127.0.0.1:10007`，
> 运行前请先关闭正在运行的 LDM，否则测试客户端会连到已运行的实例。Chrome E2E 测试需要 `/opt/google/chrome/chrome`，并会自行启动测试服务器与测试实例。

独立 C++ 测试程序（不依赖 GUI，编译命令见各文件头部注释）：

- `aes128_test.cpp`：FIPS-197 AES-128 单块向量、NIST SP 800-38A CBC 向量、PKCS#7 填充与非法输入用例
- `hash_utils_test.cpp`：期望校验值解析（MD5 / SHA-256）、`Content-MD5` / `Digest` / `Repr-Digest` 解析与单遍文件哈希
- `hash_verify_test.cpp`：下载完成校验流水线（服务器摘要、校验失败、重新下载、`VerifyHash` 开关、206 摘要忽略）
- `theme_test.cpp`：主题令牌、浅色/深色解析与无 GUI 场景下的字体辅助
- `tray_icon_test.cpp`：托盘图标各状态渲染
- `pause_resume_test.cpp`：普通下载暂停/继续核心逻辑（8 项）
- `hls_pause_test.cpp`：HLS 暂停/续传（续传跳过已完成分片）与完成后临时分片目录清理
- `task_json_test.cpp`：HLS 任务 JSON 持久化往返
- `autostart_test.cpp`：开机自启文件读写与设置项回显
- `notify_test.cpp`：任务添加信号 `taskAdded`（托盘通知触发路径）
- `migration_test.cpp`：旧版数据迁移（配置、任务、临时文件与开机自启；路径改写、不覆盖已有文件、幂等）

## 许可证

本项目以 [GPL-3.0](LICENSE) 协议开源。
