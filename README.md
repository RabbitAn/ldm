# LDM — Cross-platform open-source download manager

English | [简体中文](README.zh-CN.md)

LDM is a cross-platform desktop download manager built with Qt5/C++: a multi-connection download engine, HLS (m3u8) downloader/merger, built-in MD5/SHA-256 verification, a frameless native-style UI with light/dark themes, and a local WebSocket server compatible with the official NeatDownloadManager browser extension protocol. It runs on Linux, Windows and macOS, and ships with its own Manifest V3 Chrome extension (download takeover, context menu, media sniffing panel and popup status).

The desktop app listens on `127.0.0.1:10007` and accepts download requests from the browser extension over `ws://127.0.0.1:10007/download` (subprotocol `neatextension.v1`).

> This is a third-party compatible implementation and is not affiliated with the official Neat Download Manager.

## Features

- **Multi-connection segmented downloads**: probes with `Range: bytes=0-0` first; when the server supports ranges, splits the file into segments (default 8 connections) and downloads them concurrently into a pre-allocated temporary file.
- **Resume**: pause/continue, automatic recovery after an unexpected exit or restart, and segment-level resume (each segment resumes from its own completed offset).
- **Non-segmented cases**: automatically falls back to a single connection when the server ignores `Range`; supports chunked responses (unknown length), redirects (up to 10 hops) and POST form submissions.
- **Probe retry**: retries transient connection closes / 5xx during probing (up to 3 attempts with 1/2/3 s backoff) and uses a 30 s transfer timeout.
- **Global rate limit**: token bucket, `BandWidthLimit` in bytes per second.
- **Download retry**: failed downloads are retried automatically (up to 5 attempts, 1 s apart).
- **Task persistence and crash recovery**: `tasks.json`.
- **HLS (m3u8) download and merge**: handles the official extension's `6:hls` requests (`6:media` direct links are downloaded as regular files); supports master playlist bitrate selection, `EXT-X-BYTERANGE`, `EXT-X-MAP` fMP4 segments and AES-128-CBC decryption; downloads segments concurrently and merges them into `.ts` (or `.mp4` for fMP4); supports pause/resume (skipping completed segments) and cleans up the temporary segment directory on completion.
- **MD5 / SHA-256 verification**: computes MD5 and SHA-256 in a single background pass after completion. A new download may include an expected hash, and the app also reads `Content-MD5` / `Digest` / `Repr-Digest` from HTTP 200 response headers. When an expected value is available it is compared: a mismatch marks the task as an error, keeps the file and shows a "verification failed" notification; right-click to "Re-verify" or "Re-download". When there is no expected value the computed hashes are recorded and can be viewed in the task tooltip and copied from the context menu. Setting: "Verify MD5 / SHA-256 after download completes" (`VerifyHash`, enabled by default).
- **Desktop UI**:
  - Frameless custom-drawn window: custom title bar (app icon, menus, minimize/maximize/close buttons), title bar dragging, double-click to maximize, resize from all four edges and corners.
  - Light/dark themes: follows the system by default (live changes via the desktop portal on Linux), switchable in Settings between "Follow system / Light / Dark" (`ThemeMode`); title bar, table, menus and dialogs share one palette.
  - Native desktop-tool look: real column headers (File name / Size / Progress / Speed / Status / Description·URL), 10-cell segmented progress bar with monospaced percentage, status bar (active count, total speed, extension service status).
  - Multi-select: Ctrl / Shift selection, Ctrl+A select all, Delete key, batch resume / pause / delete (deleting completed or verification-failed tasks asks once whether to delete the files too).
  - New download dialog (with optional expected MD5 / SHA-256), categorized Settings dialog, empty-list onboarding.
  - Single instance: only one instance per user; launching again wakes the existing main window (restoring it from the tray/minimized state) and exits, avoiding port conflicts and duplicate tray icons.
- **Tray and autostart**: download-box tray icon with an LDM label that changes color by state (teal box pulsing while downloading, green flash on completion, red on error, gray when paused, static when idle); tray menu header shows the app icon and LDM title. System notifications appear on incoming download requests, download completion and verification failure (via `org.freedesktop.Notifications` D-Bus on Linux, falling back to tray balloons; not shown in `--headless` mode). Closing the window minimizes to the tray; optional launch at login (XDG autostart on Linux, registry Run key on Windows, LaunchAgent on macOS).
- **Install / uninstall / packaging scripts**: `install.sh`, `uninstall.sh`, `package.sh`, `package_deb.sh`, `extension/package_extension.sh`.
- **Chrome extension (`extension/chrome/`, Manifest V3, English/Simplified Chinese)**:
  - Takes over browser downloads: when the desktop app is connected and "Take over browser downloads" is enabled, `chrome.downloads.onCreated` requests are sent to LDM and the native Chrome download is cancelled. When the desktop app is not running, the toggle is off, the URL is not http(s) (e.g. `blob:` / `data:`) or the message exceeds 118784 bytes, the extension does nothing and Chrome's native download continues.
  - Context menu entries: "Download with LDM" (links, images, video, audio, page) and "Download media with LDM" (video, audio, links); `.m3u8` links use `6:hls`, other links use `6:normal`, media elements use `6:media`.
  - Media sniffing panel: injected into pages via a content script (Shadow DOM, draggable/closable), lists video/audio/HLS candidates observed from network responses (`video/*`, `audio/*`, HLS/DASH MIME types or media file extensions) and page `<video>/<audio>/<source>` elements, and sends the selected candidate to LDM with one click.
  - Popup: connection status (connected / not connected / waiting), version, "Take over browser downloads" toggle, media candidate count for the current tab and a short hint; toolbar badge shows `!` when disconnected.
  - Bilingual UI (`_locales/en`, `_locales/zh_CN`).
- **Browser extension protocol compatibility**:
  - WebSocket server on `127.0.0.1:10007`, path `/download`, subprotocol `neatextension.v1`.
  - Sends `WinVersion1424`, `waiting` (when browser tasks are active) and `ShowPanelChrome/Fox/Edge=1|0` after connecting.
  - Broadcasts `waiting` / `nowaiting`; the extension uses this to decide whether to append `7:`/`8:` fields at the end of a message.
  - Parses `1:method`, `2:URL`, `6:type`, `4/9:description`, `5:page URL`, `7:size`, `8:Content-Type`, `10:`, `11:` and request headers such as `Origin/Referer/Cookie/X-*`, plus the POST request body after `__0NeatPostData9__:`.
  - Passes through Cookie / Referer / Origin / X-* headers; when no UA is specified, uses the default UA from Settings (Chrome 107 UA, same as NDM).
  - Works with both the bundled LDM Chrome extension and the official NeatDownloadManager extension (Chrome / Edge / Firefox).
- **Configuration keys match NDM**: `DownloadDirectory`, `TempDirectory`, `MaxConnections`, `ConnectionsAtOnce`, `BandWidthLimit`, `UseUAgent`, `DefaultAgent`, `_ProxyType` (0 none / 1 HTTP / 2 SOCKS5), `_ProxyAddress`, `_ProxyPort`, `_UserName`, `_PassWord`, `ChromePanel`, `FoxPanel`, `EdgePanel`, `CompletionDialog`, `MinimizeToTray`, `AppAutoStart`, `ThemeMode`, `VerifyHash`.

## Download & Install

All release artifacts and their `.sha256` checksum files are on the [GitHub Releases page](https://github.com/RabbitAn/ldm/releases/latest) (version `3.0.0`). Project page: [https://rabbitan.github.io/ldm/](https://rabbitan.github.io/ldm/). Release assets:

| Platform | Artifact |
| --- | --- |
| Linux x86_64 | `ldm-3.0.0-linux-x86_64.tar.gz`, `ldm_3.0.0_amd64.deb` |
| Windows x64 | `ldm-3.0.0-windows-x64.zip`, `ldm-3.0.0-windows-x64-setup.exe` |
| macOS x86_64 | `ldm-3.0.0-macos-x86_64.dmg` |
| Chrome extension | `ldm-chrome-extension-3.0.0.zip` |

### Linux (x86_64)

**Debian `.deb` (system-wide, recommended for Debian 12+ / Ubuntu 22.04+):**

```bash
sudo apt install ./ldm_3.0.0_amd64.deb
# or: sudo dpkg -i ldm_3.0.0_amd64.deb && sudo apt-get -f install
```

- Requires glibc `>= 2.35` (Debian 12+ / Ubuntu 22.04+), Qt5 runtime libraries (`libqt5core5a`, `libqt5gui5`, `libqt5widgets5`, `libqt5network5`, `libqt5dbus5`, `libqt5concurrent5`, `libqt5svg5`, with the `t64` alternatives on newer Ubuntu releases) and recommends `fonts-noto-cjk` for the Chinese UI.
- Installs `/usr/bin/ldm`, a desktop entry and a scalable icon; the official release `.deb` is built in CI on Ubuntu 22.04.
- Uninstall: `sudo apt remove ldm`. Configuration, task state and downloaded files are kept.

**Portable `tar.gz` (per-user, no root):**

```bash
tar xzf ldm-3.0.0-linux-x86_64.tar.gz
cd ldm-3.0.0-linux-x86_64
./install.sh      # installs to ~/.local (PREFIX/XDG_DATA_HOME/XDG_CONFIG_HOME/DESTDIR supported)
ldm
```

`install.sh` installs the binary to `~/.local/bin/ldm`, the icon to `~/.local/share/icons/hicolor/scalable/apps/ldm.svg`, the menu entry to `~/.local/share/applications/ldm.desktop` and an autostart entry to `~/.config/autostart/ldm.desktop` (`--minimized`). The portable build needs a Qt 5.15 runtime with the Qt SVG image plugin on the system (runtime packages on Debian/Ubuntu: `libqt5core5a libqt5gui5 libqt5widgets5 libqt5network5 libqt5dbus5 libqt5concurrent5 libqt5svg5`; Arch: `qt5-base`/`qt5-svg`; dev packages such as `qtbase5-dev`/`libqt5svg5-dev` are only needed for building). Uninstall with `./uninstall.sh` (removes those four files only; configuration, task state and downloads are kept). See `README.txt` inside the archive.

### Windows (x64)

**Green ZIP (portable):** download `ldm-3.0.0-windows-x64.zip`, extract it, and run `ldm.exe` inside the top-level `ldm-3.0.0-windows-x64` folder (includes Qt runtime DLLs/plugins and `README.txt`). The folder can be moved anywhere.

**NSIS installer:** run `ldm-3.0.0-windows-x64-setup.exe`. It is a per-user installer (no administrator rights required), installs to `%LOCALAPPDATA%\Programs\LDM`, and creates Start Menu and Desktop shortcuts.

- **Uninstall:** open Settings → Apps → Installed apps → LDM → Uninstall (or run `%LOCALAPPDATA%\Programs\LDM\Uninstall.exe`). The uninstaller removes the install directory, shortcuts, the uninstall registry entry and the `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM` autostart value. User configuration and task state in `%APPDATA%\LDM` and downloaded files are kept.
- **Unsigned binary:** the executable and installer are not code-signed. On first launch Windows SmartScreen may warn; choose "More info → Run anyway".

### macOS (x86_64)

Download `ldm-3.0.0-macos-x86_64.dmg`, open it and drag `ldm.app` to `/Applications`.

- The app is ad-hoc signed and **not notarized**. On first launch macOS Gatekeeper blocks it; right-click the app → **Open** (or System Settings → Privacy & Security → Open Anyway). Alternatively remove the quarantine attribute:

  ```bash
  xattr -dr com.apple.quarantine /Applications/ldm.app
  ```

- **Apple Silicon (M1/M2/M3/...):** the build is x86_64 only. Install Rosetta 2 first:

  ```bash
  softwareupdate --install-rosetta
  ```

- Minimum system version is macOS 10.13; the CI build runs on `macos-15-intel` with Qt 5.15.2 `clang_64`.
- **Uninstall:** quit LDM, delete `/Applications/ldm.app`; if autostart was enabled, also delete `~/Library/LaunchAgents/com.ldm.ldm.plist`. Optionally remove user data: `~/Library/Application Support/LDM`, `~/Library/Preferences/LDM` and `~/Library/Caches/LDM`.

### Chrome extension

Download `ldm-chrome-extension-3.0.0.zip` (the ZIP root is `manifest.json`, so it can be loaded directly after extraction), or use the source directory `extension/chrome` from a checkout:

1. Open `chrome://extensions` in Chrome (or `edge://extensions` in Edge).
2. Enable **Developer mode** (top right).
3. Click **Load unpacked** and select the extracted ZIP directory (the one containing `manifest.json`) or the `extension/chrome` source directory.
4. Start the LDM desktop app. The extension connects to `ws://127.0.0.1:10007/download`; the popup shows "Connected to LDM" and the toolbar badge clears.

Notes:

- The extension is not published to the Chrome Web Store; load it in Developer mode as above. The official NeatDownloadManager extension also works with the desktop app — install only one of them to avoid duplicate takeover.
- When the desktop app is not running or the popup toggle "Take over browser downloads" is off, downloads fall back to Chrome's native download manager automatically.
- **Permissions**: `webRequest` / `webNavigation` observe downloads and media responses to reconstruct method, POST body, Content-Type and Referer/Origin/User-Agent/Cookie/X-* headers; `cookies` attaches cookies for the download URL; `downloads` detects and cancels browser downloads after handoff; `contextMenus` adds the two LDM menu entries; `storage` persists the takeover toggle and panel state; `tabs` pushes media candidates to the in-page panel; `<all_urls>` + content scripts on `http://*/*` and `https://*/*` are needed to sniff media and render the panel on any site. All communication stays on loopback `127.0.0.1:10007`.
- A page panel can be hidden per tab; the desktop app broadcasts `ShowPanelChrome=0` when the Chrome panel toggle is disabled in Settings.

## Upgrading from Loofah / NeatDM

LDM 3.0.0 is the final name of Loofah Download Manager and supports upgrading from both Loofah 2.x and the old `NeatDM` / `neatdm-linux`. The executable name, package names, install paths and configuration/data directories have changed. Quit the old version first, then use this recommended order: **install LDM and launch it once so the automatic migration runs, then uninstall the old Loofah / NeatDM version**. On first launch LDM looks for legacy data in the order `Loofah` first, then `NeatDM`, copies the old `config.ini`, `tasks.json` and unfinished temporary files into the new `LDM/ldm` locations (rewriting the default temporary directory in the copied configuration and task state), and recreates the autostart entry as `ldm.desktop` / `Run\LDM` / `com.ldm.ldm.plist` while removing the old autostart entry. Existing new files are never overwritten. Both `Loofah/loofah` and `NeatDM/neatdm-linux` data are kept as fallback backups, so you can delete them manually once you have verified that everything works. The Chrome extension must be reloaded from `ldm-chrome-extension-3.0.0.zip` (or `extension/chrome`), because its name and manifest changed. If you uninstall the old version first and the old configuration no longer exists (and the old autostart entry is gone), autostart cannot be detected automatically — enable "Start automatically at login" again manually in LDM's Settings.

## Build

Requirements: Qt 5.15 (Core / Gui / Widgets / Network / Concurrent; DBus on Linux; SVG image plugin), a C++17 compiler, qmake and `make` (or `nmake` on Windows). AES-128-CBC decryption is implemented in-tree and does not call OpenSSL, but **HTTPS in Qt 5.15 on Windows still loads OpenSSL 1.1 (`libssl-1_1-x64.dll` and `libcrypto-1_1-x64.dll`) at runtime** (OpenSSL 3.x `libssl-3-x64.dll` is not ABI-compatible).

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
# produces build/ldm
```

### Windows (MSVC 2019 x64)

Use the MSVC x64 developer environment and Qt 5.15.2 `win64_msvc2019_64` (with `qtbase`, `qtsvg`, `qttools`). In CI this is installed with `aqtinstall`:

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

Deploy the runtime next to the executable for a portable folder or installer staging directory:

```powershell
windeployqt --release --compiler-runtime --no-translations --dir <stage> <path>\build\ldm.exe
```

Ensure `platforms\qwindows.dll`, `imageformats\qsvg.dll`, `Qt5Svg.dll` and `styles\qwindowsvistastyle.dll` are present (the release workflow copies any missing ones from the Qt installation).

`windeployqt` does not deploy OpenSSL 1.1. In an MSVC x64 Developer PowerShell, run `packaging/windows/prepare_openssl.ps1` to build and copy the two runtime DLLs next to `ldm.exe` (otherwise every HTTPS download fails with `TLS initialization failed`):

```powershell
pwsh -File packaging\windows\prepare_openssl.ps1 -OutputDir dist\openssl-runtime
Copy-Item dist\openssl-runtime\libssl-1_1-x64.dll, dist\openssl-runtime\libcrypto-1_1-x64.dll <stage>
```

### macOS (Qt 5.15.2 clang_64, x86_64)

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

Bundle the runtime, ad-hoc sign and create the DMG (as in the release workflow):

```bash
macdeployqt build/ldm.app
codesign --force --deep --sign - build/ldm.app
stage="$(mktemp -d)"
cp -R build/ldm.app "$stage/"
ln -s /Applications "$stage/Applications"
hdiutil create -volname LDM -srcfolder "$stage" -ov -format UDZO build/ldm.dmg
```

## Run

```bash
./build/ldm                                   # start the GUI
./build/ldm "https://example.com/f.zip"       # start and add a download immediately
./build/ldm --add URL --dir ~/Downloads --file name.bin --connections 8
./build/ldm --headless --quit-when-done --add URL --dir /tmp/out   # no UI (for automated tests)
./build/ldm --minimized                       # start hidden in the tray
```

On Windows the binary is `build\ldm.exe`; on macOS run `build/ldm.app/Contents/MacOS/ldm` or open `build/ldm.app`.

Command-line options:

| Option | Description |
| --- | --- |
| `[url]` | Optional positional download URL |
| `--add <url>` | Add a download immediately |
| `--dir <dir>` | Destination directory |
| `--file <name>` | File name hint |
| `--connections <n>` | Number of connections for this download |
| `--headless` | Do not show the UI (useful for automation/tests) |
| `--quit-when-done` | Exit when all tasks finish (use with `--headless`) |
| `--minimized` | Start hidden in the tray (if a system tray is available) |
| `--screenshot <file>` | Save a window screenshot and exit (test helper) |
| `--help` / `--version` | Show help / print version (`3.0.0`) |

Browser integration: install either the bundled LDM Chrome extension or the official NeatDownloadManager extension. The extension connects to `ws://127.0.0.1:10007/download` automatically; if the desktop app is not running, it falls back to the browser's native download.

## Configuration & data paths

Paths follow Qt `QStandardPaths` with organization `LDM` and application `ldm`:

| Platform | Configuration (`config.ini`) | Task state (`tasks.json`) | Default temp files | Autostart |
| --- | --- | --- | --- | --- |
| Linux | `~/.config/LDM/ldm/config.ini` (`XDG_CONFIG_HOME`) | `~/.local/share/LDM/ldm/tasks.json` (`XDG_DATA_HOME`) | `~/.cache/LDM/ldm/temp/` (`XDG_CACHE_HOME`) | `~/.config/autostart/ldm.desktop` |
| Windows | `%APPDATA%\LDM\ldm\config.ini` | `%APPDATA%\LDM\ldm\tasks.json` | `%LOCALAPPDATA%\LDM\ldm\cache\temp\` | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM` |
| macOS | `~/Library/Preferences/LDM/ldm/config.ini` | `~/Library/Application Support/LDM/ldm/tasks.json` | `~/Library/Caches/LDM/ldm/temp/` | `~/Library/LaunchAgents/com.ldm.ldm.plist` |

Temp files are named `<task id>.part`; HLS tasks use `<task id>.parts/` and remove it when finished. `TempDirectory` can be changed in Settings.

Configuration keys: `DownloadDirectory`, `TempDirectory`, `MaxConnections`, `ConnectionsAtOnce`, `BandWidthLimit`, `UseUAgent`, `DefaultAgent`, `_ProxyType`, `_ProxyAddress`, `_ProxyPort`, `_UserName`, `_PassWord`, `ChromePanel`, `FoxPanel`, `EdgePanel`, `CompletionDialog`, `MinimizeToTray`, `AppAutoStart`, `ThemeMode`, `VerifyHash`.

## Packaging

Run from `src/ldm` (or repo root for the extension):

| Script | Output / purpose |
| --- | --- |
| `src/ldm/install.sh` | Installs the binary, icon, desktop entry and XDG autostart entry for the current user (default prefix `~/.local`, no root; builds first if needed). Supports `PREFIX`, `XDG_DATA_HOME`, `XDG_CONFIG_HOME`, `DESTDIR`. |
| `src/ldm/uninstall.sh` | Removes the four installed files only; keeps configuration, task state and downloaded files. |
| `src/ldm/package.sh` | Builds and produces `dist/ldm-<version>-linux-x86_64.tar.gz` (+ `.sha256`), containing the binary, icon, `install.sh`, `uninstall.sh` and `README.txt`. |
| `src/ldm/package_deb.sh` | Builds (if needed) and produces `dist/ldm_<version>_<arch>.deb` (+ `.sha256`) using `ar`/`tar` (no `dpkg-deb` dependency). Supports `VERSION` (default `3.0.0`), `ARCH` (default `amd64`), `DIST_DIR`. |
| `extension/package_extension.sh` | Zips `extension/chrome/` into `dist/ldm-chrome-extension-3.0.0.zip` (+ `.sha256`); ZIP root is `manifest.json`. Supports `DIST_DIR`. |

Windows and macOS artifacts are produced by [`.github/workflows/release.yml`](.github/workflows/release.yml) on tags `v*`, manual `workflow_dispatch` with a `tag` input, or pull requests targeting `master` (PR runs build and smoke-test packages only and skip `publish`):

- Linux (`ubuntu-22.04`): installs Qt5 dev packages, builds, runs `package_deb.sh` and `package.sh`, uploads `.deb`, `.tar.gz` and `.sha256`.
- Windows (`windows-2022`): MSVC 2019 x64 + Qt 5.15.2 `msvc2019_64`, builds with qmake/nmake, deploys with `windeployqt` plus the OpenSSL 1.1 runtime DLLs, creates the portable ZIP (`ldm-3.0.0-windows-x64.zip`) and the NSIS installer from [`packaging/windows/ldm.nsi`](packaging/windows/ldm.nsi) (`ldm-3.0.0-windows-x64-setup.exe`), plus `.sha256` for both. Both the extracted ZIP and the NSIS-installed app are smoke-tested over HTTPS with external OpenSSL removed from `PATH`.
- macOS (`macos-15-intel`): Qt 5.15.2 `clang_64`, qmake/make, `macdeployqt`, ad-hoc `codesign`, creates `ldm-3.0.0-macos-x86_64.dmg` (+ `.sha256`).
- Extension (`ubuntu-22.04`): runs `extension/package_extension.sh` and uploads the ZIP (+ `.sha256`).
- Publish job: downloads all artifacts and uploads them to the GitHub Release with `gh release upload --clobber`.

## Platform differences

| Capability | Linux | Windows | macOS |
| --- | --- | --- | --- |
| Notifications | `org.freedesktop.Notifications` D-Bus service; falls back to tray balloon | `QSystemTrayIcon::showMessage` (tray balloon / toast) | `QSystemTrayIcon::showMessage` (Notification Center) |
| Autostart | XDG autostart file `~/.config/autostart/ldm.desktop` (`--minimized`) | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\LDM` = `"<exe path>" --minimized` | LaunchAgent `~/Library/LaunchAgents/com.ldm.ldm.plist` (`RunAtLoad=true`, `--minimized`) |
| Theme detection | XDG Desktop Portal `org.freedesktop.portal.Settings` (`org.freedesktop.appearance color-scheme`) with live `SettingChanged`; falls back to platform palette | Registry `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` value `AppsUseLightTheme` (0 dark / 1 light); falls back to palette | `/usr/bin/defaults read -g AppleInterfaceStyle` (`Dark` = dark); falls back to light/palette |
| System theme refresh | Live via portal | Restart the app (or switch ThemeMode away and back) to re-detect | Restart the app (or switch ThemeMode away and back) to re-detect (no live watch) |
| Fonts | `Noto Sans CJK SC`, `Noto Sans Mono CJK SC` | `Microsoft YaHei UI` / `Microsoft YaHei` / `Segoe UI`; `Consolas` / `Cascadia Mono` / `Courier New` | `PingFang SC` / `Hiragino Sans GB` / `Helvetica Neue`; `SF Mono` / `Menlo` / `Courier New` |
| Single instance | Lock file + local socket in runtime dir (`uid`) | Lock file + named pipe `ldm-<USERNAME>` | Lock file + local socket in runtime dir (`uid`) |
| Code signing | n/a | Not signed (SmartScreen warning on first run) | Ad-hoc signed, not notarized (Gatekeeper; right-click Open or `xattr`) |
| Release architecture | x86_64 | x64 | x86_64 only (Apple Silicon needs Rosetta 2) |

Notes:

- `--headless` mode does not show notifications.
- Manual theme selection (Light / Dark) always works on every platform; "Follow system" only affects the automatic resolution.
- Windows and macOS builds are compiled and packaged by CI (`windows-2022` / `macos-15-intel`); runtime behavior on those platforms relies on Qt's cross-platform APIs and may need real-machine feedback.
- Windows and macOS have no local automated test run; the shared engine is validated by the C++/Python tests on Linux.

## Differences from the original Windows NDM / Limitations

- No video sniffing in the desktop app (sniffing is done by the browser extension's media panel; the bundled Chrome extension provides its own page panel; `6:media` direct links are downloaded as regular files).
- Live HLS is not supported (playlists without `#EXT-X-ENDLIST` are downloaded once as a snapshot); SAMPLE-AES / DRM encryption is not supported.
- No TS→MP4 remuxing and no ffmpeg invocation; no WebM→MKV muxing.
- No NTLM / Kerberos authentication and no PAC automatic proxy.
- Does not read the Windows registry for settings (except theme detection and autostart); unused `3:` fields in the extension protocol are ignored.
- Browser panels (`ShowPanel*`) only maintain and broadcast the toggle state; the desktop app does not draw an in-page panel itself (the bundled Chrome extension's content script renders its own panel).

## Tests

Test scripts and standalone C++ test programs live in `tests/`.

Python and Node tests (from the repository root):

```bash
python3 tests/testserver.py --port 18080 &   # local test HTTP server (Range/redirect/chunked/echo/HLS endpoints)
python3 tests/ws_client_test.py              # WebSocket protocol test simulating the official extension (37 checks)
python3 tests/hls_test.py                    # HLS download/parsing/AES decryption/error handling (34 checks)
python3 tests/chrome_extension_e2e.py        # real headless Chrome + bundled extension E2E
python3 tests/chrome_e2e.py                  # real headless Chrome + official NDM extension E2E (needs artifacts/extension/ext_chrome)
node tests/extension_protocol_test.mjs       # Chrome extension protocol/message-building unit tests
```

> Note: `ws_client_test.py` / `hls_test.py` start an isolated test instance and use `127.0.0.1:10007`. Close any running LDM instance first, otherwise test clients will connect to the running app. The Chrome E2E tests require `/opt/google/chrome/chrome` and start their own test server/instance.

Standalone C++ test programs (no GUI; compile commands are in the header comments of each file):

- `aes128_test.cpp`: FIPS-197 AES-128 block vectors, NIST SP 800-38A CBC vectors, PKCS#7 padding and invalid-input cases.
- `hash_utils_test.cpp`: expected hash parsing (MD5/SHA-256), `Content-MD5` / `Digest` / `Repr-Digest` parsing and single-pass file hashing.
- `hash_verify_test.cpp`: download-completion verification pipeline (server digest, mismatch, re-download, `VerifyHash` toggle, 206 digest ignored).
- `theme_test.cpp`: theme tokens, light/dark resolution and font helpers without a GUI.
- `tray_icon_test.cpp`: tray icon rendering per state.
- `pause_resume_test.cpp`: core pause/resume logic (8 checks).
- `hls_pause_test.cpp`: HLS pause/resume (skips completed segments) and temp directory cleanup.
- `task_json_test.cpp`: HLS task JSON persistence round-trip.
- `autostart_test.cpp`: autostart file read/write and settings reflection.
- `notify_test.cpp`: `taskAdded` signal path (tray notification trigger).
- `migration_test.cpp`: legacy data migration for config, task state, temp files and autostart (path rewriting, no overwrite, idempotency).

## License

This project is open source under [GPL-3.0](LICENSE).
