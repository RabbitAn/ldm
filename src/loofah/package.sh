#!/usr/bin/env bash
set -euo pipefail

# 打包 Loofah：构建发布版可执行文件，生成可直接分发/安装的 tar.gz 包
# 产物：dist/loofah-<版本>-linux-x86_64.tar.gz
# 解压后运行其中的 install.sh 即可安装到当前用户（~/.local），无需 root。
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${VERSION:-2.0.0}"
DIST_DIR="${DIST_DIR:-$SCRIPT_DIR/../../dist}"
PKG_NAME="loofah-$VERSION-linux-x86_64"

echo "==> 构建 $PKG_NAME"
mkdir -p "$SCRIPT_DIR/build"
(cd "$SCRIPT_DIR/build" && qmake ../loofah.pro && make -j"$(nproc)")

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
PKG_DIR="$STAGE/$PKG_NAME"
mkdir -p "$PKG_DIR"

install -m755 "$SCRIPT_DIR/build/loofah" "$PKG_DIR/loofah"
install -m644 "$SCRIPT_DIR/resources/loofah.svg" "$PKG_DIR/loofah.svg"
install -m755 "$SCRIPT_DIR/install.sh" "$PKG_DIR/install.sh"
install -m755 "$SCRIPT_DIR/uninstall.sh" "$PKG_DIR/uninstall.sh"

cat > "$PKG_DIR/README.txt" <<'TXT'
Loofah for Linux（loofah）

安装（当前用户，无需 root）：
    ./install.sh
    安装后程序位于 ~/.local/bin/loofah，并创建应用菜单项、图标与开机自启项。

卸载：
    ./uninstall.sh
    （配置与下载数据会保留）

直接运行（不安装）：
    ./loofah
TXT

mkdir -p "$DIST_DIR"
TARBALL="$DIST_DIR/$PKG_NAME.tar.gz"
tar -C "$STAGE" -czf "$TARBALL" "$PKG_NAME"
(cd "$DIST_DIR" && sha256sum "$PKG_NAME.tar.gz" > "$PKG_NAME.tar.gz.sha256")

echo "==> 打包完成：$TARBALL"
echo "    $(du -h "$TARBALL" | cut -f1)  $(cat "$DIST_DIR/$PKG_NAME.tar.gz.sha256")"
