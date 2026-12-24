# Neat Download Manager for Linux（neatdm-linux）

Linux 原生下载器：Qt5/C++ 桌面界面 + 多连接下载引擎 + 与官方 NDM 浏览器扩展兼容的 WebSocket 服务端。
浏览器继续使用官方 NeatDownloadManager 扩展，本程序在 `127.0.0.1:10007` 承接扩展发来的下载请求。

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
- **MD5 / SHA-256 校验**：下载完成后自动计算 MD5 与 SHA-256；新建下载可填写期望校验值，也会自动读取 HTTP 200 响应头的 `Content-MD5` / `Digest` / `Repr-Digest` 摘要；有期望值时比对，不一致标为错误、保留文件并弹出「校验失败」通知，右键可「重新校验」或「重新下载」；无期望值时记录结果，可在任务悬浮提示查看、右键复制；设置中提供开关「下载完成后校验 MD5 / SHA-256」（配置键 `VerifyHash`，默认开启）
- **桌面界面**：
  - 自绘无边框窗口：自定义标题栏（应用图标、菜单、最小化/最大化/关闭按钮），支持标题栏拖动、双击最大化、窗口四边与四角缩放
  - 深色主题：默认跟随系统深浅色（通过桌面门户检测并实时响应切换），设置中可切换「跟随系统 / 浅色 / 深色」（配置键 `ThemeMode`），标题栏、表格、菜单、对话框统一配色
  - 原生桌面工具风格：真实列头（文件名 / 大小 / 进度 / 速度 / 状态 / 描述·地址）、10 格分段进度条 + 等宽百分比、状态栏（活动统计、总速度、扩展服务连接状态）
  - 多选任务：Ctrl / Shift 多选、Ctrl+A 全选、Delete 键删除，批量继续 / 暂停 / 删除（删除含已完成或校验失败任务时统一确认是否同时删除文件）
  - 新建下载对话框（可填写期望的 MD5 / SHA-256 校验值）、分类导航的设置对话框、空列表引导页
  - 单实例保护：同一用户只运行一个实例，重复启动时唤醒已有主窗口（从托盘/最小化恢复）后退出，避免端口冲突与重复托盘图标
- **托盘与自启**：N + 箭头造型托盘图标，按状态变色（下载中强调色箭头跳动 + 底部进度横线循环、完成绿色闪现、出错红色、暂停灰色、空闲静止）；托盘菜单顶部显示应用图标与 NeatDM 标题；收到下载请求、下载完成与校验失败时弹出系统桌面通知（通过 `org.freedesktop.Notifications` D-Bus 服务，不可用时回退托盘气泡；`--headless` 模式不弹）；关闭窗口最小化到托盘、开机自启（XDG autostart）
- **安装 / 卸载 / 打包脚本**：`install.sh`、`uninstall.sh`、`package.sh`
- **浏览器扩展协议兼容**：
  - WebSocket 服务端 `127.0.0.1:10007`，路径 `/download`，子协议 `neatextension.v1`
  - 连接后发送 `WinVersion1424`、`waiting`（有活动浏览器任务时）、`ShowPanelChrome/Fox/Edge=1|0`
  - 广播 `waiting` / `nowaiting`，扩展据此决定是否在消息末尾追加 `7:`/`8:` 字段
  - 解析 `1:方法`、`2:URL`、`6:类型`、`4/9:描述`、`5:页面URL`、`7:大小`、`8:Content-Type`、`10:`、`11:` 及 `Origin/Referer/Cookie/X-*` 等请求头，`__0NeatPostData9__:` 后的 POST 请求体
  - 透传 Cookie / Referer / Origin / X-* 头；未指定 UA 时使用设置中的默认 UA（与 NDM 一致的 Chrome 107 UA）
- **配置文件键名与 NDM 一致**：`DownloadDirectory`、`TempDirectory`、`MaxConnections`、`ConnectionsAtOnce`、`BandWidthLimit`、`UseUAgent`、`DefaultAgent`、`_ProxyType`（0 无 / 1 HTTP / 2 SOCKS5）、`_ProxyAddress`、`_ProxyPort`、`_UserName`、`_PassWord`、`ChromePanel`、`FoxPanel`、`EdgePanel`、`CompletionDialog`、`MinimizeToTray`、`AppAutoStart`、`ThemeMode`、`VerifyHash`

## 构建

依赖：Qt 5.15（Core / Gui / Widgets / Network / DBus / Concurrent，含 Qt SVG 图片插件）、g++（C++17）、qmake、OpenSSL `libcrypto`（HLS AES-128 解密）。

```bash
# Arch Linux
sudo pacman -S qt5-base qt5-svg gcc make openssl
# Debian / Ubuntu
sudo apt install qtbase5-dev libqt5svg5 g++ make libssl-dev
```

```bash
cd src/neatdm-linux
mkdir -p build && cd build
qmake .. && make -j$(nproc)
# 生成 build/neatdm-linux
```

## 运行

```bash
./build/neatdm-linux                                   # 启动 GUI
./build/neatdm-linux "https://example.com/f.zip"       # 启动并直接添加任务
./build/neatdm-linux --add URL --dir ~/Downloads --file name.bin --connections 8
./build/neatdm-linux --headless --quit-when-done --add URL --dir /tmp/out   # 无界面模式（自动化测试用）
./build/neatdm-linux --minimized                       # 启动后隐藏到托盘
```

浏览器扩展：从 Chrome 应用商店 / Firefox AMO 安装官方 NeatDownloadManager Extension 即可，
扩展会连接 `ws://127.0.0.1:10007/download`，无需额外配置。若本程序未运行，扩展回退为浏览器原生下载。

配置与数据位置（遵循 XDG）：

- 配置：`~/.config/NeatDM/neatdm-linux/config.ini`
- 任务状态：`~/.local/share/NeatDM/neatdm-linux/tasks.json`
- 临时文件：`~/.cache/NeatDM/neatdm-linux/temp/<任务ID>.part`（默认；HLS 任务使用 `<任务ID>.parts/` 分片目录，完成后自动删除）

## 安装 / 卸载 / 打包

```bash
cd src/neatdm-linux
./install.sh      # 安装到当前用户（默认前缀 ~/.local，无需 root；未构建时自动 qmake && make）
./uninstall.sh    # 卸载（保留配置与下载数据）
./package.sh      # 打包发布版：dist/neatdm-linux-<版本>-linux-x86_64.tar.gz（含安装脚本与校验文件）
```

`install.sh` 会安装以下文件（可用 `PREFIX`、`XDG_DATA_HOME`、`XDG_CONFIG_HOME`、`DESTDIR` 覆盖默认位置）：

- 程序：`~/.local/bin/neatdm-linux`
- 图标：`~/.local/share/icons/hicolor/scalable/apps/neatdm-linux.svg`
- 应用菜单项：`~/.local/share/applications/neatdm-linux.desktop`
- 开机自启项：`~/.config/autostart/neatdm-linux.desktop`（`--minimized` 启动到托盘）

安装后可从应用菜单启动 “Neat Download Manager for Linux”。开机自启也可在 “设置” 对话框中通过
“开机自动启动（最小化到托盘）” 复选框启用或关闭。`uninstall.sh` 仅删除上述四个文件，不删除配置、任务状态与下载数据。

发布包解压后直接运行其中的 `install.sh` 即可安装（同样无需 root），`README.txt` 中有说明。

## 与 Windows 原版的差异 / 限制

- 不做视频嗅探（检测由官方扩展的媒体面板完成；`6:media` 直链按普通下载处理）
- 不支持直播 HLS（无 `#EXT-X-ENDLIST` 的播放列表按当前快照下载一次）、不支持 SAMPLE-AES / DRM 加密
- 不做 TS→MP4 转封装、不调用 ffmpeg；无 WebM→MKV 混流
- 不支持 NTLM / Kerberos 认证、PAC 自动代理
- 不读取 Windows 注册表；扩展协议中未使用的 `3:` 字段被忽略
- 浏览器面板（`ShowPanel*`）只维护开关状态并广播，不绘制页面悬浮面板

## 测试

测试脚本与独立测试程序位于 `tests/`：

```bash
cd tests
python3 testserver.py --port 18080 &        # 本地测试 HTTP 服务器（Range/重定向/chunked/echo/HLS 等端点）
python3 ws_client_test.py                   # 模拟官方扩展的 WebSocket 协议测试（37 项）
python3 chrome_e2e.py                       # 真实 Chrome + 官方扩展端到端测试（14 项）
python3 hls_test.py                         # HLS 下载/解析/AES 解密/错误处理测试（34 项）
```

> 注意：`ws_client_test.py` / `hls_test.py` 会启动独立的测试实例并占用 `127.0.0.1:10007`，
> 运行前请先关闭正在运行的 NeatDM，否则测试客户端会连到已运行的实例。

独立 C++ 测试程序（不依赖 GUI，编译命令见各文件头部注释）：

- `hls_pause_test.cpp`：HLS 暂停/续传（续传跳过已完成分片）与完成后临时分片目录清理
- `pause_resume_test.cpp`：普通下载暂停/继续核心逻辑（8 项）
- `autostart_test.cpp`：开机自启文件读写与设置项回显
- `notify_test.cpp`：任务添加信号 `taskAdded`（托盘通知触发路径）
- `task_json_test.cpp`：HLS 任务 JSON 持久化往返

## 许可证

本项目以 [GPL-3.0](LICENSE) 协议开源。
