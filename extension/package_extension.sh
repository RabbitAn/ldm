#!/usr/bin/env bash
set -euo pipefail

# 打包 Chrome 扩展：将 extension/chrome/ 下所有文件写入 dist/loofah-chrome-extension-2.0.1.zip
# zip 根目录直接为 manifest.json 等文件，便于解压后通过“加载已解压的扩展程序”加载。
# 同时生成 .sha256 校验文件。
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC="$ROOT/extension/chrome"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
NAME="loofah-chrome-extension-2.0.1.zip"
OUT="$DIST_DIR/$NAME"

mkdir -p "$DIST_DIR"

python3 - "$SRC" "$OUT" <<'PY'
import os
import sys
import zipfile

src, out = sys.argv[1], sys.argv[2]
if not os.path.isdir(src):
    sys.stderr.write("缺少扩展目录: %s\n" % src)
    sys.exit(1)
if os.path.exists(out):
    os.remove(out)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zf:
    for root, dirs, files in os.walk(src):
        dirs.sort()
        files.sort()
        for name in files:
            full = os.path.join(root, name)
            rel = os.path.relpath(full, src).replace(os.sep, "/")
            zf.write(full, rel)
required = [
    "manifest.json",
    "bg.js",
    "protocol.js",
    "content.js",
    "popup.html",
    "popup.css",
    "popup.js",
    "_locales/en/messages.json",
    "_locales/zh_CN/messages.json",
    "icons/icon16.png",
    "icons/icon48.png",
    "icons/icon128.png",
]
with zipfile.ZipFile(out, "r") as zf:
    names = set(zf.namelist())
missing = [name for name in required if name not in names]
if missing:
    sys.stderr.write("打包结果缺少必要文件: %s\n" % ", ".join(missing))
    os.remove(out)
    sys.exit(1)
print("已生成: %s" % out)
PY

(cd "$DIST_DIR" && sha256sum "$NAME" > "$NAME.sha256")
echo "校验文件: $DIST_DIR/$NAME.sha256"
unzip -l "$OUT"
