#!/usr/bin/env bash
set -euo pipefail

# 卸载 LDM：仅删除安装的程序、图标、菜单项与自启项，保留配置与下载数据
PREFIX="${PREFIX:-$HOME/.local}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}"
DESTDIR="${DESTDIR:-}"

rm -f "$DESTDIR$PREFIX/bin/ldm"
rm -f "$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/ldm.svg"
rm -f "$DESTDIR$DATA_DIR/applications/ldm.desktop"
rm -f "$DESTDIR$CONFIG_DIR/autostart/ldm.desktop"

# 刷新菜单与图标缓存，移除已删除的图标
if [ -z "$DESTDIR" ]; then
    update-desktop-database -q "$DATA_DIR/applications" 2>/dev/null || true
    gtk-update-icon-cache -q -t -f "$DATA_DIR/icons/hicolor" 2>/dev/null || true
fi

echo "已卸载 ldm（配置与下载数据保留）。"
