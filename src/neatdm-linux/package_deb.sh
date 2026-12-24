#!/usr/bin/env bash
set -euo pipefail

# 打包 neatdm-linux 为 Debian .deb 安装包（不依赖 dpkg-deb，仅用 ar/tar）
# 产物：dist/neatdm-linux_<版本>_<架构>.deb 及 .sha256
# 环境变量：VERSION（默认 1.0.0）、ARCH（默认 amd64）、DIST_DIR（默认仓库根目录 dist/）
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VERSION="${VERSION:-1.0.0}"
ARCH="${ARCH:-amd64}"
DIST_DIR="${DIST_DIR:-$SCRIPT_DIR/../../dist}"

DEB_NAME="neatdm-linux_${VERSION}_${ARCH}.deb"

# 若尚未构建则先构建发布版可执行文件
if [ ! -x "$SCRIPT_DIR/build/neatdm-linux" ]; then
    echo "==> 构建 neatdm-linux"
    mkdir -p "$SCRIPT_DIR/build"
    (cd "$SCRIPT_DIR/build" && { [ -f Makefile ] || qmake ..; } && make -j"$(nproc)")
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
STAGE="$WORK/stage"

echo "==> 暂存安装文件"
mkdir -p \
    "$STAGE/DEBIAN" \
    "$STAGE/usr/bin" \
    "$STAGE/usr/share/applications" \
    "$STAGE/usr/share/icons/hicolor/scalable/apps"

install -m755 "$SCRIPT_DIR/build/neatdm-linux" "$STAGE/usr/bin/neatdm-linux"
install -m644 "$SCRIPT_DIR/resources/neatdm-linux.svg" \
    "$STAGE/usr/share/icons/hicolor/scalable/apps/neatdm-linux.svg"

cat > "$STAGE/usr/share/applications/neatdm-linux.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Neat Download Manager for Linux
Comment=兼容 NDM 浏览器扩展的下载器
Exec=neatdm-linux
Icon=neatdm-linux
Terminal=false
Categories=Network;FileTransfer;
StartupNotify=true
StartupWMClass=neatdm-linux
EOF
chmod 644 "$STAGE/usr/share/applications/neatdm-linux.desktop"

INSTALLED_SIZE="$(du -sk "$STAGE/usr" | cut -f1)"

cat > "$STAGE/DEBIAN/control" <<EOF
Package: neatdm-linux
Version: ${VERSION}
Section: net
Priority: optional
Architecture: ${ARCH}
Maintainer: RabbitAn <97924725+RabbitAn@users.noreply.github.com>
Homepage: https://github.com/RabbitAn/neatdm-linux
Depends: libc6 (>= 2.35), libstdc++6 (>= 10), libgcc-s1, libqt5core5a (>= 5.15) | libqt5core5t64 (>= 5.15), libqt5gui5 (>= 5.15) | libqt5gui5t64 (>= 5.15), libqt5widgets5 (>= 5.15) | libqt5widgets5t64 (>= 5.15), libqt5network5 (>= 5.15) | libqt5network5t64 (>= 5.15), libqt5dbus5 (>= 5.15) | libqt5dbus5t64 (>= 5.15), libqt5concurrent5 (>= 5.15) | libqt5concurrent5t64 (>= 5.15), libqt5svg5 (>= 5.15)
Recommends: fonts-noto-cjk
Installed-Size: ${INSTALLED_SIZE}
Description: Neat Download Manager for Linux
 兼容 NDM 浏览器扩展的下载器，支持 HTTP/HTTPS 多线程下载、
 HLS 流媒体下载、浏览器扩展接管与系统托盘。
EOF
chmod 644 "$STAGE/DEBIAN/control"

cat > "$STAGE/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
update-desktop-database -q /usr/share/applications || true
gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
exit 0
EOF
chmod 755 "$STAGE/DEBIAN/postinst"

cat > "$STAGE/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
update-desktop-database -q /usr/share/applications || true
gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
exit 0
EOF
chmod 755 "$STAGE/DEBIAN/postrm"

echo "==> 生成 deb 归档"
printf '2.0\n' > "$WORK/debian-binary"
tar --owner=0 --group=0 --numeric-owner -czf "$WORK/control.tar.gz" -C "$STAGE/DEBIAN" .
tar --owner=0 --group=0 --numeric-owner -czf "$WORK/data.tar.gz" -C "$STAGE" ./usr

mkdir -p "$DIST_DIR"
DIST_DIR="$(cd "$DIST_DIR" && pwd)"
DEB_PATH="$DIST_DIR/$DEB_NAME"
rm -f "$DEB_PATH"
(cd "$WORK" && ar rc "$DEB_PATH" debian-binary control.tar.gz data.tar.gz)
(cd "$DIST_DIR" && sha256sum "$DEB_NAME" > "$DEB_NAME.sha256")

echo "==> 打包完成：$DEB_PATH"
echo "    $(du -h "$DEB_PATH" | cut -f1)  $(cat "$DIST_DIR/$DEB_NAME.sha256")"
