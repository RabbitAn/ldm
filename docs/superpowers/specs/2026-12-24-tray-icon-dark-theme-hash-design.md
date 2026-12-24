# 新托盘图标、深色主题与下载校验设计

日期：2026-12-24
范围：`src/neatdm-linux`（Qt5/C++ 桌面程序）

## 目标

1. 托盘图标换成新造型（NeatDM 字母 N 组合向下箭头），下载中保留动效，并区分暂停 / 错误 / 完成状态；托盘右键菜单顶部显示应用图标和名称。
2. 新增深色主题，支持「跟随系统 / 浅色 / 深色」三选，默认跟随系统，系统切换深浅色时实时生效。
3. 下载完成后校验 MD5 / SHA-256：设置中提供开关，默认开启；新建下载可填期望校验值，也会自动读取服务器响应头摘要；有期望值则比对，不匹配标为错误并通知；没有期望值则计算并记录 MD5 / SHA-256 供查看、复制。

## 非目标

- 不做下载过程中边下边算哈希（完成后再算，逻辑简单且覆盖 HLS 合并结果）。
- 不做 GNOME 顶栏 AppIndicator 扩展适配（托盘仍用 `QSystemTrayIcon`）。
- 不做哈希校验失败后的自动重新下载。
- 不修改浏览器扩展协议字段。

## 一、新托盘图标与托盘菜单标题

### 图标造型

64×64 程序化绘制（`MainWindow::makeAppIcon` 改造）：

- 圆角方块底（半径 14），内绘白色粗笔画字母 **N**：
  - 左竖线 `(20.5,16)→(20.5,44)`
  - 斜线 `(20.5,16)→(43.5,44)`
  - 右竖线 `(43.5,16)→(43.5,39)`，下端接向下箭头（V 形折线 `(37,39.5)→(43.5,46)→(50,39.5)`）
- 22px 托盘尺寸下仍能看出「N + 向下箭头」。

### 状态与动效

| 状态 | 触发条件（优先级从上到下） | 底色 | 动效 |
|---|---|---|---|
| 下载中 Active | 存在 Queued / Probing / Downloading 任务 | 品牌蓝 `#1D5FA8` | 8 帧循环（150ms），箭头部分上下跳动（偏移 0,2,3,4,4,3,2,1） |
| 完成闪现 CompletedFlash | 任务刚成功完成，持续 3 秒 | 绿 `#2E7D4F` | 无，3 秒后重新判定 |
| 错误 Error | 无活动任务且存在 Error 任务 | 红 `#A23A2C` | 无 |
| 暂停 Paused | 无活动、无错误且存在 Paused 任务 | 灰 `#6B7177` | 无 |
| 空闲 Idle | 其他 | 品牌蓝 `#1D5FA8` | 无（静态） |

- 图标颜色使用固定品牌色，不随界面深浅主题变化，保证托盘可辨识度。
- 托盘提示文字：下载中显示 `NeatDM · 正在下载 N 项`，否则保持原文案。
- 窗口图标、通知图标使用同一造型的静态空闲版本。
- 任务完成时（`taskFinished(id, true)`）设置完成闪现截止时间；用单次定时器在到期后重新判定状态。
- `updateTrayIcon()` 根据状态启动/停止 150ms 定时器并刷新图标；状态未变化时不重复 `setIcon`。

### 托盘右键菜单标题

- 菜单顶部插入 `QWidgetAction`：16px 应用图标 + `NeatDM` 文本（objectName `trayMenuHeaderTitle`，加粗），不可点击（`WA_TransparentForMouseEvents`），后接分隔线，再接原有菜单项。

## 二、深色主题与跟随系统

### 主题令牌

`Theme` 命名空间颜色从 `extern const QColor` 改为可变的 `extern QColor`，由 `Theme::setMode` 更新；所有自绘代码（标题栏、委托、按钮、状态栏等）继续读取同一组变量，重绘即生效。

新增/调整 API：

- `enum class Theme::Mode { System, Light, Dark }`
- `Theme::setMode(Mode)`：记录模式、解析当前应为浅色还是深色、更新令牌并重新应用
- `Theme::mode()` / `Theme::isDark()`
- `Theme::modeFromString(QString)` / `Theme::modeToString(Mode)`（配置值 `system` / `light` / `dark`）
- `Theme::apply(QApplication&)`：按当前令牌设置字体、`QPalette`、全局 QSS

深色令牌（与浅色暖灰方向一致的中性深色）：

| 令牌 | 浅色 | 深色 |
|---|---|---|
| Window | `#F4F3EF` | `#1B1D20` |
| Surface | `#FCFBF8` | `#23262A` |
| Ink | `#1E2226` | `#E6E8EA` |
| InkMuted | `#5C6268` | `#9CA3AA` |
| Accent | `#1D5FA8` | `#5B9BDD` |
| Danger | `#A23A2C` | `#E07B6C` |
| Hover | `#F0EEE8` | `#2B2F34` |
| Pressed | `#E6E3DB` | `#343940` |
| Track | `#E3E0D8` | `#3A4048` |
| Border | 墨 14% | 亮 14% |
| BorderStrong | 墨 25% | 亮 28% |
| SelectedRow | `#E1E8EE` | `#2A3948` |
| Divider | 墨 11% | 亮 10% |

- `styleSheet()` 中所有硬编码色值改为由当前令牌拼接生成（含主按钮 hover/pressed/disabled、禁用文字、滚动条、菜单、提示框等派生色）。
- 自绘代码里的硬编码色（标题栏按钮 hover/pressed/关闭、完成态颜色等）改为读取令牌或新增派生令牌（如 `CaptionHover`、`CaptionPressed`、`DangerPressed`、`Success`）。
- SVG 图标：`check.svg` 保持浅色描边（强调色底上通用）；`settings.svg`、`chevron-down.svg`、`chevron-up.svg` 增加深色变体（描边 `#9CA3AA`），QSS 按当前深浅选择 `:/icons/xxx_dark.svg`。

### 跟随系统

- 通过 D-Bus 调用桌面门户 `org.freedesktop.portal.Desktop` / `/org/freedesktop/portal/desktop` / `org.freedesktop.portal.Settings`：
  - `Read("org.freedesktop.appearance", "color-scheme")`：1 = 深色，2 = 浅色，0/其他 = 浅色。
  - 监听 `SettingChanged(namespace, key, value)`，当 `org.freedesktop.appearance` / `color-scheme` 变化且当前模式为 System 时重新应用主题。
- 门户不可用或调用失败时，回退为启动时平台调色板亮度判断（`QPalette::Window` 亮度 < 128 视为深色），之后不再动态跟随。
- 模式为 System 时只响应系统变化；手动选择 Light / Dark 时忽略系统信号。
- 切换主题后：调用 `QApplication::setPalette` + `setStyleSheet`，并刷新所有顶层窗口（`update()`），确保自绘区域立即重绘。

### 设置项与界面

- `Settings` 新增 `QString themeMode = "system"`，配置键 `ThemeMode`（`system` / `light` / `dark`）。
- 设置对话框「常规」页新增「外观」下拉框：跟随系统 / 浅色 / 深色。
- 启动流程：`Settings::load()` 之后调用 `Theme::setMode(...)` + `Theme::apply(app)`，再创建窗口。
- 设置保存后（`Settings::changed`）重新应用主题，立即生效。

## 三、下载完成后校验 MD5 / SHA-256

### 设置与输入

- `Settings` 新增 `bool verifyHash = true`，配置键 `VerifyHash`，默认开启。
- 设置对话框「下载」页新增复选框「下载完成后校验 MD5 / SHA-256」，默认勾选。
- 新建下载对话框新增「校验值」输入框（等宽字体，可选），占位提示「可选：MD5（32 位）或 SHA-256（64 位）」：
  - 去除空白、冒号、`0x` 前缀并转小写后：32 位十六进制识别为 MD5，64 位识别为 SHA-256；
  - 非空且长度/字符不合法时，点击「开始下载」弹出警告并聚焦输入框，不关闭对话框。
- `DownloadRequest` 新增 `QString expectedHash`；`DownloadManager::addRequest` 解析后写入任务。

### 服务器摘要

- 仅在 **HTTP 200 完整响应**上捕获摘要，206 分段响应（含 `Range: bytes=0-0` 探测返回 206）不捕获，因为 `Content-MD5` 等描述的是局部实体，会造成误判：
  - 探测返回 200（服务器不支持分段）时从探测响应头捕获；
  - 非探测下载（单连接 / POST）在首个 200 响应头到达时捕获（`NetWorker` 发出 `digestHeaders(contentMd5, digest)` 信号，`DownloadManager` 在启动 worker 时连接；多分段 206 响应不触发）。
  - 因此可分段下载的任务默认没有服务器摘要，只能由用户手填期望值。
- 解析规则：
  - `Content-MD5`：Base64 解码 16 字节 → 32 位十六进制 MD5；
  - `Digest` / `Repr-Digest`：解析 `sha-256=...`（去掉可选冒号包裹的 Base64）→ 64 位十六进制 SHA-256；
  - 同时存在时优先 SHA-256。
- 仅在 `VerifyHash` 开启且任务没有用户期望值时，才把服务器摘要自动写入 `expectedHash` / `hashAlgorithm`；用户填写的优先。
- HLS 任务不解析服务器摘要，只支持用户填写的期望值。

### 任务字段（持久化到 tasks.json）

- `expectedHash`：规范化后的期望值（十六进制小写）
- `hashAlgorithm`：`MD5` / `SHA-256` / 空
- `md5`、`sha256`：计算得到的十六进制值
- `hashState`：`""`（未校验）/ `computing` / `verified` / `computed` / `mismatch`

### 执行流程

- 触发条件：任务文件成功落盘（普通下载与 HLS 合并完成路径统一走 `completeTask`；0 字节任务在探测完成路径同样处理）后：
  - 若 `verifyHash` 为假且任务没有用户期望值 → 跳过校验，直接完成；
  - 若 `verifyHash` 为假但用户手填了期望值 → 仍执行校验（用户显式要求）；
  - 否则进入校验：`statusDetail = "正在校验 MD5 / SHA-256…"`，`hashState = computing`，保持状态为已完成，启动后台哈希计算（`QtConcurrent::run` + `QFutureWatcher`，.pro 增加 `concurrent` 模块）。
- 后台计算：按 1 MiB 分块单遍读取目标文件，同时计算 MD5 和 SHA-256；读取失败视为校验失败。
- 计算完成（回到主线程，按任务 id 查任务，任务已删除则忽略）：
  - 写入 `md5`、`sha256`。
  - 有期望值：取对应算法结果比对（不区分大小写）：
    - 一致：`hashState = verified`，`statusDetail = "已完成 · SHA-256 校验通过"`（按算法），发 `taskFinished(id, true)`；
    - 不一致：`hashState = mismatch`，状态改为 Error，`errorText = "校验失败：SHA-256 不匹配（期望 …，实际 …）"`，`statusDetail` 同 `errorText`，发 `taskFinished(id, false)`；下载的文件保留在目标路径。
  - 无期望值：`hashState = computed`，`statusDetail = "已完成 · MD5 / SHA-256 已计算"`，发 `taskFinished(id, true)`。
  - 保存状态并发出 `tasksChanged`。
- 队列调度不受校验阻塞：落盘后立即 `schedule()` 启动下一个排队任务，完成通知在哈希计算结束后发出。
- 完成通知：校验通过/已计算时正文追加一行校验结果；`taskFinished(id, false)` 且 `hashState == mismatch` 时弹出「校验失败」系统通知。

### 校验中、校验失败与退出恢复

- 校验中（`status == Completed && hashState == computing`）：
  - 任务行状态列显示「校验中」（强调色，符号 `…`），百分比仍为 100%；
  - `hasPendingWork()` 将其视为未完成，`--headless --quit-when-done` 会等待校验结束；
  - 退出/崩溃后重启：`loadState` 发现 `Completed + computing` 的任务自动重新启动哈希计算，不会永久卡在「正在校验…」。
- 校验失败（`hashState == mismatch`，状态 Error）：
  - 文件保留在 `targetPath`；右键菜单提供「打开文件」「打开所在文件夹」「复制 MD5」「复制 SHA-256」「重新校验」「重新下载」；
  - 「重新校验」（以及双击/「继续」）对现有文件重新计算并比对，不重新下载；若文件已不存在则回退为重新下载；
  - 「重新下载」把任务重置为排队并从头下载，清除 `md5`/`sha256`/`hashState`（新文件按现有 `uniquePath` 规则命名，不覆盖旧文件）；
  - 删除确认将其视为已完成任务，可一并删除文件；`removeTask(deleteFile)` 对 mismatch 任务同样删除目标文件。
- 重新下载/续传路径：任何重新开始下载的任务都会清除旧的 `md5`/`sha256`/`hashState`，避免沿用上次结果。

### 查看与复制

- 任务行：校验中状态列显示「校验中」；校验失败按 Error 显示错误文字。
- 任务悬浮提示（ToolTipRole）追加：MD5、SHA-256、期望值与校验结果（存在时）。
- 任务右键菜单：已完成（含校验通过/已计算）任务有 MD5 时显示「复制 MD5」，有 SHA-256 时显示「复制 SHA-256」；mismatch 任务见上节。

## 涉及文件

- `neatdm-linux.pro`：`QT += concurrent`
- `resources/resources.qrc` + `resources/icons/*_dark.svg`
- `src/ui/theme.h/.cpp`
- `src/core/settings.h/.cpp`
- `src/ui/settingsdialog.cpp`
- `src/core/downloadrequest.h`
- `src/core/downloadtask.h/.cpp`
- `src/core/networker.h/.cpp`
- `src/core/downloadmanager.h/.cpp`
- `src/ui/adddialog.h/.cpp`
- `src/ui/downloadmodel.cpp`
- `src/ui/mainwindow.h/.cpp`
- `src/main.cpp`
- `README.md`

## 实施顺序

1. 托盘图标新造型 + 状态/动效 + 托盘菜单标题
2. 深色主题令牌化 + 跟随系统 + 设置项
3. 哈希校验（设置、新建对话框、探测摘要、后台计算、结果展示与通知）

## 验证方式

- 编译零警告。
- 托盘图标：检查各状态图标绘制正常（可临时导出 PNG 或截图验证）；托盘菜单标题显示图标与名称。
- 主题：设置中切换浅色 / 深色立即生效；系统深浅色切换（如可触发门户）时跟随模式实时变化；检查主要界面截图无明显对比度问题。
- 校验：
  - 测试服务器提供正确 / 错误摘要与无摘要场景，验证 `verified` / `mismatch` / `computed`；
  - 新建下载填写正确 / 错误 MD5、SHA-256；非法格式提示；
  - 关闭开关后不计算哈希；
  - 右键复制 MD5/SHA-256、悬浮提示显示；
  - 回归 `ws_client_test.py`、`hls_test.py`（运行前先关闭正在运行的程序）。
