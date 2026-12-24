# 跨平台（deb / Windows / macOS）与 README 国际化设计

**日期：** 2026-12-24
**状态：** 已确认方案，待实现

## 目标与原因

neatdm-linux 目前只有 Linux 版（tar.gz + install.sh），README 只有中文。用户希望：
1. 新增标准 `.deb` 安装包（本地脚本生成）；
2. 支持 Windows 与 macOS：完整平台移植 + GitHub Actions 构建安装包；
3. README 国际化：英文主文档 + 中文文档；
4. 新平台安装包追加到现有 `v1.0.0` Release；
5. 新增自研 Chrome 扩展（完整版，含页面媒体嗅探面板），兼容现有 `ws://127.0.0.1:10007/download` 协议，中英双语，源码 + zip + 加载说明。

## 范围

**做：**
- 平台抽象：条件编译隔离 Linux 专属代码；Windows/macOS 的通知、开机自启、系统深浅色检测、单实例、字体回退。
- 自包含 AES-128-CBC 实现替换 OpenSSL `libcrypto`（HLS 解密），去掉外部加密库运行时依赖。
- 本地 `package_deb.sh` 生成标准 `.deb`（`ar` + `tar`，不依赖 `dpkg-deb`）。
- GitHub Actions 工作流：Linux 构建 deb，Windows 用 MSVC + Qt 5.15.2 产出绿色 zip 与 NSIS 安装程序，macOS 用 clang + Qt 5.15.2 产出 ad-hoc 签名 dmg；发布 job 上传到指定 Release。
- README：`README.md` 改为英文主文档，`README.zh-CN.md` 保留中文，两者顶部互链。
- 落地页 `docs/index.html` 安装区补充 deb / Windows / macOS 下载入口（保持中文页面）。
- Chrome 扩展（MV3，自研）：下载接管、右键菜单、弹窗连接状态、页面媒体嗅探面板；中英双语；本地 Chrome 无头 E2E 测试；zip 打包上传 Release。
- 本地完成 Linux 全部构建、测试、回归、deb 校验与 Chrome 扩展 E2E；Windows/macOS 以 CI 构建成功为准。

**不做：**
- 不做 Windows/macOS 代码签名与 Apple 公证（未签名，首次运行会有 SmartScreen/Gatekeeper 提示，README 说明绕过方法）。
- 不做 Windows/macOS 运行时自动化测试（CI 只编译与打包；核心逻辑复用现有 C++/Python 测试在 Linux 验证）。
- 不新增其他语言（日文/俄文等）。
- 不改动浏览器扩展协议与核心下载逻辑。
- 不发布到 Chrome Web Store（需要开发者账号与审核，仅提供源码/zip 与开发者模式加载说明）；不复制官方扩展代码，按 `notes/PROTOCOL.md` 自行实现。
- 扩展不做 POST 表单嗅探之外的复杂页面脚本注入拦截，不绕过 DRM。

## 约束

- Qt 5.15 / C++17 / qmake；Windows 固定 runner `windows-2022` 并使用 Qt 5.15.2 `win64_msvc2019_64`，macOS 固定 runner `macos-15-intel` 并使用 Qt 5.15.2 `clang_64`（x86_64；Apple Silicon 通过 Rosetta 2 运行，README 说明）。
- 注释与用户可见中文文案保持中文；推送 GitHub 不署名 Claude。
- Linux 构建零警告；现有 C++ 测试与 `ws_client_test.py`（37 项）、`hls_test.py`（34 项）回归全部通过。
- 所有平台应用名、配置键、数据路径沿用现有 `NeatDM` / `neatdm-linux`，不迁移已有用户数据。

## 方案选择

- **A（选定）平台抽象层 + 自包含 AES + GitHub Actions（MSVC / clang）**：去掉 OpenSSL 运行时依赖，Windows/macOS 无需打包 DLL/dylib；CI 简单可靠。
- B 保留 OpenSSL + CI 打包动态库：需 vcpkg/brew、复制 DLL、处理 dylib rpath，CI 更慢且依赖 OpenSSL 版本。
- C MSYS2/MinGW：环境重，产物一致性不如 MSVC 官方 Qt。

Windows 包形式：绿色 zip + NSIS 安装程序（用户选择“两者都要”）。macOS 包形式：dmg（ad-hoc 签名）。

## 详细设计

### 1. 构建配置（`src/neatdm-linux/neatdm-linux.pro`）

- `QT += core gui widgets network concurrent`；`unix:!macx: QT += dbus`。
- 删除 `LIBS += -lcrypto`。
- `win32: RC_ICONS = resources/neatdm.ico`。
- `macx: CONFIG += app_bundle`，`ICON = resources/neatdm.icns`，`QMAKE_INFO_PLIST = resources/Info.plist`（含 `CFBundleDisplayName=NeatDM`、`CFBundleIdentifier=com.neatdm.neatdm-linux`、`NSHighResolutionCapable=true`、`LSMinimumSystemVersion=10.13`、`CFBundleIconFile=neatdm.icns`）。
- macOS 仅产出 x86_64（Qt 5.15.2 官方二进制只有 x86_64），不构建 universal。
- `!msvc: QMAKE_CXXFLAGS += -Wall -Wextra`（MSVC 用 `/W3` 或默认，避免 `-Wall` 语法错误）。

### 2. 自包含 AES-128-CBC

- 新增 `src/core/aes128.h/.cpp`：
  - `bool aes128CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& input, QByteArray& output);`
  - 实现 AES-128 解密（FIPS-197：SubBytes/InvShiftRows/InvMixColumns/AddRoundKey 与密钥扩展）、CBC 链式解密、PKCS#7 去填充；key/iv 必须 16 字节、输入长度非 0 且为 16 的倍数、填充非法返回 false。
- `hlsrunner.cpp` 的 `HlsRunner::decryptFile` 改为流式调用 `aes128CbcDecrypt` 的底层接口（新增 `Aes128CbcDecryptor` 类或 `aes128CbcDecryptUpdate/Final` 函数以保持大文件分块流式处理，不整文件读入内存）。
- 移除 `#include <openssl/evp.h>`。
- 新增 `tests/aes128_test.cpp`：FIPS-197 AES-128 单块向量 + NIST SP 800-38A CBC 向量 + PKCS#7 填充/非法填充/非法长度用例。

### 3. 平台适配

- **通知（`src/core/notifier.cpp`）**：`#if defined(Q_OS_LINUX)` 保留 D-Bus 实现；其他平台直接 `return false`，由 `MainWindow` 现有逻辑回退到 `QSystemTrayIcon::showMessage`（Windows 气泡/Toast、macOS 通知中心）。
- **主题（`src/ui/theme.cpp`）**：
  - D-Bus 头文件、Portal 读取、`ThemePortalWatcher`、`ensurePortalWatcher`、`parseColorScheme` 全部用 `#if defined(Q_OS_LINUX)` 包裹；非 Linux 不编译 D-Bus 代码。
  - `resolveSystemDark()` 按平台分支：
    - Linux：现有 Portal → 平台调色板回退。
    - Windows：读取注册表 `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` 的 `AppsUseLightTheme`（0 深色、1 浅色，缺失回退调色板）。
    - macOS：`QProcess` 执行 `/usr/bin/defaults read -g AppleInterfaceStyle`（输出 `Dark` 为深色；失败视为浅色；进程无法启动时回退调色板）。
  - 字体：新增 `QString uiFontFamily()`、`QString monoFontFamily()`（放在 `Theme` 命名空间）：若当前没有 `QGuiApplication`（如 `theme_test` 使用 `QCoreApplication`），直接返回首选字面族名，不构造 `QFontDatabase`（避免 Qt5 崩溃）；否则按平台优先选择本机已安装字体族：
    - Linux：`Noto Sans CJK SC` / `Noto Sans Mono CJK SC`。
    - Windows：`Microsoft YaHei UI`、`Microsoft YaHei`、`Segoe UI` / `Consolas`、`Cascadia Mono`、`Courier New`。
    - macOS：`PingFang SC`、`Hiragino Sans GB`、`Helvetica Neue` / `SF Mono`、`Menlo`、`Courier New`。
    - 用 `QFontDatabase::families()` 选择第一个存在的，否则 `QFontDatabase::systemFont(QFontDatabase::GeneralFont/FixedFont).family()`。
  - QSS 模板中 `"Noto Sans CJK SC"` / `"Noto Sans Mono CJK SC"` 改为 `@uiFont@` / `@monoFont@` 占位并在 `styleSheet()` 替换；`apply()` 的 `app.setFont` 与 `mainwindow.cpp` 的 `uiFont()`/`monoFont()` 使用上述函数。
- **开机自启（`src/core/autostart.cpp`）**：
  - Linux：现有 `~/.config/autostart/neatdm-linux.desktop`。
  - Windows：`QSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat)` 值 `NeatDM`，数据 `"<exePath>" --minimized`；启用写入，禁用 `remove("NeatDM")`；`isAutostartEnabled` 判断该值存在。
  - macOS：`~/Library/LaunchAgents/com.neatdm.neatdm-linux.plist`，内容为 LaunchAgent plist（`Label`、`ProgramArguments` 为 exePath 与 `--minimized`、`RunAtLoad=true`）；`isAutostartEnabled` 判断文件存在；禁用删除文件。
- **单实例（`src/main.cpp`）**：
  - `#if defined(Q_OS_UNIX)` 才包含 `<unistd.h>` 并用 `getuid()`；Windows 用 `qEnvironmentVariable("USERNAME")`（空则 `"user"`）生成实例名 `neatdm-linux-<user>`。
  - 锁文件路径：`lockDir + "/" + instanceName + ".lock"`（`lockDir` 为空用 `QDir::tempPath()`，已有逻辑）。
  - 本地套接字：Windows 直接使用 `instanceName`（命名管道）；其他平台使用 `lockDir + "/" + instanceName + ".sock"`。
  - `QGuiApplication::setDesktopFileName` 仅 Linux 调用。
- **Linux Qt 插件路径（本地构建 deb 兼容 Debian/Ubuntu）**：在 `QApplication` 构造前，若存在则 `QCoreApplication::addLibraryPath` 依次加入 `/usr/lib/x86_64-linux-gnu/qt5/plugins`、`/usr/lib/aarch64-linux-gnu/qt5/plugins`、`/usr/lib/qt5/plugins`（本机自带路径仍优先/有效），使在 Arch 等发行版用 `package_deb.sh` 构建的包能在 Debian/Ubuntu 找到平台插件。
- **其他**：检查 `mainwindow.cpp`/`downloadmanager.cpp` 中无其他 POSIX 依赖（当前仅 `main.cpp` 使用 `getuid`/`unistd.h`）；`QStandardPaths` 负责各平台配置/数据/缓存路径。

### 4. 图标资源

- 统一使用 N+箭头图标：先把 `resources/neatdm-linux.svg` 更新为与 `docs/assets/icon.svg` 一致的 N+箭头图形（Linux 桌面图标、deb 图标、托盘/落地页保持一致）；用 `rsvg-convert` 从该 SVG 渲染 16/24/32/48/64/128/256 像素 PNG，脚本生成：
  - `resources/neatdm.ico`（Windows 可执行文件图标，多尺寸）。
  - `resources/neatdm.icns`（macOS 应用图标，含 16/32/128/256/512/1024 及 @2x）。
- 生成脚本放 `resources/make_icons.py`（仅用 Python 标准库打包 ico/icns，PNG 由 `rsvg-convert` 生成），生成物提交入库，CI 不依赖 rsvg。

### 5. 打包

#### 5.1 本地 deb：`src/neatdm-linux/package_deb.sh`

- `VERSION="${VERSION:-1.0.0}"`，`ARCH="${ARCH:-amd64}"`，输出 `dist/neatdm-linux_${VERSION}_${ARCH}.deb` 与 `.sha256`。
- 目标发行版：Debian 12+ / Ubuntu 22.04+（x86_64）；脚本在本地（Arch）与 CI `ubuntu-22.04` 均可运行，**发布的 v1.0.0 deb 由 CI `ubuntu-22.04` 运行同一脚本产出**（原生 Debian 路径与 glibc），本地构建用于验证与兜底（已通过插件路径修复兼容）。
- 构建（若未构建则 `qmake && make -j`）；临时目录暂存：
  - `usr/bin/neatdm-linux`
  - `usr/share/applications/neatdm-linux.desktop`（`Exec=neatdm-linux`、`Icon=neatdm-linux`、`StartupWMClass=neatdm-linux`、`Categories=Network;FileTransfer;`）
  - `usr/share/icons/hicolor/scalable/apps/neatdm-linux.svg`
  - `DEBIAN/control`：
    - `Package: neatdm-linux`、`Version`、`Section: net`、`Priority: optional`、`Architecture`、`Maintainer: RabbitAn <97924725+RabbitAn@users.noreply.github.com>`、`Homepage: https://github.com/RabbitAn/neatdm-linux`
    - `Depends: libc6 (>= 2.35), libstdc++6 (>= 10), libgcc-s1, libqt5core5a (>= 5.15) | libqt5core5t64 (>= 5.15), libqt5gui5 (>= 5.15) | libqt5gui5t64 (>= 5.15), libqt5widgets5 (>= 5.15) | libqt5widgets5t64 (>= 5.15), libqt5network5 (>= 5.15) | libqt5network5t64 (>= 5.15), libqt5dbus5 (>= 5.15) | libqt5dbus5t64 (>= 5.15), libqt5concurrent5 (>= 5.15) | libqt5concurrent5t64 (>= 5.15), libqt5svg5 (>= 5.15)`
    - `Recommends: fonts-noto-cjk`（中文界面字体）
    - `Installed-Size`（du -sk）、`Description: Neat Download Manager for Linux` + 简介。
  - `DEBIAN/postinst`、`DEBIAN/postrm`：`#!/bin/sh`，调用 `update-desktop-database -q /usr/share/applications || true` 与 `gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true`。
- 用 `tar --owner=0 --group=0 --numeric-owner -czf control.tar.gz -C stage/DEBIAN .` 与 `data.tar.gz -C stage ./usr`；`debian-binary` 写入 `2.0\n`；`ar rc` 按 `debian-binary control.tar.gz data.tar.gz` 顺序打包（不依赖 `dpkg-deb`）。
- 本地校验：`ar t` 成员顺序正确、`tar -tzf` 文件列表正确、解压后二进制 `--version` 可运行（若本机 Qt 可用）。

#### 5.2 Windows（CI）

- 工作流 `.github/workflows/release.yml`（见 5.4）中 `build-windows`：
  - `windows-latest`，`ilammy/msvc-dev-cmd@v1`（arch x64），`pip install aqtinstall`，`aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 -O C:\Qt`。
  - `qmake .. && nmake`（或 `jom`），生成 `build\release\neatdm-linux.exe`。
  - `windeployqt --release --compiler-runtime --no-translations --dir stage neatdm-linux.exe`；确认 `platforms\qwindows.dll`、`imageformats\qsvg.dll`、`Qt5Svg.dll`、`styles\qwindowsvistastyle.dll` 存在，缺失则显式复制。
  - 绿色包：`stage` 目录（含 `README.txt`）压缩为 `neatdm-linux-1.0.0-windows-x64.zip`。
  - NSIS：`choco install nsis -y --no-progress`，`makensis packaging/windows/neatdm.nsi` 生成 `neatdm-linux-1.0.0-windows-x64-setup.exe`。NSIS 脚本：
    - `RequestExecutionLevel user`，`InstallDir "$LOCALAPPDATA\Programs\NeatDM"`，安装 `stage\*`，创建开始菜单与桌面快捷方式，写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM` 卸载项，生成 `Uninstall.exe`；卸载删除安装目录、快捷方式与开机自启注册表值 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\NeatDM`（保留用户配置 `%APPDATA%\NeatDM` 与下载数据）。
  - 两个产物各生成 `.sha256`。

#### 5.3 macOS（CI）

- `build-macos`：`macos-15-intel`（x86_64），`pip install aqtinstall`，`aqt install-qt mac desktop 5.15.2 clang_64 -O $HOME/Qt`。
- `qmake .. && make -j`，生成 `build/neatdm-linux.app`。
- `macdeployqt build/neatdm-linux.app -dmg`，`codesign --force --deep --sign - build/neatdm-linux.app`（ad-hoc 签名，需在打包前完成；如 macdeployqt 之后再签一次），产物重命名 `neatdm-linux-1.0.0-macos-x86_64.dmg`，生成 `.sha256`。
- 说明：未公证，首次打开需右键 → 打开，或 `xattr -dr com.apple.quarantine /Applications/neatdm-linux.app`。
- 卸载说明写入 README：删除 `/Applications/neatdm-linux.app`，并删除 `~/Library/LaunchAgents/com.neatdm.neatdm-linux.plist`（如启用过开机自启）以及 `~/Library/Application Support/NeatDM`、`~/Library/Preferences/NeatDM` 等数据目录（可选）。

#### 5.4 工作流 `.github/workflows/release.yml`

- 触发：`push: tags: ['v*']`；`workflow_dispatch` 带 `tag` 输入（默认 `v1.0.0`，用于向已存在 Release 追加资产）。
- `build-extension`（ubuntu-22.04）：运行扩展打包脚本生成 zip + sha256 并上传 artifact。
- `permissions: contents: write`。
- `build-linux`（ubuntu-22.04）：安装 `qtbase5-dev libqt5svg5-dev g++ make`，`qmake && make -j`，运行 `package_deb.sh` 与 `package.sh`，上传 artifact（deb、tar.gz 及各自 sha256）。
- `build-windows`、`build-macos` 如上，上传各自 artifact。
- `publish`（needs 四个构建 job：linux、windows、macos、extension）：下载全部 artifact 到 `dist/`；`TAG` 取 tag 推送的 `github.ref_name` 或 `inputs.tag`；`gh release view "$TAG" || gh release create "$TAG" --title "NeatDM $TAG" --notes "..."`；`gh release upload "$TAG" dist/* --clobber`。使用 `GH_TOKEN: ${{ secrets.GITHUB_TOKEN }}`、`GH_REPO: ${{ github.repository }}`。

#### 5.5 追加到 v1.0.0

- 代码合并推送后，将 `v1.0.0` tag 移动到最终 master 提交（`git tag -f v1.0.0 && git push -f origin v1.0.0`），因为 v1.0.0 刚发布且需与跨平台源码一致。
- 更新 v1.0.0 Release 标题为 `NeatDM v1.0.0`，说明补充 deb、Windows、macOS 安装方式（`gh release edit v1.0.0`）。
- 触发工作流 `workflow_dispatch tag=v1.0.0`，由 CI 产出并上传全部资产：Linux tar.gz、Linux deb、Windows zip、Windows setup.exe、macOS dmg、Chrome 扩展 zip 及各自 `.sha256`（`--clobber` 覆盖旧 tar.gz）。本地 `package_deb.sh` 的产物用于验证，如 CI 不可用则手动上传兜底。

### 6. README 国际化

- `README.md`：英文主文档（语言切换 `English | [简体中文](README.zh-CN.md)`），内容覆盖：功能、各平台安装（Linux tar.gz/deb、Windows zip/NSIS、macOS dmg）、构建、运行、路径、打包、平台功能差异、测试、许可证。
- `README.zh-CN.md`：中文文档，内容与英文对应并更新新平台说明；顶部 `[English](README.md) | 简体中文`。
- `docs/index.html`：安装区卡片补充 `.deb`、Windows zip/安装程序、macOS dmg、Chrome 扩展 zip 的下载链接（指向 `releases/latest` 或 `releases/tag/v1.0.0`）；主按钮文案调整为通用下载；Chrome 扩展卡片给出 `chrome://extensions` 加载步骤。

### 7. 测试与验证

- 新增 `tests/aes128_test.cpp`（编译：`g++ -std=c++17 -fPIC tests/aes128_test.cpp src/neatdm-linux/src/core/aes128.cpp $(pkg-config --cflags --libs Qt5Core)` 或参照现有测试写法），全部通过。
- 现有 C++ 测试：`tray_icon_test`、`theme_test`、`hash_utils_test`、`hash_verify_test`、`pause_resume_test`、`task_json_test`、`hls_pause_test`、`autostart_test`、`notify_test` 全部通过（注意 `theme_test` 在 Linux 仍链接 Qt5DBus）。
- 回归：`ws_client_test.py` 37 项、`hls_test.py` 34 项（先关运行中的正式程序、重启 testserver、结束后重启正式程序并清理 `tests/tmp`、`__pycache__`）。
- `package_deb.sh` 生成 deb，检查 `ar t`、`tar -tzf`、解压运行 `--version`。
- 推送后通过 `gh run watch` 等待 Windows/macOS/Linux/扩展 CI 全部成功；下载 CI 产物核对文件名与大小。
- Chrome 扩展本地 E2E：`python3 tests/chrome_extension_e2e.py` 全部通过（需要 `/opt/google/chrome/chrome`）。
- 本地 `./install.sh` 重新安装并重启正式程序。

### 8. Chrome 扩展（`extension/chrome/`）

- **形态**：Manifest V3 自研扩展，版本 `1.0.0`，中英双语（`_locales/en`、`_locales/zh_CN`，`default_locale: en`，清单名称/描述/菜单/弹窗文案用 `__MSG_*__` / `chrome.i18n.getMessage`）。图标由 N+箭头 SVG 生成 16/48/128 PNG。
- **权限**：`webRequest`、`webNavigation`、`cookies`、`contextMenus`、`storage`、`downloads`、`tabs`（仅用于向内容脚本推送媒体候选与面板开关）；`host_permissions: ["<all_urls>"]`；`action.default_popup`；`background.service_worker`；内容脚本 `content.js` 匹配 `http://*/*`、`https://*/*`，`all_frames: true`，`run_at: document_start`。
- **后台（`bg.js`）**：
  - WebSocket 连接 `ws://127.0.0.1:10007/download`，子协议 `neatextension.v1`；断线后 1s 起指数退避至 5s 重连；忽略 `WinVersion*`；处理 `waiting` / `nowaiting`、`ShowPanelChrome=1|0`，状态广播给内容脚本与弹窗；`chrome.action.setBadgeText` 显示连接状态。
  - 消息构造严格按 `notes/PROTOCOL.md` 2.3 字段顺序：`1:GET/POST`、`2:url`、`6:normal|media|hls`、`4:标题/描述`、`Origin:`、`Referer:`（页面 URL 去 #hash）、`5:页面 URL`、`Cookie:`（`chrome.cookies.getAll` 拼接）、`User-Agent:`、`Content-Type:`、`Content-Disposition:`、`9:描述`、`X-*:`；`waiting` 状态时 GET 末尾追加 `8:<Content-Type>` 与 `7:<Content-Length>`（已知时）；POST 追加 `Content-Type:`、`7:`、`8:`，带请求体时末尾 `__0NeatPostData9__:<body>`，无请求体时 `Content-Length: 0`；消息长度超过 118784 字节时放弃并回退浏览器下载。
  - **下载接管**：`chrome.downloads.onCreated` 收到 http/https 下载且弹窗开关「接管浏览器下载」开启、WebSocket 已连接时：构造消息并 `ws.send` 成功后 `chrome.downloads.cancel(id)` + `chrome.downloads.erase({id})`；未连接/发送失败不取消，回退 Chrome 原生下载。排除 `blob:`、`data:`、非 http(s) 与用户关闭接管的场景。通过 `webRequest.onBeforeRequest`（extraInfoSpec `requestBody`）记录同 URL 的 POST 方法/请求体/Content-Type；通过 `webRequest.onBeforeSendHeaders` 记录 `Referer`/`Origin`/`User-Agent`/`Cookie`/`X-*`；`chrome.downloads.search` 取 `finalUrl`、`filename`、`mime`、`totalBytes`、`referrer`。
  - **右键菜单**：`contextMenus` 创建「使用 NeatDM 下载」（link/image/video/audio/page）与「使用 NeatDM 下载媒体」（video/audio/link）；`.m3u8` 链接用 `6:hls`，其余普通链接 `6:normal`，video/audio 用 `6:media` + `9:媒体描述`。
  - **媒体嗅探**：`webRequest.onHeadersReceived` / `onCompleted` 观察 `media`、`xmlhttprequest`、`other` 类型响应，Content-Type 为 `video/*`、`audio/*`、`application/vnd.apple.mpegurl`、`application/x-mpegurl`、`application/dash+xml` 或 URL 以 `.m3u8/.mp4/.webm/.mkv/.mp3/.m4a/.flv/.ts` 结尾时，记录候选（URL、类型、大小、标题）到内存 map（按 tabId，最多保留 50 条，去重）；通过 `chrome.tabs.sendMessage` 推送给内容脚本。候选来源同时包括内容脚本上报的 `<video>/<audio>/<source>` 的 `currentSrc/src` 与 `performance` 资源条目。
  - 内存状态（连接状态、waiting、ShowPanelChrome、候选列表）在 service worker 休眠重启后可通过 `chrome.storage.session`（或 local）恢复；`ShowPanelChrome` 默认 true，由桌面端设置推送更新。
- **内容脚本（`content.js` + 注入样式）**：
  - 在 `document_start` 注入，使用 Shadow DOM 隔离页面样式；监听 background 的媒体候选与面板开关消息，页面 DOM 变化（MutationObserver）与 `performance.getEntriesByType('resource')` 补充候选。
  - 面板：固定在页面右下角（可拖动/关闭，关闭状态存 `chrome.storage.local`），显示 NeatDM 图标、标题、候选列表（文件名/类型/大小/来源），点击条目向 background 发送下载请求（`.m3u8` → `6:hls`，音视频 → `6:media`，其余 `6:normal`，带页面标题/URL/描述），显示发送成功/失败提示；`ShowPanelChrome=0` 或无可下载候选时不显示。面板文案中英双语。
- **弹窗（`popup.html` / `popup.js` / `popup.css`）**：显示桌面程序连接状态（已连接 / 未连接，等待 `waiting` 状态）、版本号、「接管浏览器下载」开关（`chrome.storage.sync`，默认开）、当前标签页媒体候选数量、简短使用说明；中英双语；每 500ms 或收到消息时刷新状态。
- **打包与发布**：`src/neatdm-linux/package_extension.sh`（或 `extension/package_extension.sh`）将 `extension/chrome/` 打包为 `dist/neatdm-chrome-extension-1.0.0.zip`（zip 根目录直接为 `manifest.json` 等文件，便于解压后“加载已解压的扩展程序”）与 `.sha256`；CI `build-extension` job（ubuntu-22.04，仅需 zip/python）执行并上传 artifact；`publish` job 一并上传到 Release。
- **测试**：新增 `tests/chrome_extension_e2e.py`（复用 `tests/chrome_e2e.py` 的 CDP/无头 Chrome 模式，`EXT` 指向 `extension/chrome`）：验证扩展加载、WebSocket 连接、普通下载被接管并取消（文件落到下载目录且哈希一致、Cookie/Referer 透传）、右键/媒体面板逻辑（通过 CDP 触发页面媒体资源后面板出现并点击发送 HLS 任务）、弹窗状态。先关闭运行中的正式程序并启动 testserver，结束后清理 `tests/tmp` 与 Chrome 临时配置。
- **文档**：README（英/中）增加 Chrome 扩展章节：功能、安装（Chrome 地址栏 `chrome://extensions` → 打开开发者模式 → 加载已解压的扩展程序 → 选择 `extension/chrome` 或解压后的 release zip 目录）、权限说明、与桌面程序配合方式、故障排查（未连接时回退浏览器下载）。

## 风险与已知限制

- Windows/macOS 本机无法运行验证；CI 仅证明编译与打包成功。平台行为（托盘、通知、自启、深浅色检测）基于 Qt 跨平台 API，需用户在真实机器上反馈。
- Windows 未签名 exe 会触发 SmartScreen；macOS 未公证 app 首次打开需右键打开。
- macOS `defaults` 检测深浅色不监听系统实时切换；切换后重新打开设置或重启应用生效（手动模式始终可用）。
- Windows/macOS 的“跟随系统”在检测失败时回退为平台调色板（通常浅色）。
- 自包含 AES 实现需通过标准测试向量与现有 HLS AES 测试验证。
