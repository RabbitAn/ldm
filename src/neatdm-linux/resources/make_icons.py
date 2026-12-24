#!/usr/bin/env python3
"""从 resources/neatdm-linux.svg 生成 Windows .ico 与 macOS .icns 图标。

PNG 由 rsvg-convert 渲染，ICO/ICNS 容器仅用 Python 标准库写入。
生成物提交入库，CI 构建不依赖 rsvg。
"""

import os
import shutil
import struct
import subprocess
import sys
import tempfile

RES_DIR = os.path.dirname(os.path.abspath(__file__))
SVG_PATH = os.path.join(RES_DIR, "neatdm-linux.svg")
ICO_PATH = os.path.join(RES_DIR, "neatdm.ico")
ICNS_PATH = os.path.join(RES_DIR, "neatdm.icns")

# Windows ICO 条目尺寸
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]

# macOS ICNS 块类型与像素尺寸（含 @2x 对应的大尺寸）
ICNS_BLOCKS = [
    ("icp4", 16),
    ("icp5", 32),
    ("icp6", 64),
    ("ic07", 128),
    ("ic08", 256),
    ("ic09", 512),
    ("ic10", 1024),
]


def render_png(size, out_dir):
    """用 rsvg-convert 将 SVG 渲染为指定尺寸的 PNG，返回 PNG 字节。"""
    out_path = os.path.join(out_dir, "icon-%d.png" % size)
    cmd = [
        "rsvg-convert",
        "-w", str(size),
        "-h", str(size),
        SVG_PATH,
        "-o", out_path,
    ]
    subprocess.run(cmd, check=True)
    with open(out_path, "rb") as f:
        data = f.read()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise RuntimeError("rsvg-convert 输出不是 PNG：%s" % out_path)
    return data


def write_ico(entries, path):
    """写入 ICO：ICONDIR + ICONDIRENTRY 目录 + PNG 负载。"""
    header = struct.pack("<HHH", 0, 1, len(entries))
    offset = 6 + 16 * len(entries)
    directory = b""
    payloads = b""
    for size, data in entries:
        dim = 0 if size >= 256 else size
        directory += struct.pack(
            "<BBBBHHII",
            dim,        # 宽度（0 表示 256）
            dim,        # 高度（0 表示 256）
            0,          # 调色板颜色数
            0,          # 保留
            1,          # 颜色平面数
            32,         # 每像素位数
            len(data),  # 图像数据长度
            offset,     # 图像数据偏移
        )
        payloads += data
        offset += len(data)
    with open(path, "wb") as f:
        f.write(header + directory + payloads)


def write_icns(blocks, path):
    """写入 ICNS：icns 头 + 各类型 PNG 块。"""
    body = b""
    for block_type, data in blocks:
        body += block_type.encode("ascii") + struct.pack(">I", 8 + len(data)) + data
    total = 8 + len(body)
    with open(path, "wb") as f:
        f.write(b"icns" + struct.pack(">I", total) + body)


def main():
    if shutil.which("rsvg-convert") is None:
        print("错误：未找到 rsvg-convert，请先安装 librsvg", file=sys.stderr)
        return 1
    tmp_dir = tempfile.mkdtemp(prefix="neatdm-icons-")
    try:
        rendered = {}
        for size in sorted(set(ICO_SIZES) | {s for _, s in ICNS_BLOCKS}):
            rendered[size] = render_png(size, tmp_dir)
        write_ico([(s, rendered[s]) for s in ICO_SIZES], ICO_PATH)
        write_icns([(t, rendered[s]) for t, s in ICNS_BLOCKS], ICNS_PATH)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)
    print("已生成：")
    print("  %s（%d 个尺寸）" % (ICO_PATH, len(ICO_SIZES)))
    print("  %s（%d 个块）" % (ICNS_PATH, len(ICNS_BLOCKS)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
