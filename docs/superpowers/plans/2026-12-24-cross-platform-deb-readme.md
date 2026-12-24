# 跨平台（deb / Windows / macOS）、Chrome 扩展与 README 国际化实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 neatdm-linux 支持标准 deb 安装包、Windows 与 macOS 构建与安装包、自研 Chrome 扩展，并提供英文/中文 README。

**Architecture:** 通过条件编译把 Linux 专属能力（D-Bus 通知、XDG Portal 主题、XDG autostart、getuid 单实例）抽象为平台分支；用自包含 AES-128-CBC 替换 OpenSSL；用 `package_deb.sh` 本地/CI 生成 deb；GitHub Actions 在 ubuntu-22.04 / windows-2022 / macos-15-intel 构建全部产物并上传 Release；`extension/chrome/` 为 MV3 Chrome 扩展（下载接管 + 右键 + 弹窗 + 媒体嗅探面板）；README 改为英文主文档 + 中文文档。

**Tech Stack:** Qt 5.15 / C++17 / qmake；GitHub Actions；NSIS；Chrome Extension Manifest V3（原生 JS）；Python 3 标准库（打包/测试）；bash。

**Spec:** `docs/superpowers/specs/2026-12-24-cross-platform-deb-readme-design.md`

## Global Constraints

- 版本号 `1.0.0`；应用名/组织名保持 `neatdm-linux` / `NeatDM`；配置与数据路径沿用 `QStandardPaths`（不迁移旧数据）。
- Windows 固定 `windows-2022` + Qt 5.15.2 `win64_msvc2019_64`；macOS 固定 `macos-15-intel` + Qt 5.15.2 `clang_64`（仅 x86_64）。
- Linux 构建零警告；注释与中文文案保持中文；推送 GitHub 不署名 Claude。
- 新增 C++ 测试全部通过；`ws_client_test.py`（37 项）、`hls_test.py`（34 项）、`chrome_extension_e2e.py` 全部通过。
- 所有平台功能不改变现有下载引擎与浏览器扩展协议；扩展消息严格遵循 `notes/PROTOCOL.md` 2.3 字段顺序，单条消息上限 118784 字节。
- 不改动官方扩展 `artifacts/extension/` 与 `notes/` 内容；扩展代码全部自研。
- 临时文件在任务完成后清理（`tests/tmp`、`__pycache__`、Chrome 临时 profile、构建中间产物不入库）。

## Review Focus

1. AES 解密收到空输入、非 16 字节对齐、非法 PKCS#7 填充时返回失败且不输出损坏数据 —— Task 1 `aes128_test.cpp` 覆盖。
2. 无 `QGuiApplication` 时调用 `Theme::styleSheet()` / `uiFontFamily()` / `monoFontFamily()` 不能崩溃 —— Task 2 `theme_test.cpp` 覆盖。
3. Chrome 扩展在桌面程序未连接/断开时不能取消浏览器下载（必须回退 Chrome 原生下载） —— Task 5 协议/状态逻辑测试 + Task 6 E2E 未连接场景检查。
4. 扩展消息超过 118784 字节、`blob:`/`data:` 或非 http(s) URL 不得发送/接管 —— Task 5 `extension_protocol_test.mjs` 覆盖。
5. deb 包缺少 Qt SVG 插件依赖或文件布局错误会导致安装后无法显示界面/图标 —— Task 3 检查 `control` 依赖与 `ar`/`tar` 文件列表。

---

### Task 1: 自包含 AES-128-CBC 并移除 OpenSSL

**Files:**
- Create: `src/neatdm-linux/src/core/aes128.h`, `src/neatdm-linux/src/core/aes128.cpp`, `tests/aes128_test.cpp`
- Modify: `src/neatdm-linux/src/core/hlsrunner.cpp`（`decryptFile`，约 776-823 行）, `src/neatdm-linux/neatdm-linux.pro`（移除 `LIBS += -lcrypto`）

**Interfaces:**
- Produces:
  - `bool aes128DecryptBlock(const QByteArray& key, const unsigned char in[16], unsigned char out[16]);`
  - `class Aes128CbcDecryptor { public: bool init(const QByteArray& key, const QByteArray& iv); bool update(const QByteArray& input, QByteArray& output); bool finalize(QByteArray& output); };`
  - `bool aes128CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& input, QByteArray& output);`
- Consumes: 无。

- [ ] **Step 1: 写失败测试** `tests/aes128_test.cpp`（`QCoreApplication`，`check(name, cond)` 风格同 `hash_utils_test.cpp`）：
  - FIPS-197 单块：key `2b7e151628aed2a6abf7158809cf4f3c`，in `3243f6a8885a308d313198a2e0370734`，out `3925841d02dc09fbdc118597196a0b32`（`aes128DecryptBlock`）。
  - CBC+PKCS#7 单块：key `2b7e151628aed2a6abf7158809cf4f3c`，iv `000102030405060708090a0b0c0d0e0f`，密文 `dc7986aece9ecad2e2d7e1f7fce46db7` → 明文 `hello neatdm\n`。
  - CBC+PKCS#7 多块：同 key/iv，密文 `64768548007aef9f3d258e5c34cdc21b7dde6db3114cbee337aea80040411af9` → 明文 `0123456789abcdefghij`。
  - 流式分块：将多块密文按 5 字节切片依次 `update`，最后 `finalize`，输出等于明文。
  - 非法输入：key 15 字节、iv 15 字节、空密文、15 字节密文、key/iv/密文均为 16 字节 0（非法填充）均返回 false 且输出为空。
- [ ] **Step 2: 运行测试确认失败**：`mkdir -p tests/tmp && g++ -std=c++17 -fPIC -Wall -Wextra -I src/neatdm-linux/src $(pkg-config --cflags Qt5Core) tests/aes128_test.cpp src/neatdm-linux/src/core/aes128.cpp $(pkg-config --libs Qt5Core) -o tests/tmp/aes128_test` 失败（文件不存在）。
- [ ] **Step 3: 实现** `aes128.cpp`：AES-128 解密（密钥扩展、InvSubBytes/InvShiftRows/InvMixColumns/AddRoundKey）、CBC 链式解密、PKCS#7 去填充；`update` 缓存不足 16 字节的尾部并保留最后一个完整块到 `finalize` 处理填充；`finalize` 校验填充字节 1..16 且全部相等；失败时清空输出。
- [ ] **Step 4: 替换 `hlsrunner.cpp`**：删除 `#include <openssl/evp.h>`；`decryptFile` 使用 `Aes128CbcDecryptor`，按 `kMergeBufferSize` 读取、`m_abort.load()` 检查、`update` 写输出、结束时 `finalize` 写输出；任何失败返回 false。
- [ ] **Step 5: 移除 OpenSSL 依赖**：`.pro` 删除 `LIBS += -lcrypto`。
- [ ] **Step 6: 验证**：`aes128_test` 全部 PASS；`cd src/neatdm-linux/build && qmake ../neatdm-linux.pro && make -j4` 零警告（`hls_test.py` 端到端回归在 Task 8 由控制器执行）。
- [ ] **Step 7: Commit** `feat: add self-contained AES-128-CBC and drop OpenSSL`

### Task 2: 平台适配层（条件编译）

**Files:**
- Modify: `src/neatdm-linux/neatdm-linux.pro`, `src/neatdm-linux/src/core/notifier.cpp`, `src/neatdm-linux/src/core/autostart.cpp`（及 `autostart.h` 注释）, `src/neatdm-linux/src/ui/theme.h`, `src/neatdm-linux/src/ui/theme.cpp`, `src/neatdm-linux/src/ui/mainwindow.cpp`（`uiFont`/`monoFont`）, `src/neatdm-linux/src/main.cpp`
- Create: `src/neatdm-linux/resources/Info.plist`
- Test: `tests/theme_test.cpp`（追加检查）

**Interfaces:**
- Produces: `QString Theme::uiFontFamily();`、`QString Theme::monoFontFamily();`；`autostartFilePath()`/`isAutostartEnabled()`/`setAutostartEnabled(bool, const QString&)` 按平台实现；`Notifier::notify` 非 Linux 返回 false。
- Consumes: 现有 `Theme`、`Settings`、`MainWindow`。

- [ ] **Step 1: 更新测试** `tests/theme_test.cpp` 末尾追加（仍在 `QCoreApplication` 下，不构造 `QGuiApplication`）：
  ```cpp
  check("uiFontFamily 非空", !Theme::uiFontFamily().isEmpty());
  check("monoFontFamily 非空", !Theme::monoFontFamily().isEmpty());
  ```
- [ ] **Step 2: 实现主题平台分支** `theme.cpp`：
  - D-Bus 头文件、`kPortal*` 常量、`parseColorScheme`、`readPortalColorScheme`、`ThemePortalWatcher`、`ensurePortalWatcher`、`handlePortalSettingChanged` 用 `#if defined(Q_OS_LINUX)` 包裹；`#include "theme.moc"` 同样仅在 Linux 编译（`Q_OBJECT` 仅 Linux 存在）。
  - `resolveSystemDark()`：Linux 走现有 Portal → 调色板回退；`Q_OS_WIN` 读取 `QSettings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", QSettings::NativeFormat).value("AppsUseLightTheme")`（存在且为 0 → 深色，存在且为 1 → 浅色，否则回退 `platformPaletteDark()`）；`Q_OS_MACOS` 用 `QProcess` 执行 `/usr/bin/defaults read -g AppleInterfaceStyle`（500ms 超时；输出含 `Dark` → 深色，正常退出无 Dark → 浅色，启动失败/超时 → 回退 `platformPaletteDark()`）。
  - `uiFontFamily()`/`monoFontFamily()`：无 `QGuiApplication`（`qobject_cast<QGuiApplication*>(QCoreApplication::instance())` 为空）时直接返回平台首选字面名（Linux `Noto Sans CJK SC`/`Noto Sans Mono CJK SC`；Windows `Microsoft YaHei UI`/`Consolas`；macOS `PingFang SC`/`SF Mono`）；否则用 `QFontDatabase::families()` 按平台候选列表取第一个存在者，都不存在时用 `QFontDatabase::systemFont(GeneralFont/FixedFont).family()`。
  - QSS 模板中 `"Noto Sans CJK SC"` → `@uiFont@`，`"Noto Sans Mono CJK SC"` → `@monoFont@`，在 `styleSheet()` 替换；`apply()` 的 `app.setFont` 使用 `uiFontFamily()`。
- [ ] **Step 3: 字体调用方** `mainwindow.cpp` 的 `uiFont()`/`monoFont()` 改为 `QFont f(Theme::uiFontFamily());` / `QFont f(Theme::monoFontFamily());`。
- [ ] **Step 4: 通知** `notifier.cpp`：整个 `notify` 函数体用 `#if defined(Q_OS_LINUX)` 包裹，非 Linux `return false;`。
- [ ] **Step 5: 开机自启** `autostart.cpp`：
  - Linux 保持现有 XDG `.desktop` 实现。
  - Windows：`QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat)`；`autostartFilePath()` 返回 `Run\\NeatDM`；`isAutostartEnabled()` 为 `reg.contains("NeatDM")`；`setAutostartEnabled(true, exe)` 写 `QStringLiteral("\"%1\" --minimized").arg(exe)`，false 时 `reg.remove("NeatDM")`。
  - macOS：`autostartFilePath()` 返回 `QDir::homePath() + "/Library/LaunchAgents/com.neatdm.neatdm-linux.plist"`；`isAutostartEnabled()` 判断文件存在；true 写入 LaunchAgent plist（`Label` `com.neatdm.neatdm-linux`、`ProgramArguments` 含 exe 与 `--minimized`、`RunAtLoad` true），false 删除文件。
- [ ] **Step 6: 单实例与插件路径** `main.cpp`：
  - `#if defined(Q_OS_UNIX)` 包含 `<unistd.h>` 并用 `getuid()` 生成 `neatdm-linux-<uid>`；`Q_OS_WIN` 用 `qEnvironmentVariable("USERNAME")`（空则 `user`）生成 `neatdm-linux-<user>`。
  - 锁文件路径 `lockDir + "/" + instanceName + ".lock"`；套接字：`Q_OS_WIN` 用 `instanceName`，其他平台用 `lockDir + "/" + instanceName + ".sock"`。
  - `QGuiApplication::setDesktopFileName` 仅 `Q_OS_LINUX` 调用。
  - `QApplication` 构造前，若目录存在则 `QCoreApplication::addLibraryPath` 加入 `/usr/lib/x86_64-linux-gnu/qt5/plugins`、`/usr/lib/aarch64-linux-gnu/qt5/plugins`、`/usr/lib/qt5/plugins`（仅 Linux）。
- [ ] **Step 7: 构建配置与 plist**：
  - `.pro`：`QT += core gui widgets network concurrent`；`unix:!macx: QT += dbus`；`!msvc: QMAKE_CXXFLAGS += -Wall -Wextra`；`win32: RC_ICONS = resources/neatdm.ico`；`macx { CONFIG += app_bundle; ICON = resources/neatdm.icns; QMAKE_INFO_PLIST = resources/Info.plist }`。
  - `resources/Info.plist`：`CFBundleExecutable neatdm-linux`、`CFBundleIdentifier com.neatdm.neatdm-linux`、`CFBundleName NeatDM`、`CFBundleDisplayName NeatDM`、`CFBundleIconFile neatdm.icns`、`CFBundleShortVersionString 1.0.0`、`CFBundleVersion 1.0.0`、`NSHighResolutionCapable true`、`LSMinimumSystemVersion 10.13`、`NSPrincipalClass NSApplication`。
- [ ] **Step 8: 验证**：重新 `qmake && make -j4` 零警告；按 `theme_test.cpp` 头部命令（Linux 需 `moc` + Qt5DBus）编译运行 `theme_test` 全部 PASS；`tray_icon_test`、`hash_utils_test`、`hash_verify_test` 通过；`autostart_test` 编译运行通过（Linux 行为不变）。
- [ ] **Step 9: Commit** `feat: add platform abstraction for Windows and macOS`

### Task 3: 图标资源与 Linux deb 打包

**Files:**
- Modify: `src/neatdm-linux/resources/neatdm-linux.svg`（N+箭头图形，路径与 `docs/assets/icon.svg` 一致，加 `width="64" height="64"`）
- Create: `src/neatdm-linux/resources/make_icons.py`, `src/neatdm-linux/resources/neatdm.ico`, `src/neatdm-linux/resources/neatdm.icns`, `src/neatdm-linux/package_deb.sh`
- Test: 运行 `package_deb.sh` 并校验产物

**Interfaces:**
- Produces: `resources/neatdm.ico`（16/24/32/48/64/128/256 PNG 条目）、`resources/neatdm.icns`（icp4 16、icp5 32、icp6 64、ic07 128、ic08 256、ic09 512、ic10 1024）、`dist/neatdm-linux_1.0.0_amd64.deb` + `.sha256`。
- Consumes: 现有 `build/neatdm-linux`、`resources/neatdm-linux.svg`。

- [ ] **Step 1: 更新 SVG 与生成图标**：用 `docs/assets/icon.svg` 的 N+箭头路径替换 `resources/neatdm-linux.svg` 图形；`make_icons.py` 用 `rsvg-convert -w <size> -h <size>` 生成 PNG 并仅用 Python 标准库写入 ICO（PNG 压缩条目）与 ICNS（`icns` 头 + 各类型 PNG 块）；运行生成两个二进制文件并确认 `file resources/neatdm.ico resources/neatdm.icns` 识别正确。
- [ ] **Step 2: 写 `package_deb.sh`**（`chmod +x`）：按设计 5.1 实现——`VERSION`/`ARCH` 可覆盖，临时目录暂存 `usr/bin/neatdm-linux`、`usr/share/applications/neatdm-linux.desktop`、`usr/share/icons/hicolor/scalable/apps/neatdm-linux.svg`、`DEBIAN/control`（`Depends: libc6 (>= 2.35), libstdc++6 (>= 10), libgcc-s1, libqt5core5a (>= 5.15) | libqt5core5t64 (>= 5.15), libqt5gui5 (>= 5.15) | libqt5gui5t64 (>= 5.15), libqt5widgets5 (>= 5.15) | libqt5widgets5t64 (>= 5.15), libqt5network5 (>= 5.15) | libqt5network5t64 (>= 5.15), libqt5dbus5 (>= 5.15) | libqt5dbus5t64 (>= 5.15), libqt5concurrent5 (>= 5.15) | libqt5concurrent5t64 (>= 5.15), libqt5svg5 (>= 5.15)`、`Recommends: fonts-noto-cjk`）、`DEBIAN/postinst`/`postrm`（`update-desktop-database`、`gtk-update-icon-cache` 均 `|| true`）；`debian-binary` 内容 `2.0\n`；`tar --owner=0 --group=0 --numeric-owner -czf` 生成 `control.tar.gz`（`-C stage/DEBIAN .`）与 `data.tar.gz`（`-C stage ./usr`）；`ar rc` 按 `debian-binary control.tar.gz data.tar.gz` 打包到 `dist/neatdm-linux_${VERSION}_${ARCH}.deb`；`sha256sum` 写 `.sha256`。
- [ ] **Step 3: 验证**：`bash -n package_deb.sh`；运行 `./package_deb.sh`；`ar t dist/neatdm-linux_1.0.0_amd64.deb` 输出三成员且顺序正确；`tar -tzf` 确认 `usr/bin/neatdm-linux`、desktop、svg 存在；解压到 `tests/tmp/debcheck` 运行 `tests/tmp/debcheck/usr/bin/neatdm-linux --version` 输出 `neatdm-linux 1.0.0`；清理 `tests/tmp/debcheck`。
- [ ] **Step 4: Commit** `feat: add app icons and deb packaging script`

### Task 4: GitHub Actions 发布工作流与 Windows NSIS

**Files:**
- Create: `.github/workflows/release.yml`, `packaging/windows/neatdm.nsi`
- Test: 语法/结构检查；CI 实际运行在 Task 8

**Interfaces:**
- Produces: 工作流 `release.yml`（`build-linux`/`build-windows`/`build-macos`/`build-extension`/`publish`）；NSIS 脚本接受 `/DVERSION`、`/DSTAGE_DIR`、`/DOUTFILE`。
- Consumes: Task 3 的 `package_deb.sh`、`package.sh`；Task 6 的 `extension/package_extension.sh`（工作流中按路径调用，文件在 Task 6 创建）。

- [ ] **Step 1: 写 `packaging/windows/neatdm.nsi`**：`Unicode true`、`RequestExecutionLevel user`、`InstallDir "$LOCALAPPDATA\Programs\NeatDM"`；`!ifndef VERSION/STAGE_DIR/OUTFILE` 默认值；安装节复制 `${STAGE_DIR}\*.*`，创建开始菜单 `NeatDM` 文件夹与桌面快捷方式 `NeatDM.lnk`，`WriteUninstaller "$INSTDIR\Uninstall.exe"`，写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM`（DisplayName `NeatDM`、DisplayVersion `${VERSION}`、Publisher `RabbitAn`、InstallLocation `$INSTDIR`、UninstallString `"$INSTDIR\Uninstall.exe"`、DisplayIcon `$INSTDIR\neatdm-linux.exe`）；卸载节删除快捷方式、`RMDir /r "$INSTDIR"`、删除卸载注册表键、`DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NeatDM"`（保留 `%APPDATA%\NeatDM` 数据）；`OutFile "${OUTFILE}"`。
- [ ] **Step 2: 写 `.github/workflows/release.yml`**：
  - 触发 `push.tags: ['v*']`、`workflow_dispatch.inputs.tag`（required，默认 `v1.0.0`）；`permissions: contents: write`。
  - `build-linux`（`ubuntu-22.04`）：`apt-get install -y qtbase5-dev libqt5svg5-dev g++ make`；`qmake && make -j`；运行 `package_deb.sh` 与 `package.sh`；上传 artifact `linux`（`dist/*.deb`、`dist/*.tar.gz`、`*.sha256`）。
  - `build-windows`（`windows-2022`）：`ilammy/msvc-dev-cmd@v1`（arch x64）；`pip install aqtinstall`；`aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 -O C:\Qt`；PATH 加 `C:\Qt\5.15.2\msvc2019_64\bin`；`qmake .. && nmake`；`windeployqt --release --compiler-runtime --no-translations --dir dist\win-stage build\release\neatdm-linux.exe`；若缺 `imageformats\qsvg.dll` 或 `Qt5Svg.dll` 则从 Qt 目录复制；复制 `README.txt`；`Compress-Archive` 生成 `dist\neatdm-linux-1.0.0-windows-x64.zip`；`choco install nsis -y --no-progress`；`makensis /DVERSION=1.0.0 /DSTAGE_DIR=<abs>\dist\win-stage /DOUTFILE=<abs>\dist\neatdm-linux-1.0.0-windows-x64-setup.exe packaging\windows\neatdm.nsi`；生成 `.sha256`（`Get-FileHash` 小写 + 文件名）；上传 artifact `windows`。
  - `build-macos`（`macos-15-intel`）：`pip3 install aqtinstall`；`aqt install-qt mac desktop 5.15.2 clang_64 -O $HOME/Qt`；PATH 加 `$HOME/Qt/5.15.2/clang_64/bin`；`qmake .. && make -j`；`codesign --force --deep --sign - build/neatdm-linux.app`；`macdeployqt build/neatdm-linux.app -dmg`；重命名 dmg 为 `dist/neatdm-linux-1.0.0-macos-x86_64.dmg` 并生成 `.sha256`；上传 artifact `macos`。
  - `build-extension`（`ubuntu-22.04`）：运行 `bash extension/package_extension.sh`；上传 `dist/neatdm-chrome-extension-1.0.0.zip` 与 `.sha256`，artifact `extension`。
  - `publish`（needs 四个构建 job）：`actions/download-artifact` 全部下载到 `dist/`；`TAG` 取 `github.ref_name`（tag 推送）或 `inputs.tag`；`gh release view "$TAG" || gh release create "$TAG" --title "NeatDM $TAG" --notes "NeatDM $TAG"`；`gh release upload "$TAG" dist/* --clobber`；`env: GH_TOKEN: ${{ secrets.GITHUB_TOKEN }}, GH_REPO: ${{ github.repository }}`。
- [ ] **Step 3: 验证**：逐行检查 YAML 缩进与引号；`bash -n` 不存在脚本语法错误；确认 `package_extension.sh` 路径与 Task 6 一致（文件在 Task 6 创建，若本任务先执行，工作流文件可先提交，CI 运行留到 Task 8）。
- [ ] **Step 4: Commit** `ci: add release workflow for Linux, Windows, macOS and Chrome extension`

### Task 5: Chrome 扩展基础（协议、下载接管、右键菜单、弹窗）

**Files:**
- Create: `extension/chrome/manifest.json`, `extension/chrome/protocol.js`, `extension/chrome/bg.js`, `extension/chrome/popup.html`, `extension/chrome/popup.js`, `extension/chrome/popup.css`, `extension/chrome/_locales/en/messages.json`, `extension/chrome/_locales/zh_CN/messages.json`, `extension/chrome/icons/icon16.png`、`icon48.png`、`icon128.png`
- Test: `tests/extension_protocol_test.mjs`

**Interfaces:**
- Produces: `protocol.js` 全局函数（`importScripts("protocol.js")` 后可用）：
  - `buildMessage(fields) -> string|null`（`fields`: `{method, url, type, desc, pageUrl, title, origin, referer, cookie, userAgent, contentType, contentDisposition, contentLength, postBody, mediaDesc, extraHeaders, waiting}`；返回 null 表示超过 118784 字节或 URL 不可用）
  - `isInterceptableUrl(url) -> boolean`（仅 `http://`/`https://`）
  - `typeForUrl(url, mediaContext=false) -> "hls"|"media"|"normal"`（路径去 query 后以 `.m3u8` 结尾 → `hls`；`mediaContext` → `media`；否则 `normal`）
  - `isMediaCandidate(url, contentType) -> boolean`（Content-Type 前缀 `video/`、`audio/`、`application/vnd.apple.mpegurl`、`application/x-mpegurl`、`application/dash+xml`；或 URL 路径扩展名 `.m3u8/.mp4/.webm/.mkv/.mp3/.m4a/.flv/.ts/.mov/.aac/.ogg/.wav`）
- Consumes: `notes/PROTOCOL.md` 2.3。

- [ ] **Step 1: 写协议单元测试** `tests/extension_protocol_test.mjs`（`node:vm` 读取 `protocol.js` 到上下文）：
  - 普通 GET：`{method:"GET",url:"http://e/x.zip",type:"normal",desc:"Page",pageUrl:"http://e/p",title:"Page",origin:"http://e",referer:"http://e/p",cookie:"a=1; b=2"}` 输出行依次为 `1:GET`、`2:http://e/x.zip`、`6:normal`、`4:Page`、`Origin: http://e`、`Referer: http://e/p`、`5:http://e/p`、`Cookie: a=1; b=2`（无末尾 `\r\n`）。
  - waiting GET：`waiting:true, contentType:"application/zip", contentLength:1234` 末尾追加 `8:application/zip\r\n7:1234`。
  - POST 带 body：`method:"POST", postBody:"a=1&b=2", contentType:"application/x-www-form-urlencoded", contentLength:7` 含 `Content-Type:`、`7:7`、`8:...` 且最后一行 `__0NeatPostData9__:a=1&b=2` 无末尾 `\r\n`；POST 无 body 含 `Content-Length: 0`。
  - `typeForUrl("http://e/v.m3u8?token=1") === "hls"`；`typeForUrl("http://e/a.mp4", true) === "media"`；`typeForUrl("http://e/a.zip") === "normal"`。
  - `isInterceptableUrl`：http/https true，`blob:`/`data:`/`ftp:` false；`isMediaCandidate`：`video/mp4` true、`text/plain` + `.m3u8` true、`text/html` + `.html` false。
  - 超长（`url` 重复到 >118784 字节）`buildMessage` 返回 null。
  - 运行：`node tests/extension_protocol_test.mjs` 预期先失败（文件不存在）。
- [ ] **Step 2: 写 `protocol.js`** 使测试通过；注意 `buildMessage` 字段顺序与 `\r\n` 拼接规则严格按测试与 `notes/PROTOCOL.md` 2.3。
- [ ] **Step 3: 写 manifest 与国际化**：
  - `manifest.json`：`manifest_version: 3`、`name: "__MSG_extName__"`、`description: "__MSG_extDesc__"`、`version: "1.0.0"`、`default_locale: "en"`、`icons` 16/48/128、`action: {default_popup: "popup.html", default_icon: {...}, default_title: "__MSG_extName__"}`、`background: {service_worker: "bg.js"}`、`permissions: ["webRequest","webNavigation","cookies","contextMenus","storage","downloads","tabs"]`、`host_permissions: ["<all_urls>"]`。
  - `_locales/en/messages.json` 与 `_locales/zh_CN/messages.json` 键：`extName`（NeatDM / NeatDM）、`extDesc`（"Sends downloads to NeatDM" / "将浏览器下载交给 NeatDM"）、`ctxDownload`（"Download with NeatDM" / "使用 NeatDM 下载"）、`ctxDownloadMedia`（"Download media with NeatDM" / "使用 NeatDM 下载媒体"）、`popupConnected`（"Connected to NeatDM" / "已连接 NeatDM"）、`popupDisconnected`（"NeatDM not running" / "未连接 NeatDM 桌面程序"）、`popupWaiting`（"NeatDM is waiting for downloads" / "NeatDM 正在等待下载"）、`popupToggleIntercept`（"Take over browser downloads" / "接管浏览器下载"）、`popupMediaCount`（"Media found on this page: $COUNT$" / "当前页面媒体候选：$COUNT$"）、`popupHint`（"Start NeatDM to take over downloads." / "启动 NeatDM 桌面程序后可接管下载。"）、`panelTitle`（"NeatDM Media" / "NeatDM 媒体"）、`panelClose`（"Close" / "关闭"）、`panelSent`（"Sent to NeatDM" / "已发送到 NeatDM"）、`panelFailed`（"NeatDM not connected" / "NeatDM 未连接"）。
  - 用 `rsvg-convert` 从 `resources/neatdm-linux.svg` 生成 `icons/icon16.png`、`icon48.png`、`icon128.png`。
- [ ] **Step 4: 写 `bg.js`**（非 module service worker，顶部 `importScripts("protocol.js")`；`getState` 返回的 `mediaCount` 为当前活动标签页 `chrome.tabs.query({active:true,currentWindow:true})` 的媒体候选数）：
  - WebSocket 管理器：连接 `ws://127.0.0.1:10007/download`、子协议 `neatextension.v1`；`onmessage` 忽略含 `Version` 的串，处理 `waiting`/`nowaiting`、`ShowPanelChrome=1|0`；`onclose`/`onerror` 后 1s 起退避至 5s 重连；状态（connected/waiting/showPanel）存 `chrome.storage.session`（不可用时 local）并广播 `chrome.runtime.sendMessage`；`chrome.action.setBadgeText` 连接时 `""`/未连接 `"!"`、`setBadgeBackgroundColor` 红色。
  - 下载接管：`chrome.downloads.onCreated` 中 `chrome.downloads.search({id})` 取 `url/finalUrl/filename/mime/totalBytes/referrer`；若 `isInterceptableUrl(url)` 且 `interceptDownloads`（`chrome.storage.sync`，默认 true）且 WS `readyState === 1`：组装字段（cookie 来自 `chrome.cookies.getAll({url})` 拼接 `name=value; `；pageUrl/referer 取 `referrer` 或最近 webRequest 记录；title 取 `filename`；method/body/contentType 取 webRequest 缓存）→ `buildMessage`；成功 `ws.send(msg)` 后 `chrome.downloads.cancel(id)` 再 `chrome.downloads.erase({id})`；消息为 null、未连接或发送异常则不取消。
  - 请求观察：`chrome.webRequest.onBeforeRequest`（`["requestBody"]`）缓存最近 50 个 URL 的 `method/postBody`（仅 POST）；`chrome.webRequest.onBeforeSendHeaders`（`["requestHeaders"]`）缓存 `Referer`/`Origin`/`User-Agent`/`X-*`（最近 50 个 URL；Cookie 通过 `chrome.cookies` 获取）。
  - 右键菜单：`chrome.runtime.onInstalled` 创建 `ctx-download`（contexts `["link","image","video","audio","page"]`，title `chrome.i18n.getMessage("ctxDownload")`）与 `ctx-download-media`（contexts `["video","audio","link"]`，title `ctxDownloadMedia`）；`chrome.contextMenus.onClicked` 组装并发送（`linkUrl`/`srcUrl`/`pageUrl`，`typeForUrl(url, menuItemId==="ctx-download-media" || context==="video"||context==="audio")`，`desc` 取 `selectionText` 或 `documentTitle` 或文件名，`referer`/`origin` 取 `pageUrl`，cookie 取 `chrome.cookies.getAll({url})`）；未连接或 `buildMessage` 返回 null 时不发送，仅 `chrome.action.setBadgeText({text:"!"})` 并返回（不新增权限）。
  - 弹窗消息：`chrome.runtime.onMessage` 处理 `{type:"getState"}` 返回 `{connected, waiting, showPanel, mediaCount}`（mediaCount 取当前活动标签页候选数）；`{type:"setIntercept", value}` 写 `chrome.storage.sync`；`{type:"downloadMedia", candidate, pageUrl, pageTitle}` 发送对应消息。
- [ ] **Step 5: 写弹窗** `popup.html`/`popup.js`/`popup.css`：状态圆点 + 文案（`popupConnected`/`popupDisconnected`）、等待状态行、接管开关（checkbox，`chrome.storage.sync` `interceptDownloads` 默认 true）、媒体候选数、提示文案；中英文本来自 `chrome.i18n`；每 500ms 通过 `chrome.runtime.sendMessage({type:"getState"})` 刷新。
- [ ] **Step 6: 验证**：`node tests/extension_protocol_test.mjs` 全部 PASS；`node --check extension/chrome/protocol.js extension/chrome/bg.js extension/chrome/popup.js`；`python3 -c "import json,glob; [json.load(open(f)) for f in ['extension/chrome/manifest.json']+glob.glob('extension/chrome/_locales/*/messages.json')]"` 通过；`file extension/chrome/icons/*.png` 均为 PNG。
- [ ] **Step 7: Commit** `feat: add Chrome extension with download interception and popup`

### Task 6: Chrome 扩展媒体面板、打包脚本与 E2E 测试

**Files:**
- Create: `extension/chrome/content.js`, `extension/package_extension.sh`, `tests/chrome_extension_e2e.py`
- Modify: `extension/chrome/bg.js`（媒体嗅探与面板消息）、`extension/chrome/manifest.json`（`content_scripts`：`js:["content.js"]`、`matches:["http://*/*","https://*/*"]`、`all_frames:true`、`run_at:"document_start"`）、`extension/chrome/_locales/*/messages.json`（如新增文案）

**Interfaces:**
- Consumes: Task 5 的 `protocol.js`（`isMediaCandidate`、`typeForUrl`、`buildMessage`）与 `bg.js` 消息通道。
- Produces: 内容脚本面板；消息 `{type:"mediaCandidates", candidates, showPanel, panelHidden}`（bg→content）、`{type:"mediaReport", items}`、`{type:"downloadMedia", candidate}`（content→bg）；`dist/neatdm-chrome-extension-1.0.0.zip`。

- [ ] **Step 1: 后台媒体嗅探** `bg.js`：
  - `chrome.webRequest.onHeadersReceived`（`["responseHeaders"]`）与 `onCompleted`（urls `http://*/*`、`https://*/*`，types `["media","xmlhttprequest","other","main_frame"]`）：响应头 `content-type` 或 URL 满足 `isMediaCandidate` 时记录候选 `{url, contentType, size: content-length, title: 文件名}` 到 `mediaByTab[tabId]`（最多 50 条，按 URL 去重）；`chrome.tabs.sendMessage(tabId, {type:"mediaCandidates", candidates, showPanel})`（失败忽略）。
  - `chrome.webNavigation.onBeforeNavigate`（`frameId === 0`）清空该 tab 候选；`chrome.tabs.onRemoved` 清理。
  - 收到内容脚本 `{type:"mediaReport", items}` 合并去重；`ShowPanelChrome` 变化时向所有 tab 广播；`{type:"getPanelState"}` 返回 `{showPanel, candidates, panelHidden}`；`{type:"setPanelHidden", hidden}` 写 `chrome.storage.local` 的 `panelHiddenTabs`（按 tabId 或全局）。
  - `{type:"downloadMedia", candidate}` 构造消息：`typeForUrl(candidate.url, true)`（`.m3u8` → `hls`，其他 → `media`），`desc`/`mediaDesc` 用 `candidate.title` 或文件名，带页面 URL/标题/Cookie（`chrome.cookies.getAll({url})`）；发送成功后 `chrome.tabs.sendMessage(tabId, {type:"toast", ok:true/false})`。
- [ ] **Step 2: 内容脚本** `content.js`：
  - 注入 Shadow DOM 宿主 `<div id="neatdm-panel-host">` 固定右下角（`position:fixed; right:16px; bottom:16px; z-index:2147483647`），样式内联在 shadow root `<style>`（深色卡片 `#1B1D20`、文字 `#E6E8EA`、强调 `#5D9BDB`、圆角 12px、阴影、宽度 300px、最大高度 320px、列表滚动）。
  - 面板结构：标题行（NeatDM 图标/`panelTitle`/关闭按钮 `×`，点击关闭并发送 `setPanelHidden`）、候选列表（每项显示文件名/类型/大小，点击发送 `downloadMedia`，显示 `panelSent`/`panelFailed` 提示 2 秒）；`showPanel===false` 或候选为空或 `panelHidden` 时不显示。
  - 内容脚本启动时向 background 发送 `{type:"getPanelState"}` 并监听 `chrome.runtime.onMessage`；DOM 变化（MutationObserver，`<video>/<audio>/<source>` 的 `src/currentSrc`）与 `performance.getEntriesByType("resource")` 中匹配扩展名的 URL 上报 `mediaReport`。
- [ ] **Step 3: 打包脚本** `extension/package_extension.sh`：用 `python3` 标准库 `zipfile` 将 `extension/chrome/` 下所有文件（manifest.json 等位于 zip 根目录）写入 `dist/neatdm-chrome-extension-1.0.0.zip`，`sha256sum` 生成 `.sha256`；`unzip -l` 验证包含 `manifest.json`、`bg.js`、`protocol.js`、`content.js`、`popup.html`、`_locales/en/messages.json`、`_locales/zh_CN/messages.json`、`icons/icon128.png`。
- [ ] **Step 4: 写 E2E 测试** `tests/chrome_extension_e2e.py`（复用 `tests/chrome_e2e.py` 的 `CDP`/`http_json`/`wait_for`/`socket_port_open`/`port_http_ok` 辅助函数，`EXT` 指向 `../extension/chrome`，`BASE=tests/tmp/t_chrome_ext`）：
  - 启动前若 `127.0.0.1:18080` 未监听，则 `subprocess.Popen([sys.executable, testserver.py, "--port", "18080"], stdout=logfile)` 并等待端口；结束时终止自己启动的 server。
  - 启动 `APP --headless`（临时 `XDG_*`、`QT_QPA_PLATFORM=offscreen`、`DownloadDirectory=BASE/out`）；启动无头 Chrome（`--headless=new`、`--enable-unsafe-extension-debugging`、`--remote-debugging-port=9222`）；`Extensions.loadUnpacked` 加载 `EXT`；检查扩展 id 32 位、service worker 运行、WS 连接（观察者 `WS()` 客户端连接后收到初始消息）。
  - 普通下载：导航 `/page?name=browser.bin&size=400000&seed=7`，点击 `#dl`；观察者收到 `waiting`；等待 `BASE/out/browser.bin` 大小 400000 且 sha256 与 `testserver.content_sha256(400000,7)` 一致；`BASE/chromedl` 为空；`tasks.json` 中任务 `origin=="browser"`、`description=="NDM E2E Page"`、`status=="completed"`；server 日志中 Range 请求含 `REF='http://127.0.0.1:18080/page?name=browser.bin&size=400000&seed=7'` 与 `CK='e2e=1'`；观察者收到 `nowaiting`。
  - 媒体面板：在测试页执行 JS `fetch("http://127.0.0.1:18080/hls/plain.m3u8").then(r => r.text())` 触发请求；等待 `document.getElementById("neatdm-panel-host")` 出现且 `host.shadowRoot.textContent` 包含 `plain.m3u8`；通过 CDP 执行 `host.shadowRoot.querySelector(".item").click()`；等待 `BASE/out/plain.ts` 生成（大小 > 0）；检查 `tasks.json` 中存在 `type` 为 `hls` 的任务。
  - 未连接回退：先 `app.terminate()` 并等待退出，再导航 `/page?name=fallback.bin&size=1000&seed=3`，等待页面加载完成后点击 `#dl`，等待 `BASE/chromedl` 中出现 `fallback.bin`（大小 1000；Chrome 原生下载未被取消）。
  - 弹窗：新 tab 打开 `chrome-extension://<ext_id>/popup.html`，检查页面文本包含已连接/未连接文案（根据当前状态）。
  - 输出 `结果: N 通过, 0 失败`，非零退出码表示失败；`finally` 中终止 Chrome/app/自启 testserver，清理 `tests/tmp/t_chrome_ext`。
- [ ] **Step 5: 运行验证**（先停正式程序）：`pkill -f '/home/Computer/.local/bin/neatdm-linux'`；`python3 tests/chrome_extension_e2e.py` 全部 PASS；结束后重启 `/home/Computer/.local/bin/neatdm-linux --minimized`（`DISPLAY=:0`，后台）。再运行 `bash extension/package_extension.sh` 并 `unzip -l dist/neatdm-chrome-extension-1.0.0.zip` 检查。
- [ ] **Step 6: Commit** `feat: add Chrome extension media panel, packaging and E2E test`

### Task 7: README 国际化与落地页更新

**Files:**
- Modify: `README.md`（英文主文档）, `docs/index.html`
- Create: `README.zh-CN.md`（中文文档，内容与英文对应）

**Interfaces:**
- Consumes: 全部前序任务的产物名与命令（deb、zip、setup.exe、dmg、extension zip）。

- [ ] **Step 1: 写 `README.md`（英文）**：顶部 `English | [简体中文](README.zh-CN.md)`；章节：Features（多连接、断点续传、HLS、MD5/SHA-256、dark theme、tray、single instance、Chrome extension）、Download & Install（Linux tar.gz / `.deb`、Windows zip / setup.exe、macOS dmg + `xattr` 说明、Chrome extension 加载步骤）、Build（各平台依赖与 qmake 命令）、Run（CLI 选项）、Configuration & data paths（XDG / Windows `%APPDATA%` / macOS `~/Library`）、Packaging（`install.sh`/`package.sh`/`package_deb.sh`/`package_extension.sh`）、Platform differences（通知/自启/主题检测矩阵、未签名提示、macOS x86_64 Rosetta 说明）、Tests（C++/Python/Chrome E2E）、License GPL-3.0。
- [ ] **Step 2: 写 `README.zh-CN.md`**：把现有中文 README 内容迁移并更新新平台说明；顶部 `[English](README.md) | 简体中文`；保留原有功能列表细节并补充 deb/Windows/macOS/Chrome 扩展章节与卸载说明（Windows 卸载器删除自启值；macOS 删除 app 与 LaunchAgent plist）。
- [ ] **Step 3: 更新落地页** `docs/index.html`：安装区 4 张卡片（Linux `.deb`/tar.gz、Windows zip/安装程序、macOS dmg、Chrome 扩展 zip + `chrome://extensions` 加载步骤），链接指向 `https://github.com/RabbitAn/neatdm-linux/releases/latest`；主下载按钮文案改为「下载 NeatDM」；hero 文案补充 Windows / macOS / Linux 跨平台；保持页面中文。
- [ ] **Step 4: 验证**：`grep` 检查中英文 README 中所有相对路径与产物名存在/一致（`README.md`、`README.zh-CN.md`、`LICENSE`、`docs/index.html`）；`python3 -c "import html.parser..."` 或简单检查 `docs/index.html` 标签闭合/链接无 `undefined`；无编译影响。
- [ ] **Step 5: Commit** `docs: add English/Chinese READMEs and update landing page`

### Task 8: 集成验证与 v1.0.0 发布（控制器执行）

**Files:** 无新增（验证与发布）

- [ ] **Step 1: 全量构建与 C++ 测试**：`cd src/neatdm-linux/build && qmake ../neatdm-linux.pro && make -j4` 零警告；运行 `aes128_test`、`theme_test`、`tray_icon_test`、`hash_utils_test`、`hash_verify_test`、`pause_resume_test`、`task_json_test`、`hls_pause_test`、`autostart_test`、`notify_test`、`extension_protocol_test.mjs` 全部通过。
- [ ] **Step 2: 回归与 E2E**（先停正式程序）：启动 `tests/testserver.py --port 18080`；`python3 tests/ws_client_test.py` 37 通过；`python3 tests/hls_test.py` 34 通过；`python3 tests/chrome_extension_e2e.py` 全部通过；清理 `tests/tmp`、`tests/__pycache__`；重启 `/home/Computer/.local/bin/neatdm-linux --minimized`。
- [ ] **Step 3: 本地打包校验**：`./src/neatdm-linux/package.sh`、`./src/neatdm-linux/package_deb.sh`、`./extension/package_extension.sh`；检查 `ar t`/`tar -tzf`/`unzip -l`；`./src/neatdm-linux/install.sh` 重新安装。
- [ ] **Step 4: 合并推送与 CI**：合并分支到 master，推送；移动 `v1.0.0` tag 到最终提交并强推；`gh workflow run release.yml -f tag=v1.0.0`；`gh run watch` 等待成功；核对 Release 资产：`neatdm-linux-1.0.0-linux-x86_64.tar.gz`、`neatdm-linux_1.0.0_amd64.deb`、`neatdm-linux-1.0.0-windows-x64.zip`、`neatdm-linux-1.0.0-windows-x64-setup.exe`、`neatdm-linux-1.0.0-macos-x86_64.dmg`、`neatdm-chrome-extension-1.0.0.zip` 及各自 `.sha256`；`gh release edit v1.0.0 --title "NeatDM v1.0.0" --notes ...` 更新说明。
- [ ] **Step 5: 清理**：删除临时文件与测试目录；确认工作树干净。
