# 下载开始提示、开机自启与安装、HLS 嗅探下载 设计文档

日期：2026-12-23

## 背景与目标

1. **下载开始提示**：官方浏览器扩展在把下载请求发给本程序后会静默取消浏览器自己的下载，页面没有任何“已接管”的反馈（扩展只有连接失败时才弹 alert）。程序缩在托盘时，用户点了下载链接不知道是否生效。目标：任务被添加时通过系统托盘通知告诉用户“已添加下载”。
2. **开机自启与安装**：程序需要常驻托盘并随桌面登录自动启动；提供一个完整程序的安装流程（安装脚本 + 应用菜单项 + 默认开启自启），以及对应的设置开关和卸载脚本。
3. **嗅探下载（HLS）**：嗅探检测由官方扩展的页面媒体面板完成（已通过 `ShowPanelChrome=1` 启用），点击条目后扩展发送 `6:media`（直链媒体）或 `6:hls`（m3u8 地址）。直链 `6:media` 目前按普通下载已可用；缺少 HLS（m3u8）下载与合并能力。

## 非目标

- 不做自有嗅探器/内置浏览器；检测交给官方扩展面板
- 不做 .ts → .mp4 转封装，不调用 ffmpeg；不实现 WebM→MKV 混流（NeatMKV）
- 不支持直播 HLS（无 `#EXT-X-ENDLIST` 的播放列表按当前快照下载一次）、不支持 SAMPLE-AES / DRM 加密
- 下载开始提示不做弹窗或主窗口抢焦点
- 不修改官方扩展

## 约束

- Qt 5.15（Core/Gui/Widgets/Network）+ C++17，qmake 构建，保持现有工程结构
- 新增系统库依赖仅限 OpenSSL `libcrypto`（系统已装，用于 AES-128-CBC 解密），qmake 中 `LIBS += -lcrypto`
- 配置键名沿用 NDM：开机自启使用 `AppAutoStart`
- 任务状态持久化在 `tasks.json`，崩溃/退出后可恢复；现有普通下载、扩展协议行为不能回归

## 方案选择（已与用户确认）

- 提示方式：三个候选（托盘通知 / 主窗口弹前台 / 自绘浮窗），**选托盘通知**，不做其他模式
- 安装：**选 A**，提供安装脚本（装到 `~/.local`、写应用菜单 `.desktop`、默认写开机自启）
- HLS：三个候选（纯合并 .ts / 合并后 ffmpeg 转 mp4 / 不处理），**选 1 纯合并**：TS 分片合并输出 `.ts`，fMP4（含 `EXT-X-MAP`）分片合并输出 `.mp4`，不调用 ffmpeg

## 设计

### 1. 下载开始托盘通知

- `DownloadManager` 新增信号 `taskAdded(const QString& id)`，在 `addRequest()` 末尾（加入 `m_tasks` 并 `schedule()` 之后）发出。浏览器扩展添加和用户手动/CLI 添加都会触发。
- `MainWindow` 在构造时连接 `taskAdded`：若 `m_tray` 存在且 `QSystemTrayIcon::supportsMessages()` 为真，调用
  `m_tray->showMessage("已添加下载", "<文件名>（<大小，已知时>）", makeAppIcon(), 4000)`。
- `setupTray()` 中连接 `m_tray->messageClicked` → 显示主窗口（`showNormal(); raise(); activateWindow();`）。
- 托盘不可用/不支持消息时静默跳过，不影响下载。
- 无界面模式（`--headless`）不创建 `MainWindow`，不提示。
- `main.cpp` 调整：GUI 模式下先构造 `MainWindow`，再处理 `--add`/位置参数添加任务，保证启动时通过命令行添加的任务也能触发通知；`--headless` 分支保持现状（先加任务后进入事件循环）。

### 2. 开机自启

- 新模块 `src/core/autostart.h/.cpp`：
  - `QString autostartFilePath()`：`QStandardPaths::ConfigLocation` + `/autostart/neatdm-linux.desktop`（即 `~/.config/autostart/neatdm-linux.desktop`）
  - `bool isAutostartEnabled()`：判断该文件是否存在
  - `bool setAutostartEnabled(bool on, const QString& exePath)`：`on` 时确保目录存在并写入
    ```
    [Desktop Entry]
    Type=Application
    Name=Neat Download Manager for Linux
    Exec="<exePath>" --minimized
    Terminal=false
    X-GNOME-Autostart-enabled=true
    ```
    `off` 时删除该文件。`exePath` 传 `QCoreApplication::applicationFilePath()`。
- `Settings` 新增 `bool autoStart = false;` 对应配置键 `AppAutoStart`（load/save）。
- `SettingsDialog` 新增复选框“开机自动启动（最小化到托盘）”，打开对话框时以 `isAutostartEnabled()` 回显；`apply()` 时调用 `setAutostartEnabled(checked, applicationFilePath())` 并写 `settings.autoStart`。
- 安装脚本写入自启文件后，设置对话框再次打开会显示为已勾选（以文件存在为准）。

### 3. 安装与卸载脚本

- `install.sh`（项目根目录，`PREFIX` 默认 `$HOME/.local`，`DESTDIR` 可选）：
  - 遵循 XDG 环境变量：数据目录 `DATA_DIR=${XDG_DATA_HOME:-$HOME/.local/share}`（应用菜单与图标写在这里），配置目录 `CONFIG_DIR=${XDG_CONFIG_HOME:-$HOME/.config}`（自启文件写在这里），与程序内 `QStandardPaths` 一致；`PREFIX` 仅决定二进制位置（默认 `$HOME/.local`），若用户自定义 `XDG_DATA_HOME`，`.desktop` 与图标写到 `$DATA_DIR` 下
  - `DESTDIR` 用于打包暂存：文件实际写到 `$DESTDIR$PREFIX/bin`、`$DESTDIR$DATA_DIR/...`，但 `.desktop` 里的 `Exec` 仍写最终路径 `$PREFIX/bin/neatdm-linux`
  - 若 `build/neatdm-linux` 不存在则调用 `qmake` + `make` 构建
  - 安装二进制到 `$PREFIX/bin/neatdm-linux`
  - 安装图标 `resources/neatdm-linux.svg` 到 `$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg`（与程序内绘制图标一致的蓝色圆角方块 + 白色下箭头）
  - 写 `$DATA_DIR/applications/neatdm-linux.desktop`（`Type=Application`、`Name=Neat Download Manager for Linux`、`Exec=$PREFIX/bin/neatdm-linux`、`Icon=neatdm-linux`、`Terminal=false`、`Categories=Network;FileTransfer;`、`StartupNotify=true`）
  - 默认写 `$CONFIG_DIR/autostart/neatdm-linux.desktop`（`Exec=$PREFIX/bin/neatdm-linux --minimized`）
  - 输出安装结果与卸载提示；`uninstall.sh` 删除以上四个文件（不删用户配置与下载文件），使用与安装脚本相同的 `PREFIX`/`XDG_*`/`DESTDIR` 变量规则
- `README.md` 增加安装/卸载与自启说明。

### 4. HLS（`6:hls`）下载与合并

#### 4.1 数据模型（`downloadtask.h/.cpp`）

新增结构并随 `tasks.json` 持久化：

```cpp
struct HlsPart {
    QString url;
    qint64 rangeStart = -1;   // EXT-X-BYTERANGE，-1 表示整段
    qint64 rangeEnd = -1;
    QString keyUri;           // 空 = 不加密；否则 AES-128 密钥地址
    QByteArray iv;            // 16 字节；空 = 用序号（media sequence）作为 IV
    qint64 seq = 0;           // 媒体序号（用于 IV 与排序）
    bool init = false;        // EXT-X-MAP 初始化段
    qint64 size = -1;         // 已知大小（完成后写入）
};
```

`DownloadTask` 新增字段：`QList<HlsPart> hlsParts; bool hlsParsed = false; QString hlsPlaylistUrl; bool hlsFmp4 = false; int hlsPartsDone = 0;`（`type` 已存在，值为 `"hls"`）。

#### 4.2 新模块 `src/core/hlsrunner.h/.cpp`

`HlsRunner : QObject`，按现有 `NetWorker` 的方式 `moveToThread` 到独立 `QThread`，内部自带 `QNetworkAccessManager`（NoLessSafeRedirectPolicy）、事件驱动，不阻塞。

代理与限速：与普通下载一致——`HlsRunner` 接收代理配置（`proxyType/proxyHost/proxyPort/proxyUser/proxyPassword`，来自 `Settings`）应用到自己的 `QNetworkAccessManager`；播放列表、密钥、分片的所有请求都受 `RateLimiter` 约束（任务 `bandwidthLimit > 0` 用任务限速器，否则用全局 `m_globalLimiter`，在 `readyRead` 收到数据后 `acquire(n)`）。

流程：

1. **取播放列表**：GET `t.url`（带任务请求头：Cookie/Referer/Origin/X-*/默认 UA/Accept-Encoding: identity）。解析：
   - 若含 `#EXT-X-STREAM-INF`（master）：选 `BANDWIDTH` 最大的变体，用 `QUrl::resolved` 解析相对地址后再次 GET 该媒体播放列表。
   - 媒体播放列表：按行解析 `#EXTINF`、`#EXT-X-KEY`（`METHOD=AES-128` 记下 `URI` 与可选 `IV=0x...`，`METHOD=NONE` 清空）、`#EXT-X-MAP`（记下初始化段 URI，置 `hlsFmp4=true`）、`#EXT-X-BYTERANGE`（`n@o`，解析相对/绝对偏移，作用于下一个 URI）、`#EXT-X-MEDIA-SEQUENCE`（默认 0，后续每个分片 `seq` 递增）。`#EXT-X-ENDLIST` 缺失时按当前列表一次性下载（直播快照），不循环刷新。
   - 生成 `hlsParts`：可选 init 段（`init=true`）+ 各分片。所有相对 URI 用 `QUrl::resolved` 基于播放列表地址解析；key/init 同样携带任务请求头。init 段的 `keyUri`/`iv` 取解析到 `#EXT-X-MAP` 时当前生效的 `#EXT-X-KEY`（按播放列表顺序：KEY 在 MAP 之前才生效；常见未加密 fMP4 自然无 key）。
   - 输出文件名：若用户未锁定文件名，取**原始 URL 的基名**（去掉 `.m3u8` 及查询串；master 播放列表也用原始 `t.url` 的基名）；基名为空或属于通用名（`master`、`index`、`playlist`、`chunklist`、`manifest`、`video`）时改用清理后的描述（如 `TS File 12 min`）；按 `hlsFmp4 ? ".mp4" : ".ts"` 补扩展名；用 `uniquePath` 生成 `targetPath`。
   - 解析结果写入任务并 `saveState()`，置 `hlsParsed=true`。
2. **下载分片**：并发上限 `min(t.connections, 8)` 个 GET。每个分片写入独立临时文件目录 `<tempDir>/<id>.parts/seg-NNNNN`（init 段为 `init`），完成后创建空标记文件 `seg-NNNNN.done`。带 `EXT-X-BYTERANGE` 的分片发 `Range: bytes=start-end`。单分片失败重试最多 5 次（间隔 1 秒）；重试用尽 → 任务 Error。
   - 暂停/删除/退出：置停止标志并 `abort()` 当前 reply；已完成的 `.done` 分片保留。
   - 续传：重启 `HlsRunner` 时跳过已有 `.done` 标记的分片，只下载剩余分片。
3. **解密（AES-128-CBC）**：在合并阶段按分片处理。若分片 `keyUri` 非空：GET 密钥（16 字节，按 URI 缓存，带任务请求头），IV 取显式 `iv` 或 16 字节大端序号 `seq`；用 OpenSSL EVP (`EVP_aes_128_cbc`, 默认 PKCS7 去填充) 解密该分片全部字节后再写入输出。密钥获取失败按分片重试处理。
4. **合并**：全部分片完成后按 `hlsParts` 顺序（init 在前，其后按 seq）把各分片（解密后）流式拼接到 `<tempDir>/<id>.part`，关闭后发完成信号，由 `DownloadManager` 走现有 `completeTask()` 重命名到 `targetPath`。
5. **信号与统计口径**：`playlistReady(bool ok, const QList<HlsPart>& parts, bool fmp4, const QString& fileName, const QString& err)`、`progress(qint64 bytesDelta)`、`partDone(int index, qint64 bytes)`、`finished(bool ok, const QString& err)`。
   - `progress(bytesDelta)`：每收到一块分片数据即发出，`DownloadManager` 累加到 `t.downloaded`（用于速度计算与最终总字节数）。
   - `partDone(index, bytes)`：分片文件写完（含解密前原始字节）时发出，`DownloadManager` 只做 `hlsPartsDone++` 与 `t.hlsParts[index].size = bytes`，**不再累加 `downloaded`**（避免翻倍）。
   - HLS 完成时 `completeTask()` 中把 `t.size = t.downloaded`（实际总字节数）；UI 进度/大小列按分片计数显示（见 4.4），与字节统计互不干扰。

#### 4.3 DownloadManager 集成

- `startTask()`：`t->type == "hls"` 时走 `startHls(id)`（不调用普通 probe）。`startHls` 创建 `Runner`（复用 `m_runners` 管理线程与暂停/删除清理），启动 `HlsRunner`。
- `pauseTask()` / `removeTask()` / 析构：对 HLS runner 同样调用停止（`requestAbort` + 线程退出等待）；`removeTask` 额外删除 `<tempDir>/<id>.parts/` 目录。
- `onHlsPlaylist`：更新文件名/targetPath、`hlsParts`、`hlsFmp4`，`probed=true`，`status=Downloading`，`saveState()`，`tasksChanged()`。
- `onHlsProgress(delta)`：`t->downloaded += delta`，`m_dirty = true`。
- `onHlsPartDone(index, bytes)`：`hlsPartsDone++`，`hlsParts[index].size = bytes`，`saveState()`，`emit progressUpdated()`。
- `onHlsFinished`：成功 → `completeTask(id)`；失败 → `failTask(id, err)`（已有重试机制在 HlsRunner 内按分片做）。
- `resumeTask`：`hlsParsed` 为真时保留 `hlsParts` 与 `.done` 文件，重新 `startHls` 跳过已完成分片；为假时重新取播放列表。
- `restartTask`/出错重试同现有逻辑。

#### 4.4 UI 与模型

- `DownloadTableModel`：`type == "hls"` 时，大小列显示 `hlsPartsDone / hlsParts.size() 段`（解析前显示 `-`），进度列百分比 = `hlsPartsDone * 100 / hlsParts.size()`，状态列文本沿用 `statusText`，`statusDetail` 显示 `HLS 分片 N 个`。
- 其余界面不变；任务添加时已有托盘通知（见 1）。

#### 4.5 直链媒体（`6:media`）

无需改动：已按普通下载处理，`9:` 描述作为任务描述，无扩展名 URL 由 `Content-Type` 补全。回归测试覆盖即可。

### 5. 测试计划

- `tests/testserver.py` 新增 HLS 端点：
  - `/hls/plain.m3u8`：4 个 TS 分片（确定性内容），相对 URI
  - `/hls/master.m3u8`：两个 `#EXT-X-STREAM-INF` 变体（低/高码率），验证选最高码率
  - `/hls/aes.m3u8`：AES-128-CBC 加密分片（密钥文件 `/hls/key.bin`，显式 IV 与序号 IV 两种）
  - `/hls/byrange.m3u8`：`#EXT-X-BYTERANGE` 分片
  - `/hls/fmp4.m3u8`：`#EXT-X-MAP` + fMP4 分片，验证输出 `.mp4`
- `tests/ws_client_test.py` 或新增 `tests/hls_test.py`：通过 WebSocket 发送 `6:hls` 消息（带 Cookie/Referer），校验输出文件字节与期望拼接结果一致、文件名/扩展名、waiting/nowaiting 广播；AES 分片解密后内容一致；暂停/继续 HLS 任务（慢速分片）后续传完成。
- 现有回归：引擎下载、WebSocket 协议（30 项）、Chrome E2E（14 项）、暂停/继续、限速、崩溃恢复全部保持通过。
- 自启/通知/安装：检查 `install.sh` 生成的四个文件路径与内容；`autostart.h` 单元级验证（写入/删除/回显）；GUI 截图验证设置对话框新增复选框与托盘通知调用路径（可用 `--screenshot` + 动态添加任务验证）。

## 文件变更清单

- 新增：`src/core/hlsrunner.h/.cpp`、`src/core/autostart.h/.cpp`、`resources/neatdm-linux.svg`、`install.sh`、`uninstall.sh`、`docs/superpowers/specs/2026-12-23-download-notify-autostart-hls-design.md`
- 修改：`neatdm-linux.pro`（新源文件、`LIBS += -lcrypto`）、`src/core/downloadtask.h/.cpp`、`src/core/downloadmanager.h/.cpp`、`src/core/settings.h/.cpp`、`src/ui/mainwindow.h/.cpp`、`src/ui/settingsdialog.h/.cpp`、`src/ui/downloadmodel.cpp`、`src/main.cpp`（GUI 模式下先建窗口再加 CLI 任务）、`README.md`、`tests/testserver.py`、`tests/ws_client_test.py`（或新增 `tests/hls_test.py`）

## 留给实现者的决定

- m3u8 解析的具体容错（空行、注释、CRLF、未知标签忽略、`#EXT-X-KEY` 属性引号解析）
- `HlsRunner` 内部并发调度与重试的细节实现
- 托盘通知文案措辞
