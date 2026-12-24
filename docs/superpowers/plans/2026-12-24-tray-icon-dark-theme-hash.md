# 新托盘图标、深色主题与下载校验实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按设计文档实现 N+箭头托盘图标（含状态/动效与托盘菜单标题）、跟随系统的深色主题、下载完成后 MD5/SHA-256 校验。

**Architecture:** 托盘绘制与状态判定抽到独立 `ui/trayicon` 模块便于测试；`Theme` 命名空间颜色改为可变令牌并由 `Theme::setMode` 切换，QSS 由令牌拼接，系统深浅色经 D-Bus 门户监听；哈希校验在 `DownloadManager::completeTask` 落盘后通过 `QtConcurrent` 后台单遍计算，结果持久化到任务并驱动状态、通知与右键菜单。

**Tech Stack:** Qt 5.15（Widgets/Gui/Network/DBus/Concurrent）、C++17、qmake、OpenSSL libcrypto。

**Spec:** `docs/superpowers/specs/2026-12-24-tray-icon-dark-theme-hash-design.md`

## Global Constraints

- 所有界面文案、注释使用中文。
- 编译零警告（`-Wall -Wextra`）。
- 托盘图标颜色固定：下载中/空闲 `#1D5FA8`、完成闪现 `#2E7D4F`、错误 `#A23A2C`、暂停 `#6B7177`，字形 `#FCFBF8`。
- 深色令牌按设计文档表格取值；`ThemeMode` 配置值 `system` / `light` / `dark`，默认 `system`。
- `VerifyHash` 配置键默认 `true`；期望值只接受 32 位（MD5）或 64 位（SHA-256）十六进制。
- 服务器摘要仅在 HTTP 200 完整响应捕获，206 不捕获。
- 推送 GitHub 时不添加 Claude 署名，使用仓库本地配置的 GitHub 账户身份。
- 运行测试前先关闭正在运行的 NeatDM（占用 10007 端口）；测试用临时 `HOME`/`XDG_*` 目录，结束后清理并重启正式程序。

## Review Focus

1. 206 探测响应带 `Content-MD5`：必须被忽略，不能把 1 字节局部摘要当整文件期望值。
2. 关闭 `VerifyHash` 时服务器摘要不得写入任务；但用户手填的期望值仍要校验。
3. 校验中退出/崩溃/`--headless --quit-when-done`：重启自动继续校验、headless 等待校验完成，不能永久停在「校验中」。
4. mismatch 任务的后续操作：打开文件/文件夹、复制哈希、重新校验（文件不存在回退重新下载）、重新下载（清旧状态）、删除时删文件。
5. 主题切换时自绘控件（标题栏按钮、委托完成/错误色、状态点）与已打开对话框立即重绘，深色下无明显低对比；`check.svg` 在两种主题下可见。

---

### Task 1: 托盘图标模块 `trayicon`

**Files:**
- Create: `src/neatdm-linux/src/ui/trayicon.h`, `src/neatdm-linux/src/ui/trayicon.cpp`
- Create: `tests/tray_icon_test.cpp`
- Modify: `src/neatdm-linux/neatdm-linux.pro`

**Interfaces:**
- Produces:
  - `enum class TrayState { Active, CompletedFlash, Error, Paused, Idle };`
  - `TrayState trayStateFor(bool active, bool flash, bool error, bool paused);` 优先级 Active > CompletedFlash > Error > Paused > Idle
  - `QIcon makeTrayIcon(int phase = -1, TrayState state = TrayState::Idle);` phase<0 静态，0..7 动画帧；Active 时箭头偏移 `{0,2,3,4,4,3,2,1}`
  - `QString trayTooltip(bool active, int activeCount);` 下载中 `NeatDM · 正在下载 N 项`，否则 `NeatDM · Neat Download Manager for Linux`

- [ ] **Step 1: 写失败测试** `tests/tray_icon_test.cpp`：断言状态优先级 5 组（含全 false → Idle）、`makeTrayIcon(0, Active).cacheKey() != makeTrayIcon(4, Active).cacheKey()`、不同状态 cacheKey 不同、`trayTooltip(true, 2) == "NeatDM · 正在下载 2 项"`、`trayTooltip(false, 0)` 为默认文案。
- [ ] **Step 2: 编译运行确认失败**（参照 `tests/pause_resume_test.cpp` 头部的 moc/g++ 方式，链接 `Qt5Widgets Qt5Gui Qt5Core`，加入 `trayicon.cpp`）：FAIL 未定义符号。
- [ ] **Step 3: 实现** `trayicon.h/.cpp`：64×64 圆角方块（半径 14）+ 白色 N（左竖 `(20.5,16)-(20.5,44)`、斜线 `(20.5,16)-(43.5,44)`、右竖 `(43.5,16)-(43.5,39)`）+ 向下箭头折线 `(37,39.5)-(43.5,46)-(50,39.5)`；Active 时箭头及右竖下段按帧偏移；状态底色按 Global Constraints；`.pro` 加入文件。
- [ ] **Step 4: 运行测试确认通过**；`cd build && qmake ../neatdm-linux.pro && make -j4` 零警告。
- [ ] **Step 5: Commit** `feat: add N-arrow tray icon module with state priority`

### Task 2: 主窗口接入新托盘图标、状态动效与托盘菜单标题

**Files:**
- Modify: `src/neatdm-linux/src/ui/mainwindow.h`, `src/neatdm-linux/src/ui/mainwindow.cpp`

**Interfaces:**
- Consumes: Task 1 的 `TrayState`、`trayStateFor`、`makeTrayIcon`、`trayTooltip`。
- Produces: `MainWindow::updateTrayIcon()` 使用新模块；`MainWindow::makeAppIcon()` 删除或改为调用 `makeTrayIcon()` 静态空闲图标。

- [ ] **Step 1:** 用 `makeTrayIcon()` 替换 `makeAppIcon`（窗口图标、通知图标、托盘初始图标）；新增成员 `qint64 m_trayFlashUntil = 0;`，在 `taskFinished(id, ok)` 且 `ok` 时置 `now + 3000` 并启动单次定时器到期调用 `updateTrayIcon()`。
- [ ] **Step 2:** `updateTrayIcon()` 统计 active/error/paused，计算 `flash = m_trayFlashUntil > now`，调 `trayStateFor`；Active 时 150ms 定时器逐帧刷新（`phase` 0..7），其他状态停定时器；`m_tray->setToolTip(trayTooltip(...))`；仅在图标 key/状态变化时 `setIcon`。
- [ ] **Step 3:** `setupTray()` 菜单顶部加 `QWidgetAction`：16px `makeTrayIcon()` 图标 + `NeatDM`（objectName `trayMenuHeaderTitle`），`WA_TransparentForMouseEvents`，后接分隔线。
- [ ] **Step 4:** 编译；启动程序（临时 HOME 或正式环境）确认无崩溃、托盘图标正常；`xprop` 确认窗口正常。可临时导出各状态 PNG 人工检查后删除。
- [ ] **Step 5: Commit** `feat: animate new tray icon by state and add tray menu header`

### Task 3: 主题令牌化与深色主题

**Files:**
- Modify: `src/neatdm-linux/src/ui/theme.h`, `src/neatdm-linux/src/ui/theme.cpp`, `src/neatdm-linux/src/ui/mainwindow.cpp`（标题栏按钮/完成色硬编码）
- Create: `src/neatdm-linux/resources/icons/settings_dark.svg`, `chevron-down_dark.svg`, `chevron-up_dark.svg`
- Modify: `src/neatdm-linux/resources/resources.qrc`
- Create: `tests/theme_test.cpp`

**Interfaces:**
- Produces:
  - `enum class Theme::Mode { System, Light, Dark };`
  - `Theme::setMode(Mode)`, `Theme::mode()`, `Theme::isDark()`, `Theme::modeFromString(const QString&)`, `Theme::modeToString(Mode)`
  - 新增令牌：`Success`（浅 `#2E7D4F` / 深 `#4CAF7A`）、`CaptionHover`、`CaptionPressed`、`DangerPressed`、`AccentHover`、`AccentPressed`、`AccentDisabled`、`InkDisabled`
  - `Theme::apply(QApplication&)` 按当前令牌设置字体、QPalette、QSS。

- [ ] **Step 1:** 写 `tests/theme_test.cpp`：`modeFromString/modeToString` 往返；`setMode(Light)` 后 `Window == #F4F3EF`、`styleSheet()` 含 `#F4F3EF`；`setMode(Dark)` 后 `Window == #1B1D20`、`Ink == #E6E8EA`、`Accent == #5B9BDD`、QSS 含 `#1B1D20` 且不含 `#F4F3EF`；`isDark()` 正确。
- [ ] **Step 2:** 编译运行确认失败。
- [ ] **Step 3:** 实现：`theme.h` 颜色改 `extern QColor`；`theme.cpp` 定义浅/深两套令牌表，`setMode` 更新令牌并（若 QApplication 存在）重新 `apply`；`styleSheet()` 全部由令牌拼接（含 hover/pressed/disabled、滚动条、菜单、ToolTip、QMessageBox、图标路径按 `isDark()` 选择 `_dark.svg`）；新增 3 个深色 SVG 并在 qrc 注册。
- [ ] **Step 4:** `mainwindow.cpp` 标题栏按钮颜色（`#8A3024`、`#DEDBD5`、`#E7E5E0`、`Theme::Surface` 文字）改读令牌；委托完成色与模型 ForegroundRole 硬编码改 `Theme::Success` / `Theme::Danger`。
- [ ] **Step 5:** 运行 `theme_test` 通过；编译零警告；临时以 `Theme::setMode(Dark)` 截图检查主要界面后移除临时改动。
- [ ] **Step 6: Commit** `feat: tokenize theme and add dark palette`

### Task 4: 跟随系统与设置项

**Files:**
- Modify: `src/neatdm-linux/src/ui/theme.cpp`（系统监听）、`src/neatdm-linux/src/core/settings.h/.cpp`、`src/neatdm-linux/src/ui/settingsdialog.cpp`、`src/neatdm-linux/src/main.cpp`

**Interfaces:**
- Consumes: Task 3 的 `Theme::Mode`、`setMode`、`modeFromString`、`modeToString`、`apply`。
- Produces: `Settings::themeMode`（`QString`，默认 `"system"`，键 `ThemeMode`）；`Settings::verifyHash`（`bool`，默认 `true`，键 `VerifyHash`）。

- [ ] **Step 1:** `theme.cpp` 内建系统主题检测：`QDBusInterface("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings")` 调 `Read("org.freedesktop.appearance", "color-scheme")` 解析 uint（1 深色，2 浅色，0 浅色）；连接 `SettingChanged(QString,QString,QDBusVariant)`，仅 `mode()==System` 时重新应用；失败回退为首次启动平台 `QPalette::Window` 亮度 < 128 判定并缓存。`setMode(System)` 时解析当前系统值。
- [ ] **Step 2:** `Settings` 增字段与 load/save（`ThemeMode`、`VerifyHash`）；`settingsdialog.cpp`「常规」页加「外观」下拉框（跟随系统/浅色/深色，宽约 150px），`apply()` 保存；「下载」页加 `m_verifyHash` 复选框「下载完成后校验 MD5 / SHA-256」。
- [ ] **Step 3:** `main.cpp`：移除 `parser.process` 前的 `Theme::apply(app)`；在 `Settings::instance().load()` 后 `Theme::setMode(Theme::modeFromString(st.themeMode)); Theme::apply(app);` 并连接 `Settings::changed` 重新应用主题（同时更新托盘图标）。`MainWindow::onSettingsChanged`/SettingsDialog apply 后调用 `qApp->update()` 及顶层窗口刷新。
- [ ] **Step 4:** 编译；用 `dbus-send`/gdbus 验证门户读取；切换设置三选项确认立即生效；`theme_test` 仍通过。
- [ ] **Step 5: Commit** `feat: follow system color scheme and add appearance setting`

### Task 5: 哈希校验数据层与解析

**Files:**
- Modify: `src/neatdm-linux/src/core/downloadrequest.h`（`QString expectedHash;`）
- Modify: `src/neatdm-linux/src/core/downloadtask.h/.cpp`（`expectedHash`、`hashAlgorithm`、`md5`、`sha256`、`hashState` 及 JSON 往返）
- Create: `src/neatdm-linux/src/core/hashutils.h/.cpp`
- Create: `tests/hash_utils_test.cpp`
- Modify: `src/neatdm-linux/neatdm-linux.pro`

**Interfaces:**
- Produces (`hashutils.h`):
  - `struct ParsedHash { QString value; QString algorithm; };`（algorithm `"MD5"`/`"SHA-256"`/空）
  - `ParsedHash parseExpectedHash(const QString& input);` 去空白、冒号、`0x`，转小写；32 位十六进制→MD5，64 位→SHA-256，否则 value 空
  - `ParsedHash parseContentMd5(const QByteArray& header);` Base64 解码 16 字节→MD5
  - `ParsedHash parseDigestHeader(const QByteArray& digest, const QByteArray& reprDigest);` 取 `sha-256=` 值（去可选冒号）Base64→SHA-256；无则空
  - `struct FileHashes { QString md5; QString sha256; bool ok = false; };`
  - `FileHashes computeFileHashes(const QString& path);` 1 MiB 分块单遍 MD5+SHA-256
- Produces: `DownloadTask` 新字段持久化键同名 camelCase；`DownloadRequest::expectedHash`。

- [ ] **Step 1:** 写 `tests/hash_utils_test.cpp`：解析 32/64 位（含大写、空格、冒号）、非法值返回空；`Content-MD5` 用 `QByteArray("hello")` 的 MD5 Base64 验证；`Digest: sha-256=:<base64>:` 与 `Repr-Digest` 解析；临时文件写 `hello` 调 `computeFileHashes` 断言 `5d41402abc4b2a76b9719d911017c592` 与 `2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824`；不存在文件 `ok=false`；`DownloadTask` JSON 新字段往返。
- [ ] **Step 2:** 编译运行确认失败。
- [ ] **Step 3:** 实现 `hashutils`、任务字段与 JSON、`DownloadRequest` 字段；`.pro` 注册。
- [ ] **Step 4:** 运行测试通过；编译零警告。
- [ ] **Step 5: Commit** `feat: add hash parsing, file hashing and task fields`

### Task 6: 探测/下载响应摘要捕获与完成校验流水线

**Files:**
- Modify: `src/neatdm-linux/src/core/networker.h/.cpp`（新增信号 `void digestHeaders(const QByteArray& contentMd5, const QByteArray& digest, const QByteArray& reprDigest);`，仅在非探测 200 响应头处理时发出）
- Modify: `src/neatdm-linux/src/core/downloadmanager.h/.cpp`
- Modify: `src/neatdm-linux/neatdm-linux.pro`（`QT += concurrent`）
- Modify: `tests/testserver.py`（`/file/<name>` 支持 `digest=sha256|md5|bad-sha256|bad-md5` 返回对应 200 响应头，仅 200 响应）
- Create: `tests/hash_verify_test.cpp`

**Interfaces:**
- Consumes: Task 5 的 `hashutils`、任务字段、`Settings::verifyHash`。
- Produces:
  - `DownloadManager::startVerify(const QString& id)`：启动后台哈希计算并保存 `hashState=computing`
  - `DownloadManager::onVerifyDone(const QString& id, const FileHashes& hashes)`：比对/记录、设置状态、`saveState`、`tasksChanged`、`taskFinished`
  - `DownloadManager::redownloadTask(const QString& id)`：清 `md5/sha256/hashState` 后重新排队
  - 探测 200 响应经 `probeDone` 增加 `contentMd5`/`digest`/`reprDigest` 参数（或复用 digestHeaders 信号）在 `onProbeDone` 中解析并写入期望值（仅无用户期望值且 `verifyHash` 开启）

- [ ] **Step 1:** 写 `tests/hash_verify_test.cpp`（沿用 `pause_resume_test.cpp` 编译方式，加 `Qt5Concurrent`）：启动本地 testserver；场景：
  1. `digest=sha256` 下载后 `hashState == verified`、`sha256` 正确、`taskFinished(ok=true)`；
  2. `digest=bad-sha256` 后 `status == Error`、`hashState == mismatch`、`taskFinished(ok=false)`、目标文件存在；
  3. 无摘要无期望值 → `hashState == computed`、`md5/sha256` 正确；
  4. `verifyHash=false` 且无用户期望值 → `hashState` 为空、不计算哈希；
  5. `verifyHash=false` 但 `DownloadRequest.expectedHash` 正确 → `verified`；
  6. 用户期望值错误 → `mismatch`；
  7. 206 可分段下载（服务器同时带错误 Content-MD5）→ 忽略服务器摘要，`computed`；
  8. mismatch 后 `redownloadTask` → 清空哈希状态重新下载；
  9. `hasPendingWork()` 在校验中为 true。
- [ ] **Step 2:** 编译运行确认失败。
- [ ] **Step 3:** 实现 testserver 摘要参数与上述 DownloadManager 流水线：`completeTask` 落盘后按规则进入 `startVerify` 或直接完成；落盘后立即 `schedule()`；`loadState` 对 `Completed && computing` 任务重置并重新 `startVerify`；`hasPendingWork` 计入 computing；`resumeTask` 对 mismatch 文件存在时重新校验、否则重新下载并清旧哈希；`removeTask(deleteFile)` 对 mismatch 删除目标文件；`addRequest` 解析 `expectedHash`；探测 200 摘要写入期望值；非探测 200 通过 `digestHeaders` 写入期望值（仅 `verifyHash` 开启且无用户期望值）。
- [ ] **Step 4:** 运行测试全部通过；编译零警告。
- [ ] **Step 5: Commit** `feat: verify MD5/SHA-256 after download completes`

### Task 7: 校验相关界面、通知与文档

**Files:**
- Modify: `src/neatdm-linux/src/ui/adddialog.h/.cpp`（`m_hash` 输入框 + 格式校验）
- Modify: `src/neatdm-linux/src/ui/downloadmodel.cpp`（ToolTip 追加哈希信息；校验中状态文案）
- Modify: `src/neatdm-linux/src/ui/mainwindow.cpp`（状态列「校验中」、右键菜单复制哈希/重新校验/重新下载/打开文件、删除确认含 mismatch、校验失败通知、完成后通知正文追加结果）
- Modify: `README.md`
- Create: `tests/add_hash_test.cpp`（可选：AddDialog 校验函数单测，若逻辑抽为 `hashutils::parseExpectedHash` 可跳过独立测试）

**Interfaces:**
- Consumes: Task 5/6 的字段与 `DownloadManager::redownloadTask`、`hashutils`。

- [ ] **Step 1:** `AddDialog` 增「校验值」行（mono，占位「可选：MD5（32 位）或 SHA-256（64 位）」）；点击开始下载时用 `parseExpectedHash` 校验，非空且解析为空则 `QMessageBox::warning` 并聚焦；`request()` 填 `expectedHash`。
- [ ] **Step 2:** 模型/委托：`status == Completed && hashState == "computing"` 时状态列显示「校验中」（强调色符号 `…`）；ToolTip 追加 `MD5：…`、`SHA-256：…`、`期望值：…（MD5/SHA-256）`、`校验结果：…`。
- [ ] **Step 3:** 主窗口右键菜单：已完成或 mismatch 且有 md5/sha256 时加「复制 MD5」「复制 SHA-256」；mismatch 加「打开文件」「打开所在文件夹」「重新校验」（调用 `resumeTask`）、「重新下载」（`redownloadTask`）；`onRemove` 收集已完成文件路径时包含 mismatch；`taskFinished(id,false)` 且 `hashState == mismatch` 时发「校验失败」通知（标题+文件名+错误）；`taskFinished(id,true)` 完成通知正文按 `hashState` 追加「校验通过（算法）」或「MD5 / SHA-256 已计算」。
- [ ] **Step 4:** 更新 README 功能列表（新托盘图标与菜单标题、深色主题跟随系统、MD5/SHA-256 校验及设置项/配置键）。
- [ ] **Step 5:** 编译；`make` 后安装并重启正式程序；用临时 HOME 走一遍新建下载（正确/错误哈希）验证通知、右键菜单、tooltip；清理临时文件；回归 `ws_client_test.py`、`hls_test.py`（先关正式程序、重启 testserver、结束后重启正式程序并清理 `tests/tmp`、`__pycache__`）。
- [ ] **Step 6: Commit** `feat: show hash verification in UI and notifications`

## 验证清单

- `cd src/neatdm-linux/build && qmake ../neatdm-linux.pro && make -j4` 零警告。
- 新增 C++ 测试全部通过：`tray_icon_test`、`theme_test`、`hash_utils_test`、`hash_verify_test`。
- 回归：`tests/ws_client_test.py`（37 项）、`tests/hls_test.py`（34 项）。
- 界面截图检查浅色/深色、托盘图标各状态、设置页新增项。
- `./install.sh`、`./package.sh` 更新安装与发布包。
