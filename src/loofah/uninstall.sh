#!/usr/bin/env bash
set -euo pipefail

# 卸载 neatdm-linux：仅删除安装的程序、图标、菜单项与自启项，保留配置与下载数据
PREFIX="${PREFIX:-$HOME/.local}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}"
DESTDIR="${DESTDIR:-}"

rm -f "$DESTDIR$PREFIX/bin/neatdm-linux"
rm -f "$DESTDIR$DATA_DIR/icons/hicolor/scalable/apps/neatdm-linux.svg"
rm -f "$DESTDIR$DATA_DIR/applications/neatdm-linux.desktop"
rm -f "$DESTDIR$CONFIG_DIR/autostart/neatdm-linux.desktop"

echo "已卸载 neatdm-linux（配置与下载数据保留）。"
