#!/usr/bin/env bash
set -euo pipefail

# 安装 LDM：程序、图标、应用菜单项与开机自启项
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

PREFIX="${PREFIX:-$HOME/.local}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}"
DESTDIR="${DESTDIR:-}"

EXE_PATH="$PREFIX/bin/ldm"

# 源码目录：若尚未构建则先构建；安装包目录：直接使用随包的可执行文件与图标
if [ -f "$SCRIPT_DIR/build/ldm" ]; then
    BIN="$SCRIPT_DIR/build/ldm"
elif [ -f "$SCRIPT_DIR/ldm" ]; then
    BIN="$SCRIPT_DIR/ldm"
else
    mkdir -p "$SCRIPT_DIR/build"
    (cd "$SCRIPT_DIR/build" && { [ -f Makefile ] || qmake ../ldm.pro; } && make -j"$(nproc)")
    BIN="$SCRIPT_DIR/build/ldm"
fi
if [ -f "$SCRIPT_DIR/resources/ldm.svg" ]; then
    ICON="$SCRIPT_DIR/resources/ldm.svg"
else
    ICON="$SCRIPT_DIR/ldm.svg"
fi

# 安装可执行文件
install -Dm755 "$BIN" "$DESTDIR$EXE_PATH"

# 安装图标
install -Dm644 "$ICON" \
    "$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/ldm.svg"

# 写入应用菜单项
mkdir -p "$DESTDIR$DATA_DIR/applications"
cat > "$DESTDIR$DATA_DIR/applications/ldm.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=LDM
Comment=兼容 NDM 浏览器扩展的下载器
Exec="$EXE_PATH"
Icon=ldm
Terminal=false
Categories=Network;FileTransfer;
StartupNotify=true
StartupWMClass=ldm
EOF

# 写入开机自启项
mkdir -p "$DESTDIR$CONFIG_DIR/autostart"
cat > "$DESTDIR$CONFIG_DIR/autostart/ldm.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=LDM
Exec="$EXE_PATH" --minimized
Terminal=false
X-GNOME-Autostart-enabled=true
EOF

# 刷新菜单与图标缓存，避免 GNOME 继续显示旧图标
if [ -z "$DESTDIR" ]; then
    update-desktop-database -q "$DATA_DIR/applications" 2>/dev/null || true
    gtk-update-icon-cache -q -t -f "$DATA_DIR/icons/hicolor" 2>/dev/null || true
fi

echo "已安装："
echo "  程序：$DESTDIR$EXE_PATH"
echo "  图标：$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/ldm.svg"
echo "  菜单：$DESTDIR$DATA_DIR/applications/ldm.desktop"
echo "  自启：$DESTDIR$CONFIG_DIR/autostart/ldm.desktop"
echo "卸载请运行：$SCRIPT_DIR/uninstall.sh"
