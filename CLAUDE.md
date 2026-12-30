# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概览

LDM 是用 Qt5 / C++17 编写的跨平台桌面下载器（Linux / Windows / macOS），核心能力是多连接分段下载、断点续传、HLS（m3u8）下载合并、MD5/SHA-256 校验，以及一个兼容官方 NeatDownloadManager（NDM）协议的本机 WebSocket 服务端。仓库同时包含配套的 Manifest V3 Chrome 扩展（`extension/chrome/`）和 GitHub Pages 静态站（`docs/`）。

仓库内部文字（代码注释、脚本提示、CI 步骤名）以中文为主，用户文档以英文为主（`README.md` / `README.zh-CN.md`）。

## 常用命令

### 构建

构建目录固定为 `src/ldm/build`，测试脚本与打包脚本都依赖该路径。

```bash
# Linux（仓库本机已有该工具链构建产物）
cd src/ldm && mkdir -p build && cd build
qmake ../ldm.pro && make -j"$(nproc)"        # 产物：src/ldm/build/ldm

# Windows（MSVC 2019 x64 + Qt 5.15.2 msvc2019_64）
cd src\ldm\build
qmake .. CONFIG+=release CONFIG-=debug CONFIG-=debug_and_release
nmake                                          # 产物：build\ldm.exe

# macOS（Qt 5.15.2 clang_64）
cd src/ldm && mkdir -p build && cd build
qmake ../ldm.pro && make -j"$(sysctl -n hw.ncpu)"
```

### 运行

```bash
./src/ldm/build/ldm                                  # GUI
./src/ldm/build/ldm --minimized                      # 托盘启动
./src/ldm/build/ldm --headless --quit-when-done --add URL --dir /tmp/out
./src/ldm/build/ldm --screenshot out.png             # 测试辅助：截图后退出
```

### 测试

Python/Node 集成测试直接驱动 `src/ldm/build/ldm`：

```bash
python3 tests/testserver.py --port 18080 &   # 本地测试 HTTP 服务（Range/重定向/chunked/HLS 等端点）
python3 tests/ws_client_test.py              # NDM WebSocket 协议（37 项检查）
python3 tests/hls_test.py                    # HLS 解析/下载/AES/错误处理
node tests/extension_protocol_test.mjs       # 扩展消息构造单元测试
python3 tests/chrome_extension_e2e.py        # 需 /opt/google/chrome + 自带扩展
python3 tests/chrome_e2e.py                  # 需 artifacts/extension/ext_chrome（官方扩展）
```

- 协议与 HLS 测试会启动隔离实例并固定使用 `127.0.0.1:10007`：先关闭本机正在运行的 LDM，否则测试会连到真实实例。
- 独立 C++ 测试（`tests/*_test.cpp`）不依赖 GUI，每个文件头部注释里写了完整的 `moc-qt5` + `g++` 编译命令；惯用做法是编译 `src/ldm/src/core/*.cpp` 加 moc 文件到 `tests/tmp/`。
- `tests/tmp/`、`src/ldm/build/`、`.pyc` 均为临时产物，已在 `.gitignore` 中。

### 打包

```bash
bash src/ldm/package.sh            # dist/ldm-<ver>-linux-x86_64.tar.gz
bash src/ldm/package_deb.sh        # dist/ldm_<ver>_<arch>.deb
bash extension/package_extension.sh# dist/ldm-chrome-extension-<ver>.zip
```

Windows/macOS 产物由 `.github/workflows/release.yml` 在 `v*` tag 上构建，脚本本身不负责。

### 静态站

`docs/` 直接作为 GitHub Pages 根目录发布（`docs/.nojekyll`），无构建步骤。`docs/index.html` 与 `docs/promo.html` 当前是同一份自包含双语页面（改动需两者同步），`docs/en/index.html` 只是跳转到 `?lang=en`。

## 架构

### 进程启动与全局对象（`src/ldm/src/main.cpp`）

启动顺序：Linux 插件路径兼容 → `QApplication`（`LDM/ldm`）→ 命令行解析 → 单实例保护（`QLockFile` + 本地 socket/命名管道，二次启动向已有实例发 `show`）→ 旧版数据迁移（`Migration::migrateIfNeeded`）→ 加载 `Settings` 与主题 → 创建 `DownloadManager` 与 `ExtensionServer(10007)` → 加载 `tasks.json` → 进入 GUI 或 `--headless` 模式。

`main.cpp` 是各子系统唯一的组装点：`ExtensionServer::downloadRequested` 直接接到 `DownloadManager::addRequest`，`DownloadManager::tasksChanged` 反过来驱动 `ExtensionServer::setWaiting`（决定扩展是否在消息末尾追加 `7:`/`8:` 字段）。

### 下载引擎（`src/ldm/src/core/`）

- **`DownloadManager`**：任务队列与调度中枢。管理 `QList<DownloadTask>`、每个活动任务的 `Runner`、全局限速器与分段调度。状态机为 `Queued → Probing → Downloading → Paused/Completed/Error`；完成落盘后进入后台哈希校验（`QFutureWatcher` + 原子取消标志），退出时 `cancelVerification` 等待线程结束。持久化到 `tasks.json`（Qt `QStandardPaths`，组织 `LDM`、应用 `ldm`）。
- **`NetWorker`**：运行在独立 `QThread` 的网络工作对象，通过信号与 manager 交互。`WorkerConfig::Mode` 有 `Probe`（`Range: bytes=0-0` 探测大小/分段能力/文件名）、`RangeGet`（分段）、`FullGet`（单连接/分块）、`Post` 四种。
- **`DownloadTask` / `DownloadRequest`**：前者是可序列化任务（含 `Segment`、`HlsPart`），后者是外部请求（CLI 或扩展）进入引擎的边界结构。
- **`HlsRunner`**：独立于分段引擎的 HLS 流程——解析 master/media playlist（选码率、`EXT-X-BYTERANGE`、`EXT-X-MAP`）→ 并发下载分片到 `<id>.parts/` → 可选 AES-128-CBC 解密（`aes128.cpp` 自带实现，不依赖 OpenSSL）→ 按序合并为 `.ts`/`.mp4`。续传时以已存在分片列表跳过播放列表解析。
- **`RateLimiter`**：令牌桶，manager 持有全局实例，每个任务再持有一个。
- **`Settings`**：单例，配置键刻意沿用 NDM 命名（`MaxConnections`、`BandWidthLimit`、`_ProxyType`、`ThemeMode`、`VerifyHash` 等），写入 `config.ini`。
- **`Migration`**：首启时按 `Loofah` → `NeatDM` 顺序查找旧数据，复制配置/任务/临时文件并重写默认临时目录，同时迁移自启动项，不覆盖已存在的新文件。
- **`autostart` / `notifier`**：平台差异集中在这些文件（XDG autostart / 注册表 Run 键 / LaunchAgent；Linux 通知走 D-Bus，其他平台走托盘气泡）。
- **`hashutils` / `urlutils`**：期望哈希解析（含 `Content-MD5` / `Digest` / `Repr-Digest`）、单遍文件哈希、URL/文件名推断。

### 扩展协议层（`src/ldm/src/ext/websocketserver.cpp`）

手写 RFC6455 服务端（不引第三方库），监听 `127.0.0.1:10007`、路径 `/download`、子协议 `neatextension.v1`。协议是 NDM 的逆向兼容实现：按 `\r\n` 分行、`1:`~`11:` 数字前缀字段，连接后主动下发 `WinVersion1424`、`waiting`、`ShowPanelChrome/Fox/Edge`，并广播 `waiting`/`nowaiting`。字段顺序、消息大小上限（118784 字节）和握手细节都有测试断言，改动前先看 `tests/ws_client_test.py` 与 `notes/PROTOCOL.md`（本地笔记，未入库）。

### UI 层（`src/ldm/src/ui/`）

- `MainWindow` 是自绘无边框窗口（标题栏、边缘拖拽缩放、多选、右键菜单），文件很大，改动集中在这一处时注意不要扩散到核心层。
- `DownloadTableModel` 是 `QAbstractTableModel`，通过自定义 role（百分比、状态、速度等）向视图暴露数据。
- `theme.cpp` 定义颜色令牌与字体选择，`Theme::Mode` 支持 system/light/dark，`Settings::changed` 后由 `main.cpp` 统一重新应用。
- `trayicon.cpp` 按任务状态绘制托盘图标动画；`adddialog` / `settingsdialog` 是普通对话框。

### Chrome 扩展（`extension/chrome/`）

MV3 service worker 架构，无打包步骤，源码目录可直接“加载已解压的扩展程序”。

- `bg.js`：WebSocket 长连接与重连、`chrome.downloads.onCreated` 接管、`webRequest`/`webNavigation` 采集 POST body 与请求头并缓存、按标签页维护媒体候选、context menu、badge 与面板开关状态。
- `protocol.js`：经典脚本（`importScripts` 加载，Node 测试用 `node:vm` 加载），纯函数负责 URL 判定、消息构造与噪声过滤。**扩展消息格式的单一事实来源在这里**，`tests/extension_protocol_test.mjs` 直接测它。
- `content.js`：注入所有 frame 的 Shadow DOM 嗅探浮条（右侧胶囊 + 下拉），上报页面媒体与性能资源条目；关闭状态按标签页持久化。
- `popup.js` / `popup.html`：连接状态、接管开关、候选数量。
- 文案走 `_locales/en` 与 `_locales/zh_CN`，不要在 JS 里硬编码界面字符串。

## 仓库约定与注意点

- **版本号是散落的硬编码**：当前 `3.0.0` 同时出现在 `main.cpp`、`extension/chrome/manifest.json`、`package.sh`/`package_deb.sh`/`package_extension.sh` 的默认值、`release.yml` 的 `tag` 默认值以及 README 的产物名中，升级版本时要一起改。
- **配置键与协议字段是兼容契约**：`Settings` 键名、WebSocket 文本消息字段、扩展 `6:normal|media|hls` 类型都与官方 NDM/扩展对齐，不能按“更合理”的命名重命名。
- 源码为**无 BOM UTF-8**，MSVC 下通过 `/utf-8` 编译选项保证中文 `QStringLiteral` 不乱码；新增文件保持同样编码，注释用中文。
- 不要在核心层引入 OpenSSL、ffmpeg 或系统库来替代现有内建实现（AES、哈希、TS 合并均为 in-tree），这是打包体积与跨平台一致性的前提。但要注意：**Windows 发布包必须额外捆绑 OpenSSL 1.1.1 的 `libssl-1_1-x64.dll` / `libcrypto-1_1-x64.dll`**（Qt 5.15 的 HTTPS 在运行时动态加载，`windeployqt` 不会复制，缺失时所有 HTTPS 下载报 TLS 错误）。这一部署步骤在 `release.yml` 的 Windows job 中，不要删除。
- 工作区里的 `notes/`、`artifacts/`、`tools/`、`dist/`、`.worktrees/`、`.superpowers/` 均被忽略，属于本地资料或产物，不要当作源码修改或提交。
