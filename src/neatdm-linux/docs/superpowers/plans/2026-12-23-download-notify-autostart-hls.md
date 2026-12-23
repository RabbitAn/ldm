# 下载开始提示、开机自启与安装、HLS 嗅探下载 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 给 neatdm-linux 增加下载开始时的托盘通知、开机自启开关与安装/卸载脚本，以及兼容官方扩展 `6:hls` 消息的 HLS（m3u8）下载合并能力。

**Architecture:** 在现有 Qt5 工程上增量修改：`autostart` 小模块负责 XDG 自启文件；`DownloadManager` 新增 `taskAdded` 信号与 HLS 任务分支；新建 `HlsRunner`（QObject + QThread + 自建 QNAM，事件驱动）解析 m3u8、并发下载分片、AES-128 解密并合并；测试用 Python 测试服务器新增 `/hls/*` 端点，由 `tests/hls_test.py` 通过 WebSocket 驱动真实程序验证。

**Tech Stack:** Qt 5.15 (Core/Gui/Widgets/Network)、C++17、qmake、OpenSSL libcrypto（`-lcrypto`）、Python 3（测试）、bash（安装脚本）。

**Spec:** `src/neatdm-linux/docs/superpowers/specs/2026-12-23-download-notify-autostart-hls-design.md`

## Global Constraints

- 构建目录 `src/neatdm-linux/build`，命令 `cd src/neatdm-linux/build && qmake .. && make -j$(nproc)`，产物 `build/neatdm-linux`
- 仅新增系统库依赖 `libcrypto`（`LIBS += -lcrypto`），不引入其他依赖，不调用 ffmpeg
- 配置键名沿用 NDM：开机自启用 `AppAutoStart`；已有键名不变
- 项目目录当前不是 git 仓库：每个任务末尾的“提交”步骤仅在 `git rev-parse --git-dir` 成功时执行，否则跳过
- 测试产生的临时文件都放在 `tests/tmp/`，每次运行前用全新子目录；全部任务结束后清理 `tests/tmp` 并停止测试服务器
- 已有测试必须保持通过：`tests/ws_client_test.py`（30 项）、`tests/chrome_e2e.py`（14 项）、`tests/pause_resume_test.cpp`（8 项）及引擎下载回归
- 运行测试前先启动 `tests/testserver.py --port 18080`（日志重定向到 `tests/tmp/run1/server.log`）

## Review Focus

- m3u8 含 UTF-8 BOM、CRLF、注释行、未知标签（`#EXT-X-PROGRAM-DATE-TIME` 等）以及 `#EXT-X-KEY` 属性顺序变化时仍能正确解析（Task 4 的 `crlf.m3u8`、Task 7 的 `aes.m3u8` 覆盖）
- 播放列表本身 404/网络失败时任务进入 Error 且不再重试风暴（Task 6 的 `missing.m3u8` 用例）
- 分片首次返回 500 后重试成功，以及分片永久 404 重试 5 次后任务进入 Error（Task 6 的 `flaky.m3u8`、`badseg.m3u8` 用例）
- URL 基名为通用名（`master`/`index`/...）时文件名回退到清理后的描述（Task 6 的 `master.m3u8` 用例）
- 暂停 HLS 任务后进度停止，继续时跳过已完成分片不重复下载，完成后清理临时分片目录（Task 8 的 `hls_pause_test`）

---

### Task 1: 开机自启模块与设置项

**Files:**
- Create: `src/core/autostart.h`、`src/core/autostart.cpp`
- Modify: `src/core/settings.h`（`Settings` 类末尾 `bool minimizeToTray = true;` 后加 `bool autoStart = false;`）、`src/core/settings.cpp`（`load()`/`save()`）
- Modify: `src/ui/settingsdialog.h`（private 成员加 `QCheckBox* m_autoStart = nullptr;`）、`src/ui/settingsdialog.cpp`
- Modify: `neatdm-linux.pro`（SOURCES/HEADERS 加入 autostart.cpp/.h）
- Test: `tests/autostart_test.cpp`

**Interfaces:**
- Produces（`src/core/autostart.h`）：
  ```cpp
  QString autostartFilePath();   // QStandardPaths::ConfigLocation + "/autostart/neatdm-linux.desktop"
  bool isAutostartEnabled();     // 文件存在即 true
  bool setAutostartEnabled(bool on, const QString& exePath); // 写入或删除，成功返回 true
  ```
- `Settings::autoStart` 对应配置键 `AppAutoStart`

- [ ] **Step 1: Write the failing test** `tests/autostart_test.cpp`

```cpp
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <cstdio>
#include "core/autostart.h"
#include "core/settings.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NeatDM");
    QCoreApplication::setApplicationName("neatdm-linux");
    int fails = 0;
    auto check = [&](const char* n, bool c, const QString& d = QString()) {
        if (c) printf("  PASS  %s\n", n);
        else { ++fails; printf("  FAIL  %s  %s\n", n, qPrintable(d)); }
        fflush(stdout);
    };
    const QString exe = "/opt/test/neatdm-linux";
    check("默认未启用", !isAutostartEnabled());
    check("启用写入成功", setAutostartEnabled(true, exe));
    QFile f(autostartFilePath());
    check("自启文件存在", f.exists(), autostartFilePath());
    check("isAutostartEnabled 回显", isAutostartEnabled());
    if (f.open(QIODevice::ReadOnly)) {
        const QString c = QString::fromUtf8(f.readAll());
        check("Exec 行", c.contains(QStringLiteral("Exec=\"/opt/test/neatdm-linux\" --minimized")), c);
        check("Type 行", c.contains("Type=Application"));
        check("X-GNOME 行", c.contains("X-GNOME-Autostart-enabled=true"));
    }
    check("关闭删除成功", setAutostartEnabled(false, exe));
    check("删除后文件不存在", !QFile::exists(autostartFilePath()));
    check("删除后回显 false", !isAutostartEnabled());

    // Settings AppAutoStart 读写
    Settings& st = Settings::instance();
    st.autoStart = true;
    st.save();
    st.autoStart = false;
    st.load();
    check("Settings 读取 AppAutoStart=true", st.autoStart);
    printf("结果: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp
g++ -std=c++17 -fPIC -I src/neatdm-linux/src $(pkg-config --cflags Qt5Core) tests/autostart_test.cpp src/neatdm-linux/src/core/autostart.cpp src/neatdm-linux/src/core/settings.cpp $(pkg-config --libs Qt5Core) -o tests/tmp/autostart_test
```
Expected: FAIL（`autostart.h` 不存在或 `autostart.cpp` 不存在）

- [ ] **Step 3: Implement `src/core/autostart.h/.cpp`**

`.desktop` 内容固定为：
```
[Desktop Entry]
Type=Application
Name=Neat Download Manager for Linux
Exec="<exePath>" --minimized
Terminal=false
X-GNOME-Autostart-enabled=true
```
`setAutostartEnabled(true, ...)` 先 `QDir().mkpath(QFileInfo(autostartFilePath()).absolutePath())` 再写文件；`false` 时若文件存在则 `QFile::remove`。已存在且内容相同时仍返回 true。

- [ ] **Step 4: Settings 增加 `autoStart`**

`settings.h` 加 `bool autoStart = false; // AppAutoStart：开机自启`；`load()` 加 `autoStart = s.value("AppAutoStart", autoStart).toBool();`；`save()` 加 `s.setValue("AppAutoStart", autoStart);`。`neatdm-linux.pro` 加入 `src/core/autostart.cpp` 与 `src/core/autostart.h`。

- [ ] **Step 5: Run test to verify it passes**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp/t_auto/config
XDG_CONFIG_HOME=$PWD/tests/tmp/t_auto/config tests/tmp/autostart_test
```
Expected: 全部 PASS（需要重新编译，编译命令见 Step 2）

- [ ] **Step 6: 设置对话框加复选框**

`settingsdialog.cpp`：在 `m_tray` 之后创建
```cpp
m_autoStart = new QCheckBox(QStringLiteral("开机自动启动（最小化到托盘）"), this);
m_autoStart->setChecked(isAutostartEnabled());
```
加入 `extBox` 布局（放在 `m_tray` 之后）；`apply()` 中加
```cpp
st.autoStart = m_autoStart->isChecked();
setAutostartEnabled(st.autoStart, QCoreApplication::applicationFilePath());
```
并 `#include <QCoreApplication>` 与 `#include "core/autostart.h"`。构建：`cd src/neatdm-linux/build && make -j8`，Expected: 无错误。

- [ ] **Step 7: Commit**（仅 git 仓库）
```bash
git add src/core/autostart.h src/core/autostart.cpp src/core/settings.h src/core/settings.cpp src/ui/settingsdialog.h src/ui/settingsdialog.cpp neatdm-linux.pro tests/autostart_test.cpp
git commit -m "feat: add autostart module and setting"
```

---

### Task 2: 安装/卸载脚本与图标

**Files:**
- Create: `resources/neatdm-linux.svg`、`install.sh`、`uninstall.sh`
- Modify: `README.md`（新增“安装 / 卸载 / 开机自启”一节）

**Interfaces:**
- 环境变量：`PREFIX=${PREFIX:-$HOME/.local}`、`DATA_DIR=${XDG_DATA_HOME:-$HOME/.local/share}`、`CONFIG_DIR=${XDG_CONFIG_HOME:-$HOME/.config}`、`DESTDIR=${DESTDIR:-}`
- 安装目标（均带 `$DESTDIR` 前缀）：
  - `$PREFIX/bin/neatdm-linux`
  - `$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg`
  - `$DATA_DIR/applications/neatdm-linux.desktop`
  - `$CONFIG_DIR/autostart/neatdm-linux.desktop`
- `.desktop` 中 `Exec` 写最终路径 `$PREFIX/bin/neatdm-linux`（不带 `$DESTDIR`）；自启文件 `Exec="$PREFIX/bin/neatdm-linux" --minimized`

- [ ] **Step 1: 写图标 `resources/neatdm-linux.svg`**

64×64 viewBox：`<rect x="4" y="4" width="56" height="56" rx="12" fill="#2D6CD6"/>` + 白色下箭头多边形（与 `MainWindow::makeAppIcon` 一致：点 `32,14 46,32 37,32 37,44 27,44 27,32 18,32`）+ `<rect x="18" y="48" width="28" height="4" fill="#fff"/>`。

- [ ] **Step 2: 写 `install.sh`**（`#!/usr/bin/env bash`，`set -euo pipefail`）

步骤：定义变量；若 `build/neatdm-linux` 不存在则 `(cd build && { [ -f Makefile ] || qmake ..; } && make -j"$(nproc)")`；`install -Dm755 build/neatdm-linux "$DESTDIR$PREFIX/bin/neatdm-linux"`；`install -Dm644 resources/neatdm-linux.svg "$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg"`；写应用菜单 `.desktop`：
```
[Desktop Entry]
Type=Application
Name=Neat Download Manager for Linux
Comment=兼容 NDM 浏览器扩展的下载器
Exec=<PREFIX>/bin/neatdm-linux
Icon=neatdm-linux
Terminal=false
Categories=Network;FileTransfer;
StartupNotify=true
```
写自启 `.desktop`（与 Task 1 相同格式，路径为 `<PREFIX>/bin/neatdm-linux`）；最后打印安装路径和卸载命令 `uninstall.sh`。

- [ ] **Step 3: 写 `uninstall.sh`**（同样的变量规则，`rm -f` 四个文件，不删配置/下载/临时数据），`chmod +x install.sh uninstall.sh`。

- [ ] **Step 4: 测试安装与卸载**

```bash
cd /home/Computer/ndm-re/src/neatdm-linux
rm -rf tests/tmp/t_inst && mkdir -p tests/tmp/t_inst
DESTDIR=$PWD/tests/tmp/t_inst XDG_DATA_HOME=$PWD/tests/tmp/t_inst/data XDG_CONFIG_HOME=$PWD/tests/tmp/t_inst/config bash install.sh
find tests/tmp/t_inst -type f | sort
grep -h '^Exec=' tests/tmp/t_inst/data/applications/neatdm-linux.desktop tests/tmp/t_inst/config/autostart/neatdm-linux.desktop
DESTDIR=$PWD/tests/tmp/t_inst XDG_DATA_HOME=$PWD/tests/tmp/t_inst/data XDG_CONFIG_HOME=$PWD/tests/tmp/t_inst/config bash uninstall.sh
find tests/tmp/t_inst -type f | wc -l
```
Expected: 安装后恰好 4 个文件（`$DESTDIR$HOME/.local/bin/neatdm-linux`、`data/icons/.../neatdm-linux.svg`、`data/applications/neatdm-linux.desktop`、`config/autostart/neatdm-linux.desktop`）；两条 `Exec=` 分别为 `Exec=/home/Computer/.local/bin/neatdm-linux` 和 `Exec="/home/Computer/.local/bin/neatdm-linux" --minimized`；卸载后文件数为 0。

- [ ] **Step 5: README 增加安装/卸载/自启说明**（`./install.sh`、`./uninstall.sh`、设置里的开机自启复选框）。

- [ ] **Step 6: Commit**（仅 git 仓库）`git add resources install.sh uninstall.sh README.md && git commit -m "feat: add install and uninstall scripts"`

---

### Task 3: 下载开始托盘通知

**Files:**
- Modify: `src/core/downloadmanager.h`（signals 区）、`src/core/downloadmanager.cpp`（`addRequest` 末尾）
- Modify: `src/ui/mainwindow.h`、`src/ui/mainwindow.cpp`
- Modify: `src/main.cpp`
- Test: `tests/notify_test.cpp`

**Interfaces:**
- Produces：`DownloadManager::taskAdded(const QString& id)`，在 `addRequest()` 执行 `schedule()` 之后发出（`id` 为新任务 ID）
- Consumes：`MainWindow::m_tray`（`setupTray()` 已创建）

- [ ] **Step 1: Write the failing test** `tests/notify_test.cpp`

```cpp
#include <QCoreApplication>
#include <QTimer>
#include <cstdio>
#include "core/downloadmanager.h"
#include "core/settings.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NeatDM");
    QCoreApplication::setApplicationName("neatdm-linux");
    Settings::instance().load();
    DownloadManager mgr;
    int got = 0; QString gotId;
    QObject::connect(&mgr, &DownloadManager::taskAdded, [&](const QString& id) { ++got; gotId = id; });
    DownloadRequest req;
    req.url = QStringLiteral("http://127.0.0.1:18080/file/notify.bin?size=50000&seed=1");
    req.directory = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    const QString id = mgr.addRequest(req);
    printf("addRequest id=%s taskAdded=%d match=%d\n", qPrintable(id), got, gotId == id);
    return (got == 1 && gotId == id && !id.isEmpty()) ? 0 : 1;
}
```
（`QTimer::singleShot(0, &app, &QCoreApplication::quit)` 不必加：程序不进入事件循环直接返回；若实现后 `schedule()` 内立即启动线程，析构函数会等待线程退出。）

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re
mkdir -p tests/tmp/t_notify/config/NeatDM/neatdm-linux tests/tmp/t_notify/data tests/tmp/t_notify/cache tests/tmp/t_notify/out
printf '[General]\nDownloadDirectory=%s\nTempDirectory=%s\n' "$PWD/tests/tmp/t_notify/out" "$PWD/tests/tmp/t_notify/cache/temp" > tests/tmp/t_notify/config/NeatDM/neatdm-linux/config.ini
moc-qt5 src/neatdm-linux/src/core/downloadmanager.h -o tests/tmp/moc_downloadmanager.cpp
moc-qt5 src/neatdm-linux/src/core/networker.h -o tests/tmp/moc_networker.cpp
moc-qt5 src/neatdm-linux/src/core/settings.h -o tests/tmp/moc_settings.cpp
g++ -std=c++17 -fPIC -I src/neatdm-linux/src -I tests/tmp $(pkg-config --cflags Qt5Core Qt5Network) tests/notify_test.cpp tests/tmp/moc_downloadmanager.cpp tests/tmp/moc_networker.cpp tests/tmp/moc_settings.cpp src/neatdm-linux/src/core/downloadmanager.cpp src/neatdm-linux/src/core/downloadtask.cpp src/neatdm-linux/src/core/networker.cpp src/neatdm-linux/src/core/ratelimiter.cpp src/neatdm-linux/src/core/settings.cpp src/neatdm-linux/src/core/urlutils.cpp $(pkg-config --libs Qt5Core Qt5Network) -o tests/tmp/notify_test
XDG_CONFIG_HOME=$PWD/tests/tmp/t_notify/config XDG_DATA_HOME=$PWD/tests/tmp/t_notify/data XDG_CACHE_HOME=$PWD/tests/tmp/t_notify/cache TEST_OUT=$PWD/tests/tmp/t_notify/out QT_QPA_PLATFORM=offscreen tests/tmp/notify_test
```
Expected: 编译失败（`taskAdded` 不是 `DownloadManager` 成员）

- [ ] **Step 3: Implement `taskAdded`**

`downloadmanager.h` signals 区加 `void taskAdded(const QString& id);`；`addRequest()` 末尾 `schedule(); emit taskAdded(t.id); return t.id;`。

- [ ] **Step 4: Run test to verify it passes**（先启动测试服务器 `cd tests && mkdir -p tmp/run1 && (nohup python3 testserver.py --port 18080 > tmp/run1/server.log 2>&1 &)`；重跑 Step 2 的编译与运行命令）Expected: `taskAdded=1 match=1`，退出码 0

- [ ] **Step 5: MainWindow 托盘通知**

`mainwindow.h` private slots 加 `void onTaskAdded(const QString& id);`。`mainwindow.cpp` 构造函数（`connect(m_mgr, &DownloadManager::tasksChanged, ...)` 附近）加：
```cpp
connect(m_mgr, &DownloadManager::taskAdded, this, &MainWindow::onTaskAdded);
```
实现：
```cpp
void MainWindow::onTaskAdded(const QString& id)
{
    if (!m_tray || !QSystemTrayIcon::supportsMessages())
        return;
    const DownloadTask* t = m_mgr->findTask(id);
    if (!t)
        return;
    QString body = t->fileName;
    if (t->size > 0)
        body += QStringLiteral("（%1）").arg(Fmt::size(t->size));
    m_tray->showMessage(QStringLiteral("已添加下载"), body, makeAppIcon(), 4000);
}
```
`setupTray()` 中（`m_tray->show();` 之前）加：
```cpp
connect(m_tray, &QSystemTrayIcon::messageClicked, this, [this]() {
    showNormal();
    raise();
    activateWindow();
});
```

- [ ] **Step 6: main.cpp 调整顺序**

把 `--add`/位置参数的 `mgr.addRequest(req)` 移到 GUI 分支里 `MainWindow w(&mgr, &server);` 之后、`w.show()` 之前；`--headless` 分支保持先加任务再进入 `app.exec()`。即结构为：
```cpp
mgr.loadState();
if (parser.isSet(headlessOpt)) {
    if (!addUrl.isEmpty()) { /* 现有 addRequest 代码 */ }
    if (parser.isSet(quitOpt)) { /* 现有 quit-when-done 逻辑 */ }
    return app.exec();
}
MainWindow w(&mgr, &server);
if (!addUrl.isEmpty()) { /* 同一段 addRequest 代码 */ }
```
（用局部 lambda `auto addFromCli = [&]() { ... };` 避免重复。）

- [ ] **Step 7: 验证 GUI 路径**

`cd src/neatdm-linux/build && make -j8` 成功；用 `--screenshot` + 延迟 WebSocket 请求（参考既有动态添加测试）确认截图表格出现新任务行且程序不崩溃。

- [ ] **Step 8: Commit**（仅 git 仓库）

---

### Task 4: 测试服务器 HLS 端点

**Files:**
- Modify: `tests/testserver.py`

**Interfaces:**
- Produces（`tests/testserver.py` 可 `import` 的期望函数，均返回 `bytes`）：
  - `hls_plain_expected()`、`hls_master_expected()`、`hls_crlf_expected()`、`hls_aes_expected()`、`hls_byrange_expected()`、`hls_fmp4_expected()`、`hls_slow_expected()`、`hls_flaky_expected()`
- 端点（相对路径全部基于请求的播放列表 URL 解析）：
  - `/hls/plain.m3u8`：4 个分片 `plain-0.ts`..`plain-3.ts`（各 60000 字节，`make_content(60000, 100+i)`），`#EXT-X-MEDIA-SEQUENCE:0`，`#EXT-X-ENDLIST`
  - `/hls/master.m3u8`：两个 `#EXT-X-STREAM-INF`：`BANDWIDTH=500000` → `low.m3u8`（2 段 `low-0.ts`/`low-1.ts`，40000 字节，seed 300+i）、`BANDWIDTH=2000000` → `high.m3u8`（2 段 `high-0.ts`/`high-1.ts`，40000 字节，seed 200+i）。`hls_master_expected()` = high 两段拼接
  - `/hls/crlf.m3u8`：UTF-8 BOM 开头、CRLF 换行、含注释 `# comment`、未知标签 `#EXT-X-PROGRAM-DATE-TIME:2026-01-01T00:00:00Z`、空行，2 段 `crlf-0.ts`/`crlf-1.ts`（30000 字节，seed 900+i）
  - `/hls/aes.m3u8`：`#EXT-X-MEDIA-SEQUENCE:5`；`#EXT-X-KEY:METHOD=AES-128,URI="key.bin",IV=0x0f0e0d0c0b0a09080706050403020100` 后接 `aes-0.ts`、`aes-1.ts`（30000 字节，seed 400+i）；然后 `#EXT-X-KEY:URI="key.bin",METHOD=AES-128`（无 IV，属性顺序交换）后接 `aes-2.ts`（30000 字节，seed 402）。密钥 `key.bin` = 字节 `00 01 02 ... 0f`（16 字节）；`aes-2.ts` 的 IV = 序号 7 的 16 字节大端（`00...0007`）。分片内容为对应明文经 `openssl enc -aes-128-cbc -K <keyhex> -iv <ivhex>`（PKCS7）加密后的密文
  - `/hls/byrange.m3u8`：单资源 `all.ts`（90000 字节，seed 500），3 个分片 `#EXT-X-BYTERANGE:30000@0`、`#EXT-X-BYTERANGE:30000`（相对偏移，接上一段末尾）、`#EXT-X-BYTERANGE:30000`，URI 均为 `all.ts`
  - `/hls/fmp4.m3u8`：`#EXT-X-MAP:URI="init.mp4"`（1024 字节，seed 600），2 段 `fmp4-0.m4s`/`fmp4-1.m4s`（40000 字节，seed 610+i）；期望 = init + 两段
  - `/hls/slow.m3u8`：6 段 `slow-0.ts`..`slow-5.ts`（各 150000 字节，seed 700+i，`rate=80000` 字节/秒限速发送）
  - `/hls/flaky.m3u8`：2 段 `flaky-0.ts`/`flaky-1.ts`（30000 字节，seed 800+i）；`flaky-0.ts` 首次请求返回 500，第二次起正常（模块级 dict + `LOCK` 计数）
  - `/hls/badseg.m3u8`：2 段，`bad-0.ts` 恒返回 404，`bad-1.ts` 正常（seed 820+i，30000 字节）
  - 数据端点：`/hls/<name>` 按上表返回；`/hls/key.bin` 返回密钥；`badseg` 用 `/hls/bad-0.ts` 404。`/hls/<name>` 可带 `?rate=N` 走 `_send_content` 的限速（`slow-*` 默认 rate=80000）
- 日志沿用现有 `_log()` 输出

- [ ] **Step 1: 在 `tests/testserver.py` 中添加常量、期望函数与 `_hls()` 处理器**

在 `make_content`/`content_sha256` 之后加：
```python
HLS_KEY = bytes(range(16))
HLS_KEY_HEX = HLS_KEY.hex()
HLS_AES_IV1_HEX = "0f0e0d0c0b0a09080706050403020100"

def _aes_encrypt(data: bytes, iv_hex: str) -> bytes:
    import subprocess
    p = subprocess.run(["openssl", "enc", "-aes-128-cbc", "-K", HLS_KEY_HEX, "-iv", iv_hex],
                       input=data, capture_output=True, check=True)
    return p.stdout
```
（期望函数按上表用 `make_content` 与 `_aes_encrypt` 计算明文拼接结果。）

- [ ] **Step 2: 接入 `do_GET`**

`do_GET` 中在 `elif p == "/page":` 之前加 `elif p.startswith("/hls/"): self._hls(u, q)`；`_hls` 内：`.m3u8` 返回文本（`text/plain`，`Content-Length`），`key.bin` 返回 `application/octet-stream` 16 字节，`flaky-0.ts` 首次 500（`Content-Length: 0`）后正常，`bad-0.ts` 恒 404，其余数据按表返回（`slow-*` 用 `_send_content(150000, 700+i, rate=80000)`）。

- [ ] **Step 3: 验证端点**

```bash
cd /home/Computer/ndm-re/tests && mkdir -p tmp/run1 && (nohup python3 testserver.py --port 18080 > tmp/run1/server.log 2>&1 &) ; sleep 0.6
python3 - <<'EOF'
import urllib.request, testserver as ts
base = "http://127.0.0.1:18080"
def get(p): return urllib.request.urlopen(base + p, timeout=5).read()
assert b"#EXTM3U" in get("/hls/plain.m3u8")
assert get("/hls/plain-0.ts") == ts.make_content(60000, 100)
assert get("/hls/key.bin") == ts.HLS_KEY
assert b"BANDWIDTH=2000000" in get("/hls/master.m3u8")
assert b"\r\n" in get("/hls/crlf.m3u8")
assert b"EXT-X-BYTERANGE" in get("/hls/byrange.m3u8")
assert b"EXT-X-MAP" in get("/hls/fmp4.m3u8")
try:
    get("/hls/bad-0.ts"); assert False
except urllib.error.HTTPError as e:
    assert e.code == 404
try:
    get("/hls/flaky-0.ts"); assert False
except urllib.error.HTTPError as e:
    assert e.code == 500
assert get("/hls/flaky-0.ts") == ts.make_content(30000, 800)
assert get("/hls/aes-0.ts") != ts.make_content(30000, 400)
print("HLS server OK")
EOF
```
Expected: `HLS server OK`

- [ ] **Step 4: Commit**（仅 git 仓库）

---

### Task 5: HLS 数据模型与持久化

**Files:**
- Modify: `src/core/downloadtask.h`、`src/core/downloadtask.cpp`
- Test: `tests/task_json_test.cpp`

**Interfaces:**
- Produces：
  ```cpp
  struct HlsPart {
      QString url;
      qint64 rangeStart = -1;   // EXT-X-BYTERANGE 起始（含），-1 表示整段
      qint64 rangeEnd = -1;     // 结束（含）
      QString keyUri;           // 空 = 不加密；AES-128 密钥绝对地址
      QByteArray iv;            // 16 字节；空 = 用 seq 作为 IV
      qint64 seq = 0;           // 媒体序号
      bool init = false;        // EXT-X-MAP 初始化段
      qint64 size = -1;         // 完成后写入的字节数
      QJsonObject toJson() const;
      static HlsPart fromJson(const QJsonObject& o);
  };
  ```
  `DownloadTask` 新增成员：`QList<HlsPart> hlsParts; bool hlsParsed = false; QString hlsPlaylistUrl; bool hlsFmp4 = false; int hlsPartsDone = 0;`
  JSON 键：`hlsParts`（数组，每项 `url/rangeStart/rangeEnd/keyUri/iv(base64)/seq/init/size`）、`hlsParsed`、`hlsPlaylistUrl`、`hlsFmp4`、`hlsPartsDone`

- [ ] **Step 1: Write the failing test** `tests/task_json_test.cpp`

```cpp
#include <QCoreApplication>
#include <cstdio>
#include "core/downloadtask.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    DownloadTask t;
    t.id = "id-1"; t.url = "http://x/a.m3u8"; t.type = "hls";
    t.hlsParsed = true; t.hlsPlaylistUrl = t.url; t.hlsFmp4 = true; t.hlsPartsDone = 2;
    HlsPart p0; p0.url = "http://x/init.mp4"; p0.init = true; p0.size = 1024;
    HlsPart p1; p1.url = "http://x/s0.m4s"; p1.seq = 5; p1.keyUri = "http://x/key.bin";
    p1.iv = QByteArray::fromHex("0f0e0d0c0b0a09080706050403020100"); p1.rangeStart = 0; p1.rangeEnd = 99;
    t.hlsParts << p0 << p1;
    DownloadTask r = DownloadTask::fromJson(t.toJson());
    bool ok = r.type == "hls" && r.hlsParsed && r.hlsFmp4 && r.hlsPartsDone == 2 && r.hlsParts.size() == 2
        && r.hlsParts[0].init && r.hlsParts[0].size == 1024 && !r.hlsParts[0].init == false
        && r.hlsParts[1].seq == 5 && r.hlsParts[1].keyUri == "http://x/key.bin"
        && r.hlsParts[1].iv == p1.iv && r.hlsParts[1].rangeStart == 0 && r.hlsParts[1].rangeEnd == 99
        && r.hlsParts[1].url == "http://x/s0.m4s" && r.hlsPlaylistUrl == t.url;
    printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re
g++ -std=c++17 -fPIC -I src/neatdm-linux/src $(pkg-config --cflags Qt5Core) tests/task_json_test.cpp src/neatdm-linux/src/core/downloadtask.cpp $(pkg-config --libs Qt5Core) -o tests/tmp/task_json_test
```
Expected: 编译失败（`HlsPart` 未定义）

- [ ] **Step 3: Implement `HlsPart` 与 `DownloadTask` 字段序列化**

`toJson()`：`hlsParts` 为数组；`iv` 用 `QString::fromLatin1(iv.toBase64())`。`fromJson()`：缺省值 `hlsParsed=false`、`hlsFmp4=false`、`hlsPartsDone=0`、`hlsParts=[]`；`iv = QByteArray::fromBase64(o["iv"].toString().toLatin1())`。

- [ ] **Step 4: Run test to verify it passes**（重跑 Step 2 编译后执行 `tests/tmp/task_json_test`）Expected: `PASS`

- [ ] **Step 5: Commit**（仅 git 仓库）

---

### Task 6: HlsRunner（播放列表解析、分片下载、合并）与 DownloadManager/模型集成

**Files:**
- Create: `src/core/hlsrunner.h`、`src/core/hlsrunner.cpp`
- Modify: `neatdm-linux.pro`（加入 hlsrunner.cpp/.h）
- Modify: `src/core/downloadmanager.h`、`src/core/downloadmanager.cpp`
- Modify: `src/ui/downloadmodel.cpp`
- Test: `tests/hls_test.py`

**Interfaces:**
- Consumes：`HlsPart`、`DownloadTask`（Task 5）；`DownloadManager::baseConfig(const DownloadTask&)` 的 headers/proxy/limiter 语义；`DownloadManager::taskAdded`（Task 3）
- Produces（`src/core/hlsrunner.h`）：
  ```cpp
  struct HlsConfig {
      QString url;
      QList<QPair<QString, QString>> headers; // 已含 UA（Accept-Encoding: identity 由 runner 补）
      QString partsDir;        // <tempDir>/<id>.parts
      QString outputPath;      // <tempDir>/<id>.part
      QString description;
      int maxConcurrency = 8;
      int proxyType = 0;
      QString proxyHost;
      int proxyPort = 0;
      QString proxyUser;
      QString proxyPassword;
      RateLimiter* limiter = nullptr;
      QList<HlsPart> existingParts; // 非空 = 续传，跳过播放列表解析
      bool existingFmp4 = false;
  };

  class HlsRunner : public QObject {
      Q_OBJECT
  public:
      explicit HlsRunner(const HlsConfig& cfg, QObject* parent = nullptr);
      void requestAbort(); // 线程安全（原子标志）
  public slots:
      void start();
      void abort();
  signals:
      void playlistReady(bool ok, const QList<HlsPart>& parts, bool fmp4,
                         const QString& suggestedBaseName, const QString& error);
      void progress(qint64 bytesDelta);
      void partDone(int index, qint64 bytes);
      void finished(bool ok, const QString& error);
  };
  ```
  `DownloadManager` 新增 private 方法：`void startHls(const QString& id);`、`void onHlsPlaylist(const QString& id, bool ok, const QList<HlsPart>& parts, bool fmp4, const QString& baseName, const QString& err);`、`void onHlsProgress(const QString& id, qint64 delta);`、`void onHlsPartDone(const QString& id, int index, qint64 bytes);`、`void onHlsFinished(const QString& id, bool ok, const QString& err);`、`QString partsDirFor(const DownloadTask& t) const;`（返回 `QFileInfo(t.tempPath).absolutePath() + "/" + t.id + ".parts"`）
- 分片文件名：`init` 段为 `init`，其余 `seg-%1`（`arg(i, 5, 10, QChar('0'))`，`i` 为 `hlsParts` 下标）；完成标记为同名 `.done` 空文件

**HlsRunner 行为（实现要点，签名和测试已确定，不写完整代码体）：**
1. `start()`：建 `QNetworkAccessManager`（`NoLessSafeRedirectPolicy`，按 `proxyType 1/2` 设 HTTP/SOCKS5 代理与账号）；请求头补 `Accept-Encoding: identity`、`Accept: */*`（已有则不覆盖）。
2. `existingParts` 非空：跳过播放列表阶段，直接 `emit playlistReady(true, existingParts, existingFmp4, QString(), QString())` 并进入下载。
3. 取播放列表：GET `cfg.url`；若含 `#EXT-X-STREAM-INF`（master）→ 选 `BANDWIDTH` 最大的变体，`QUrl(playlistUrl).resolved(uri)` 后再次 GET；再解析媒体播放列表（UTF-8 BOM 去除、按 `\n` 分行、`\r` 去除、空行/未知 `#` 标签忽略；`#EXT-X-KEY:` 解析 `METHOD`/`URI`/`IV`（属性按逗号分隔、值可带双引号、顺序任意；`METHOD=AES-128` 记 key，`METHOD=NONE` 清空）；`#EXT-X-MAP:` 生成 `init=true` 的 `HlsPart` 放在列表最前，携带当前 key；`#EXT-X-BYTERANGE:n[@o]` 作用于下一个 URI（无 `@o` 时起始 = 上一分片末尾 + 1，首段为 0）；`#EXT-X-MEDIA-SEQUENCE:` 为序号基数；`#EXTINF:` 后第一个非 `#` 行为分片 URI，`seq = 基数 + 序号`，key 的 `iv` 为空则留空）。相对 URI 一律基于其所在播放列表地址解析。
4. 建议文件名 `suggestedBaseName`：取**原始 `cfg.url`** 的路径基名并去掉 `.m3u8`；若为空或为 `master`/`index`/`playlist`/`chunklist`/`manifest`/`video`（不区分大小写），改用清理后的 `cfg.description`（去掉路径分隔符与控制字符）；仍为空则 `video`。
5. 解析成功：`emit playlistReady(true, parts, fmp4, baseName, "")`；解析失败：只 `emit finished(false, err)`（不调用 `playlistReady`）。
6. 下载：跳过 `<seg>.done` 已存在的分片；并发上限 `maxConcurrency`；每个分片 GET `part.url`（有 `rangeStart>=0` 时加 `Range: bytes=start-end`），`readyRead` 写入 `partsDir/<seg>`（首次打开时 truncate）并 `emit progress(n)`、`cfg.limiter->acquire(n, &m_abort)`；正常结束后关闭文件、写 `.done`、`emit partDone(i, 写入字节数)`；失败（网络错误或 HTTP 非 2xx；有 range 时校验写入长度 = `rangeEnd-rangeStart+1`）删除残缺文件，该分片重试最多 5 次（间隔 1 秒 `QTimer`），用尽后中止其他分片并 `emit finished(false, err)`。
7. 合并：全部分片完成后按 `hlsParts` 顺序（init 在前）把 `partsDir/<seg>` 流式（1 MiB 缓冲）拼接到 `cfg.outputPath`（truncate），关闭后 `emit finished(true, QString())`。Task 6 阶段不解密（`keyUri` 非空也直接写入原始字节；Task 7 再替换为解密写入）。
8. `abort()`：置原子标志、`abort()` 当前 reply、停掉重试定时器；回调中检测到标志即返回；必须恰好发出一次 `finished(false, "aborted")`（若此时尚未发过），以便 manager 清理 `Runner::hls` 指针。manager 在任务状态为 Paused/Error/Completed 或已删除时忽略该结果。

**DownloadManager 集成：**
- `Runner` 结构体加 `HlsRunner* hls = nullptr;`
- `startTask()` 最前面：`if (t->type == QLatin1String("hls")) { startHls(id); return; }`
- `startHls(id)`：取/建 `Runner`，重置 `pausing/failing/retries`；`t->status = TaskStatus::Probing; t->statusDetail = "解析 HLS…"; t->speed = 0; emit tasksChanged();` 用 `baseConfig(*t)` 构造 `HlsConfig`（`url=t->url`、`headers=cfg.headers`、`partsDir=partsDirFor(*t)`、`outputPath=t->tempPath`、`description=t->description`、`maxConcurrency=qMin(t->connections, 8)`、代理取 `Settings`、`limiter = t->bandwidthLimit>0 ? &r->taskLimiter : &m_globalLimiter`（前者先 `setRate`）、`existingParts = t->hlsParsed ? t->hlsParts : QList<HlsPart>()`、`existingFmp4 = t->hlsFmp4`）；新建 `QThread`（parent 为 `this`）与 `HlsRunner`，`moveToThread`，连接 `started→start`、四个信号到 manager lambda、`finished→thread quit`、`thread finished→deleteLater`；`r->hls = runner;` 启动线程。
- `onHlsPlaylist`：runner 只在解析成功时发出；防御性处理 `!ok` → `failTask(id, err)`，清理 runner（`r->hls = nullptr; cleanupRunnerIfIdle(id)`）返回；若任务状态不是 Probing/Downloading（已暂停/删除）→ 清理返回；否则：`t->hlsParts = parts; t->hlsFmp4 = fmp4; t->hlsParsed = true; t->hlsPlaylistUrl = t->url; t->probed = true;` 若 `!t->fileNameLocked && !baseName.isEmpty()`：`name = baseName + (fmp4 ? ".mp4" : ".ts")`，`t->fileName = name`，`t->targetPath = UrlUtils::uniquePath(QFileInfo(t->targetPath).absolutePath(), name)`；`t->status = Downloading; t->errorText.clear(); t->statusDetail = QStringLiteral("HLS %1 个分片").arg(parts.size());` `t->hlsPartsDone` = 已存在 `.done` 标记的分片数（按 `partsDirFor(*t)` 检查）；`saveState(); emit tasksChanged();`
- `onHlsProgress`：`t->downloaded += delta; m_dirty = true;`
- `onHlsPartDone`：越界忽略；`t->hlsParts[index].size = bytes; ++t->hlsPartsDone; saveState(); emit progressUpdated();`
- `onHlsFinished`：`Runner* r = m_runners.value(id); if (r) r->hls = nullptr;` 取 `t`；若 `!t` 或 `t->status == Paused || t->status == Error || t->status == Completed` → `cleanupRunnerIfIdle(id)` 返回；若 `!ok` → `failTask(id, err); cleanupRunnerIfIdle(id);`；否则 `completeTask(id);`（其内部已清理 runner）
- `completeTask`：保持 `if (t->size < 0 || t->segments.isEmpty()) t->size = t->downloaded;`
- `pauseTask`：在现有 worker 中止循环旁加 `if (r && r->hls) { r->hls->requestAbort(); QMetaObject::invokeMethod(r->hls, "abort", Qt::QueuedConnection); }`
- `removeTask`：同样中止 hls；`if (t.type == "hls") QDir(partsDirFor(t)).removeRecursively();`
- `cleanupRunnerIfIdle`：条件改为 `r->workers.isEmpty() && r->hls == nullptr`
- 析构函数：遍历 runners 时同时中止 hls（`requestAbort` + `invokeMethod abort`）；现有 `findChildren<QThread*>` 的 quit/wait 已覆盖 HLS 线程
- `resumeTask`：把 `if (!t->resumable && t->probed)` 的重置条件改为 `if (t->type != QLatin1String("hls") && !t->resumable && t->probed)`（HLS 保留 `downloaded` 与 `hlsParts`）
- `DownloadTableModel::data()`：在取到 `t` 后对 `t.type == "hls"` 单独处理：`PercentRole`（Completed→100；`hlsParts` 非空→`hlsPartsDone*100/hlsParts.size()`；否则 -1）；`ColSize`（`hlsParts` 空→`"-"`，否则 `QStringLiteral("%1 / %2 段").arg(t.hlsPartsDone).arg(t.hlsParts.size())`）；`ColProgress` DisplayRole（`hlsParts` 空→空串，否则 `QStringLiteral("%1%").arg(percent)`）；其他列沿用通用逻辑。

**测试 `tests/hls_test.py`**（前提：`testserver.py` 已运行在 18080；脚本启动带临时 XDG 的 `--headless` 程序，用 `ws_client_test.WS` 连接 10007，先读 4 条初始消息；`send_hls(ws, url, desc, expect_file, expected_bytes, timeout=25)` 发送 `1:GET\r\n2:<url>\r\n6:hls\r\n4:<desc>\r\nOrigin: http://example.com\r\nReferer: http://example.com/page\r\n5:http://example.com/page\r\nCookie: sid=abc\r\n`，期望收到 `waiting`、`<out>/<expect_file>` 出现且字节等于 `expected_bytes`、收到 `nowaiting`）：

- [ ] **Step 1: Write the failing test** `tests/hls_test.py`

```python
#!/usr/bin/env python3
"""HLS（6:hls）下载测试：解析、master 选码率、BYTERANGE、fMP4、重试、错误与暂停续传（后者在 hls_pause_test.cpp）。"""
import hashlib, json, os, shutil, socket, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import testserver as ts
from ws_client_test import WS

APP = os.path.join(HERE, "..", "src", "neatdm-linux", "build", "neatdm-linux")
BASE = os.path.join(HERE, "tmp", "t_hls")

def wait_for(cond, timeout=25, interval=0.1):
    t0 = time.time()
    while time.time() - t0 < timeout:
        v = cond()
        if v: return v
        time.sleep(interval)
    return None

def main():
    shutil.rmtree(BASE, ignore_errors=True)
    for sub in ("config/NeatDM/neatdm-linux", "data", "cache", "out"):
        os.makedirs(os.path.join(BASE, sub), exist_ok=True)
    with open(os.path.join(BASE, "config/NeatDM/neatdm-linux/config.ini"), "w") as f:
        f.write("[General]\n")
        f.write(f"DownloadDirectory={BASE}/out\n")
        f.write(f"TempDirectory={BASE}/cache/temp\n")
        f.write("MaxConnections=4\n")
    env = dict(os.environ)
    env.update({"XDG_CONFIG_HOME": BASE + "/config", "XDG_DATA_HOME": BASE + "/data",
                "XDG_CACHE_HOME": BASE + "/cache", "QT_QPA_PLATFORM": "offscreen"})
    app = subprocess.Popen([APP, "--headless"], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    passed = failed = 0
    def check(name, cond, detail=""):
        nonlocal passed, failed
        if cond: passed += 1; print(f"  PASS  {name}")
        else: failed += 1; print(f"  FAIL  {name}  {detail}")
    try:
        wait_for(lambda: _port_open(10007), 10)
        ws = WS()
        for _ in range(4): ws.recv_text(3)

        def send_hls(url, desc, expect_file, expected, timeout=25):
            ws.send_text(f"1:GET\r\n2:{url}\r\n6:hls\r\n4:{desc}\r\nOrigin: http://example.com\r\n"
                         f"Referer: http://example.com/page\r\n5:http://example.com/page\r\nCookie: sid=abc\r\n")
            check(f"{expect_file}: waiting 广播", ws.recv_text(5) == "waiting")
            out = os.path.join(BASE, "out", expect_file)
            ok = wait_for(lambda: os.path.exists(out) and os.path.getsize(out) == len(expected), timeout)
            check(f"{expect_file}: 文件生成且大小一致", bool(ok), out)
            if ok:
                got = open(out, "rb").read()
                check(f"{expect_file}: 内容一致", got == expected, hashlib.sha256(got).hexdigest())
            check(f"{expect_file}: nowaiting 广播", ws.recv_text(10) == "nowaiting")

        send_hls("http://127.0.0.1:18080/hls/plain.m3u8", "Plain Test", "plain.ts", ts.hls_plain_expected())
        send_hls("http://127.0.0.1:18080/hls/master.m3u8", "HLS Master Test", "HLS Master Test.ts", ts.hls_master_expected())
        send_hls("http://127.0.0.1:18080/hls/crlf.m3u8", "CRLF Test", "crlf.ts", ts.hls_crlf_expected())
        send_hls("http://127.0.0.1:18080/hls/byrange.m3u8", "ByRange Test", "byrange.ts", ts.hls_byrange_expected())
        send_hls("http://127.0.0.1:18080/hls/fmp4.m3u8", "FMP4 Test", "fmp4.mp4", ts.hls_fmp4_expected())
        send_hls("http://127.0.0.1:18080/hls/flaky.m3u8", "Flaky Test", "flaky.ts", ts.hls_flaky_expected(), timeout=15)

        # 播放列表 404 → 任务 Error
        ws.send_text("1:GET\r\n2:http://127.0.0.1:18080/hls/missing.m3u8\r\n6:hls\r\n4:Missing\r\n")
        check("missing: waiting", ws.recv_text(5) == "waiting")
        tasks = os.path.join(BASE, "data/NeatDM/neatdm-linux/tasks.json")
        st = wait_for(lambda: next((t["status"] for t in json.load(open(tasks))
                                    if t["url"].endswith("missing.m3u8")), None) in ("error",), 15)
        check("missing: 任务进入 error", bool(st))
        check("missing: nowaiting", ws.recv_text(10) == "nowaiting")

        # 分片永久 404 → 重试后 Error
        ws.send_text("1:GET\r\n2:http://127.0.0.1:18080/hls/badseg.m3u8\r\n6:hls\r\n4:BadSeg\r\n")
        check("badseg: waiting", ws.recv_text(5) == "waiting")
        st = wait_for(lambda: next((t["status"] for t in json.load(open(tasks))
                                    if t["url"].endswith("badseg.m3u8")), None) in ("error",), 20)
        check("badseg: 重试用尽后进入 error", bool(st))
        check("badseg: nowaiting", ws.recv_text(10) == "nowaiting")
        ws.close()
        print(f"\n结果: {passed} 通过, {failed} 失败")
    finally:
        app.terminate()
        try: app.wait(3)
        except subprocess.TimeoutExpired: app.kill()
    sys.exit(0 if failed == 0 else 1)

def _port_open(port):
    try:
        socket.create_connection(("127.0.0.1", port), timeout=0.3).close()
        return True
    except OSError:
        return False

if __name__ == "__main__":
    main()
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re/tests && mkdir -p tmp/run1 && (nohup python3 testserver.py --port 18080 > tmp/run1/server.log 2>&1 &) ; sleep 0.6
timeout 180 python3 hls_test.py 2>&1 | tail -20
```
Expected: FAIL（HLS 任务按普通下载处理，生成的 `plain.m3u8` 文件内容不是分片拼接结果，或 `waiting` 后文件不匹配）

- [ ] **Step 3: Implement `hlsrunner.h/.cpp`、DownloadManager 集成与 `downloadmodel.cpp` 显示**（见上方 Interfaces 与行为要点）

- [ ] **Step 4: 构建并运行测试**

```bash
cd /home/Computer/ndm-re/src/neatdm-linux/build && make -j8 2>&1 | grep -E "error" ; cd /home/Computer/ndm-re/tests && timeout 180 python3 hls_test.py 2>&1 | tail -40
```
Expected: 全部 PASS（`plain.ts`、`HLS Master Test.ts`、`crlf.ts`、`byrange.ts`、`fmp4.mp4`、`flaky.ts`、`missing`/`badseg` error）

- [ ] **Step 5: Commit**（仅 git 仓库）

---

### Task 7: HLS AES-128 解密

**Files:**
- Modify: `src/core/hlsrunner.cpp`（合并阶段解密 + 密钥获取缓存）
- Modify: `neatdm-linux.pro`（加 `LIBS += -lcrypto`）
- Modify: `tests/hls_test.py`（新增 aes 用例）

**Interfaces:**
- Consumes：`HlsPart::keyUri`、`HlsPart::iv`、`HlsPart::seq`（Task 5/6）
- 内部约定：解密在合并阶段按分片进行；密钥 GET 带与分片相同的请求头；IV = `part.iv`（16 字节）或 `part.seq` 的 16 字节大端；`EVP_aes_128_cbc()`，默认 PKCS7 去填充

- [ ] **Step 1: Add failing test case**（`tests/hls_test.py` 在 `flaky` 之后加一行）

```python
        send_hls("http://127.0.0.1:18080/hls/aes.m3u8", "AES Test", "aes.ts", ts.hls_aes_expected())
```

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re/tests && timeout 180 python3 hls_test.py 2>&1 | grep -E "aes|结果"
```
Expected: `aes.ts` 内容不一致（输出的是密文）

- [ ] **Step 3: Implement AES-128 解密**

`hlsrunner.cpp`：`#include <openssl/evp.h>`；在合并前收集所有非空 `keyUri`，逐个 GET（16 字节，失败重试最多 3 次；结果按 URI 缓存在 `QHash<QString, QByteArray>`）；读取分片文件后若 `keyUri` 非空：`QByteArray iv = part.iv.isEmpty() ? bigEndian16(part.seq) : part.iv;` 用 `EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, key, iv)` → `EVP_DecryptUpdate` → `EVP_DecryptFinal_ex` 得明文（`outLen` 字节）写入输出文件；任一步失败（密钥长度非 16、解密失败、密钥请求失败）→ `emit finished(false, "AES 解密失败")`。`neatdm-linux.pro` 加 `LIBS += -lcrypto`。

- [ ] **Step 4: 构建并运行测试**

```bash
cd /home/Computer/ndm-re/src/neatdm-linux/build && make -j8 2>&1 | grep -E "error" ; cd /home/Computer/ndm-re/tests && timeout 180 python3 hls_test.py 2>&1 | grep -E "aes|结果"
```
Expected: `aes.ts` 三项 PASS，结果无失败

- [ ] **Step 5: Commit**（仅 git 仓库）

---

### Task 8: HLS 暂停/续传、临时目录清理与全量回归

**Files:**
- Modify: `src/core/downloadmanager.cpp`（`completeTask` 对 HLS 清理 `partsDir`；暂停/续传缺口修复）
- Test: `tests/hls_pause_test.cpp`
- Modify: `README.md`（功能、限制、测试说明）

**Interfaces:**
- Consumes：`DownloadManager::pauseTask/resumeTask/findTask`、`HlsRunner`（Task 6/7）、`testserver.py` 的 `/hls/slow.m3u8`（Task 4）

- [ ] **Step 1: Write the failing test** `tests/hls_pause_test.cpp`

```cpp
// HLS 暂停/续传测试（不依赖 GUI）。编译：在仓库根目录执行
//   moc-qt5 src/neatdm-linux/src/core/{downloadmanager,networker,settings,hlsrunner}.h -o tests/tmp/moc_<name>.cpp
//   g++ -std=c++17 -fPIC -I src/neatdm-linux/src -I tests/tmp $(pkg-config --cflags Qt5Core Qt5Network) \
//       tests/hls_pause_test.cpp tests/tmp/moc_*.cpp src/neatdm-linux/src/core/*.cpp \
//       $(pkg-config --libs Qt5Core Qt5Network) -lcrypto -o tests/tmp/hls_pause_test
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <cstdio>
#include "core/downloadmanager.h"
#include "core/settings.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NeatDM");
    QCoreApplication::setApplicationName("neatdm-linux");
    Settings::instance().load();
    DownloadManager mgr;
    DownloadRequest req;
    req.url = QStringLiteral("http://127.0.0.1:18080/hls/slow.m3u8");
    req.type = QStringLiteral("hls");
    req.description = QStringLiteral("Slow HLS");
    req.connections = 2;
    req.directory = QString::fromLocal8Bit(qgetenv("TEST_OUT"));
    const QString id = mgr.addRequest(req);
    int fails = 0;
    auto check = [&](const char* n, bool c, const QString& d = QString()) {
        if (c) printf("  PASS  %s\n", n);
        else { ++fails; printf("  FAIL  %s  %s\n", n, qPrintable(d)); }
        fflush(stdout);
    };
    int phase = 0; qint64 pausedDone = -1, pausedBytes = -1;
    QTimer* poll = new QTimer(&app);
    QObject::connect(poll, &QTimer::timeout, [&]() {
        DownloadTask* t = mgr.findTask(id);
        if (!t) return;
        if (phase == 0 && t->status == TaskStatus::Downloading && t->hlsPartsDone >= 1 && t->hlsParts.size() == 6) {
            mgr.pauseTask(id);
            pausedDone = t->hlsPartsDone; pausedBytes = t->downloaded;
            check("暂停成功", t->status == TaskStatus::Paused, statusText(t->status));
            phase = 1;
            QTimer::singleShot(1200, [&]() {
                DownloadTask* t2 = mgr.findTask(id);
                check("暂停后分片数不再增长", t2 && t2->hlsPartsDone == pausedDone,
                      QStringLiteral("%1 -> %2").arg(pausedDone).arg(t2 ? t2->hlsPartsDone : -1));
                check("暂停时未下完", pausedDone < 6, QString::number(pausedDone));
                printf("  paused at parts=%lld bytes=%lld\n", static_cast<long long>(pausedDone),
                       static_cast<long long>(pausedBytes));
                mgr.resumeTask(id);
                phase = 2;
            });
        } else if (phase == 2 && t->status == TaskStatus::Completed) {
            poll->stop();
            check("继续后完成", true);
            check("大小等于实际字节", t->size == 6LL * 150000, QString::number(t->size));
            QTimer::singleShot(300, &app, [&]() { app.exit(fails ? 1 : 0); });
        } else if (phase == 2 && t->status == TaskStatus::Error) {
            poll->stop();
            check("继续后完成", false, t->errorText);
            app.exit(1);
        }
    });
    poll->start(50);
    QTimer::singleShot(40000, [&]() { check("超时", false); app.exit(1); });
    return app.exec();
}
```
（期望输出文件 `$TEST_OUT/Slow HLS.ts`，字节 = `hls_slow_expected()`；完成后 `<tempDir>/<id>.parts` 目录应被删除——测试在 shell 侧检查 `tests/tmp/t_hls_pause/cache/temp` 下没有 `.parts` 目录。）

- [ ] **Step 2: Run test to verify it fails**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp/t_hls_pause/config/NeatDM/neatdm-linux tests/tmp/t_hls_pause/{data,cache,out}
printf '[General]\nDownloadDirectory=%s\nTempDirectory=%s\nMaxConnections=4\n' "$PWD/tests/tmp/t_hls_pause/out" "$PWD/tests/tmp/t_hls_pause/cache/temp" > tests/tmp/t_hls_pause/config/NeatDM/neatdm-linux/config.ini
# 按文件头注释编译（需先有 hlsrunner.h 的 moc）
XDG_CONFIG_HOME=$PWD/tests/tmp/t_hls_pause/config XDG_DATA_HOME=$PWD/tests/tmp/t_hls_pause/data XDG_CACHE_HOME=$PWD/tests/tmp/t_hls_pause/cache TEST_OUT=$PWD/tests/tmp/t_hls_pause/out QT_QPA_PLATFORM=offscreen timeout 50 tests/tmp/hls_pause_test
ls tests/tmp/t_hls_pause/cache/temp
```
Expected: 下载与续传检查可能已通过，但 `ls` 仍能看到 `<id>.parts` 临时分片目录（Step 3 要补的清理逻辑尚未实现），以此作为本任务的失败点

- [ ] **Step 3: 完善实现**

`completeTask()` 成功重命名后：`if (t->type == QLatin1String("hls")) QDir(partsDirFor(*t)).removeRecursively();`；确认 `pauseTask` 中止 HLS 后 `hlsPartsDone`/`downloaded` 不再变化、`resumeTask` 不清空 HLS 进度并重新 `startHls` 跳过 `.done` 分片（可查看 `tests/tmp/run1/server.log` 确认续传时没有重复请求已完成分片）。

- [ ] **Step 4: Run test to verify it passes**

```bash
cd /home/Computer/ndm-re && mkdir -p tests/tmp/t_hls_pause/config/NeatDM/neatdm-linux tests/tmp/t_hls_pause/{data,cache,out}
printf '[General]\nDownloadDirectory=%s\nTempDirectory=%s\nMaxConnections=4\n' "$PWD/tests/tmp/t_hls_pause/out" "$PWD/tests/tmp/t_hls_pause/cache/temp" > tests/tmp/t_hls_pause/config/NeatDM/neatdm-linux/config.ini
XDG_CONFIG_HOME=$PWD/tests/tmp/t_hls_pause/config XDG_DATA_HOME=$PWD/tests/tmp/t_hls_pause/data XDG_CACHE_HOME=$PWD/tests/tmp/t_hls_pause/cache TEST_OUT=$PWD/tests/tmp/t_hls_pause/out QT_QPA_PLATFORM=offscreen timeout 50 tests/tmp/hls_pause_test
ls tests/tmp/t_hls_pause/cache/temp
python3 -c "import sys; sys.path.insert(0,'tests'); import testserver as ts; got=open('tests/tmp/t_hls_pause/out/Slow HLS.ts','rb').read(); print('HASH_PASS' if got==ts.hls_slow_expected() else 'HASH_FAIL')"
```
Expected: 全部 PASS、`HASH_PASS`、`ls` 无 `.parts` 目录

- [ ] **Step 5: 全量回归**

```bash
cd /home/Computer/ndm-re/tests
timeout 120 python3 ws_client_test.py 2>&1 | tail -2      # 期望 30 通过 0 失败
timeout 120 python3 chrome_e2e.py 2>&1 | grep 结果          # 期望 14 通过 0 失败
timeout 180 python3 hls_test.py 2>&1 | tail -2             # 期望全部通过 0 失败
```
另按既有命令回归：引擎下载（range/norange/chunked/redirect/small/Content-Disposition/限速/崩溃恢复）与 `tests/tmp/pause_resume_test`（期望 8 项 PASS）。

- [ ] **Step 6: 更新 README**（功能新增托盘通知、开机自启、安装/卸载、HLS 支持；限制改为：不支持直播 HLS、SAMPLE-AES/DRM、不做 TS→MP4 转封装/不调用 ffmpeg、无 WebM→MKV 混流；测试列表加 `hls_test.py`、`hls_pause_test.cpp`、`autostart_test.cpp`、`notify_test.cpp`、`task_json_test.cpp`）。

- [ ] **Step 7: 清理临时文件并停止测试服务器**

```bash
pkill -f "testserver.py --port 18080"; rm -rf /home/Computer/ndm-re/tests/tmp /home/Computer/ndm-re/tests/__pycache__
```

- [ ] **Step 8: Commit**（仅 git 仓库）
