#!/usr/bin/env bash
set -euo pipefail

# 安装 neatdm-linux：程序、图标、应用菜单项与开机自启项
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

PREFIX="${PREFIX:-$HOME/.local}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}"
DESTDIR="${DESTDIR:-}"

EXE_PATH="$PREFIX/bin/neatdm-linux"

# 源码目录：若尚未构建则先构建；安装包目录：直接使用随包的可执行文件与图标
if [ -f "$SCRIPT_DIR/build/neatdm-linux" ]; then
    BIN="$SCRIPT_DIR/build/neatdm-linux"
elif [ -f "$SCRIPT_DIR/neatdm-linux" ]; then
    BIN="$SCRIPT_DIR/neatdm-linux"
else
    mkdir -p "$SCRIPT_DIR/build"
    (cd "$SCRIPT_DIR/build" && { [ -f Makefile ] || qmake ..; } && make -j"$(nproc)")
    BIN="$SCRIPT_DIR/build/neatdm-linux"
fi
if [ -f "$SCRIPT_DIR/resources/neatdm-linux.svg" ]; then
    ICON="$SCRIPT_DIR/resources/neatdm-linux.svg"
else
    ICON="$SCRIPT_DIR/neatdm-linux.svg"
fi

# 安装可执行文件
install -Dm755 "$BIN" "$DESTDIR$EXE_PATH"

# 安装图标
install -Dm644 "$ICON" \
    "$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg"

# 写入应用菜单项
mkdir -p "$DESTDIR$DATA_DIR/applications"
cat > "$DESTDIR$DATA_DIR/applications/neatdm-linux.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Neat Download Manager for Linux
Comment=兼容 NDM 浏览器扩展的下载器
Exec=$EXE_PATH
Icon=neatdm-linux
Terminal=false
Categories=Network;FileTransfer;
StartupNotify=true
StartupWMClass=neatdm-linux
EOF

# 写入开机自启项
mkdir -p "$DESTDIR$CONFIG_DIR/autostart"
cat > "$DESTDIR$CONFIG_DIR/autostart/neatdm-linux.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Neat Download Manager for Linux
Exec="$EXE_PATH" --minimized
Terminal=false
X-GNOME-Autostart-enabled=true
EOF

echo "已安装："
echo "  程序：$DESTDIR$EXE_PATH"
echo "  图标：$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg"
echo "  菜单：$DESTDIR$DATA_DIR/applications/neatdm-linux.desktop"
echo "  自启：$DESTDIR$CONFIG_DIR/autostart/neatdm-linux.desktop"
echo "卸载请运行：$SCRIPT_DIR/uninstall.sh"
