# Neat Download Manager for Linux（neatdm-linux）

基于对 Windows 版 NDM 1.4.24 及官方浏览器扩展（Chrome 1.9.92 / Firefox 1.9.9）的逆向分析实现的 Linux 下载器：
Qt5/C++ 桌面 GUI + 核心下载引擎 + 与官方浏览器扩展完全兼容的 WebSocket 服务端。
浏览器继续使用官方 NDM 扩展，本程序在 `127.0.0.1:10007` 承接扩展发来的下载请求。

逆向分析记录与协议证据见 [`../../notes/PROTOCOL.md`](../../notes/PROTOCOL.md)。

## 功能

- 多连接分段下载：先发 `Range: bytes=0-0` 探测，支持 Range 时按连接数（默认 8）均分分段并发下载，写入预分配的临时文件
- 断点续传：暂停/继续、程序异常退出后重启自动恢复、分段级续传（从各分段已完成偏移继续请求）
- 非分段场景：服务器忽略 Range 时自动回退单连接；支持 chunked（未知长度）、重定向（最多 10 跳）、POST 表单提交
- 全局限速（令牌桶，`BandWidthLimit` 字节/秒）
- 失败自动重试（最多 5 次，间隔 1 秒）
- 任务持久化（`tasks.json`）与崩溃恢复
- 浏览器扩展协议兼容：
  - WebSocket 服务端 `127.0.0.1:10007`，路径 `/download`，子协议 `neatextension.v1`
  - 连接后发送 `WinVersion1424`、`waiting`（有活动浏览器任务时）、`ShowPanelChrome/Fox/Edge=1|0`
  - 广播 `waiting` / `nowaiting`，扩展据此决定是否在消息末尾追加 `7:`/`8:` 字段
  - 解析 `1:方法`、`2:URL`、`6:类型`、`4/9:描述`、`5:页面URL`、`7:大小`、`8:Content-Type`、`10:`、`11:` 及 `Origin/Referer/Cookie/X-*` 等请求头，`__0NeatPostData9__:` 后的 POST 请求体
  - 透传 Cookie / Referer / Origin / X-* 头；未指定 UA 时使用设置中的默认 UA（与 NDM 一致的 Chrome 107 UA）
- 桌面界面：任务表格（进度条、速度、状态）、新建/继续/暂停/删除/设置、托盘图标（关闭最小化到托盘）、右键菜单、双击打开
- 配置文件键名与 NDM 一致：`DownloadDirectory`、`TempDirectory`、`MaxConnections`、`ConnectionsAtOnce`、`BandWidthLimit`、`UseUAgent`、`DefaultAgent`、`_ProxyType`（0 无 / 1 HTTP / 2 SOCKS5）、`_ProxyAddress`、`_ProxyPort`、`_UserName`、`_PassWord`、`ChromePanel`、`FoxPanel`、`EdgePanel`、`CompletionDialog`、`MinimizeToTray`

## 构建

依赖：Qt 5.15（Core / Gui / Widgets / Network）、g++（C++17）、qmake。

```bash
# Arch Linux
sudo pacman -S qt5-base gcc make
# Debian / Ubuntu
sudo apt install qtbase5-dev g++ make
```

```bash
cd src/neatdm-linux
mkdir -p build && cd build
qmake .. && make -j$(nproc)
# 生成 build/neatdm-linux
```

## 运行

```bash
./build/neatdm-linux                          # 启动 GUI
./build/neatdm-linux "https://example.com/f.zip"   # 启动并直接添加任务
./build/neatdm-linux --add URL --dir ~/Downloads --file name.bin --connections 8
./build/neatdm-linux --headless --quit-when-done --add URL --dir /tmp/out   # 无界面模式（自动化测试用）
./build/neatdm-linux --minimized              # 启动后隐藏到托盘
```

浏览器扩展：安装官方 NeatDownloadManager Extension（Chrome 应用商店 / Firefox AMO），或加载
`artifacts/extension/ext_chrome`、`ext_firefox` 中的解包副本。扩展会连接 `ws://127.0.0.1:10007/download`，
无需任何额外配置。若本程序未运行，扩展回退为浏览器原生下载。

配置与数据位置（遵循 XDG）：

- 配置：`~/.config/NeatDM/neatdm-linux/config.ini`
- 任务状态：`~/.local/share/NeatDM/neatdm-linux/tasks.json`
- 临时文件：`~/.cache/NeatDM/neatdm-linux/temp/<任务ID>.part`（默认）

## 安装 / 卸载 / 开机自启

```bash
cd src/neatdm-linux
./install.sh      # 安装（默认前缀 ~/.local，未构建时自动 qmake && make）
./uninstall.sh    # 卸载（保留配置与下载数据）
```

`install.sh` 会安装以下文件（可用 `PREFIX`、`XDG_DATA_HOME`、`XDG_CONFIG_HOME`、`DESTDIR` 覆盖默认位置）：

- 程序：`~/.local/bin/neatdm-linux`
- 图标：`~/.local/share/icons/hicolor/scalable/apps/neatdm-linux.svg`
- 应用菜单项：`~/.local/share/applications/neatdm-linux.desktop`
- 开机自启项：`~/.config/autostart/neatdm-linux.desktop`（`--minimized` 启动到托盘）

安装后可从应用菜单启动 “Neat Download Manager for Linux”。开机自启也可在 “设置” 对话框中通过
“开机自动启动（最小化到托盘）” 复选框启用或关闭。`uninstall.sh` 仅删除上述四个文件，不删除配置、任务状态与下载数据。

## 与 Windows 原版的差异 / 限制

- 不做视频嗅探、HLS (m3u8) 分片下载与合并（扩展的 `6:media` / `6:hls` 请求按普通下载处理）
- 不支持 NTLM / Kerberos 认证、PAC 自动代理
- 不读取 Windows 注册表；扩展协议中未使用的 `3:` 字段被忽略
- 浏览器面板（`ShowPanel*`）只维护开关状态并广播，不绘制页面悬浮面板

## 测试

测试脚本位于 [`../../tests/`](../../tests)：

```bash
cd tests
python3 testserver.py --port 18080 &        # 本地测试 HTTP 服务器（Range/重定向/chunked/echo/慢速等端点）
python3 ws_client_test.py                   # 模拟官方扩展的 WebSocket 协议测试（30 项）
python3 chrome_e2e.py                       # 真实 Chrome + 官方扩展端到端测试（14 项）
```

`pause_resume_test.cpp` 为暂停/继续核心逻辑的独立测试程序，编译方式见文件头部注释对应的命令记录。
