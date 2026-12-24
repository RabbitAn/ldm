#!/usr/bin/env python3
"""NDM 测试用 HTTP 服务器。

端点：
  /file/<name>?size=N[&cd=1][&digest=sha256|md5|bad-sha256|bad-md5][&digest_206=...]
                               支持 Range（206），返回确定性内容，可选 Content-Disposition；
                               digest 仅在 200 响应附加摘要头，digest_206 额外附加到 206 响应（用于验证客户端忽略）
  /norange/<name>?size=N[&digest=...]
                               忽略 Range，总是 200 全量，digest 在 200 响应附加摘要头
  /chunked/<name>?size=N       分块传输（无 Content-Length）
  /redirect/<name>?size=N      302 -> /file/<name>?size=N
  /slow/<name>?size=N&rate=B   慢速（每 64KB sleep，模拟限速）
  /echo                        回显请求信息（method/headers/body）
  /headers/<name>?size=N       返回确定性内容，同时记录请求头到日志
  /big/<name>?size=N           支持 Range；同 /file
  /flakyprobe/<name>?size=N&fails=K  前 K 次连接直接关闭（模拟 Connection closed），之后同 /file
  /hls/<name>                  HLS 测试播放列表与分片（plain/master/crlf/aes/byrange/fmp4/slow/flaky/badseg）
日志：每个请求打印一行 "METHOD PATH RANGE HEADER..."
依赖：`openssl` 命令行工具仅用于测试（生成 HLS AES-128 加密测试数据），不是运行时依赖。
"""
import argparse
import base64
import hashlib
import json
import re
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs, unquote

LOCK = threading.Lock()


def make_content(size: int, seed: int = 0) -> bytes:
    # 确定性内容：按 64KB 块生成，便于校验
    out = bytearray()
    i = 0
    while i < size:
        n = min(65536, size - i)
        h = hashlib.sha256(f"{seed}:{i // 65536}".encode()).digest()
        block = (h * ((n // len(h)) + 1))[:n]
        out += block
        i += n
    return bytes(out)


def content_sha256(size: int, seed: int = 0) -> str:
    return hashlib.sha256(make_content(size, seed)).hexdigest()


# ---------------- HLS 测试数据 ----------------
HLS_KEY = bytes(range(16))
HLS_KEY_HEX = HLS_KEY.hex()
HLS_AES_IV1_HEX = "0f0e0d0c0b0a09080706050403020100"
HLS_FLAKY_COUNTS = {}
FLAKY_PROBE_COUNTS = {}

# 分片前缀 -> (大小, 起始 seed)
HLS_SEGMENT_SPECS = {
    "plain": (60000, 100),
    "low": (40000, 300),
    "high": (40000, 200),
    "crlf": (30000, 900),
    "aes": (30000, 400),
    "fmp4": (40000, 610),
    "slow": (150000, 700),
    "flaky": (30000, 800),
    "bad": (30000, 820),
}


def _aes_encrypt(data: bytes, iv_hex: str) -> bytes:
    import subprocess
    p = subprocess.run(["openssl", "enc", "-aes-128-cbc", "-K", HLS_KEY_HEX, "-iv", iv_hex],
                       input=data, capture_output=True, check=True)
    return p.stdout


def hls_plain_expected() -> bytes:
    return b"".join(make_content(60000, 100 + i) for i in range(4))


def hls_master_expected() -> bytes:
    return b"".join(make_content(40000, 200 + i) for i in range(2))


def hls_crlf_expected() -> bytes:
    return b"".join(make_content(30000, 900 + i) for i in range(2))


def hls_aes_expected() -> bytes:
    # 下载端解密后的明文拼接结果
    return b"".join(make_content(30000, 400 + i) for i in range(3))


def hls_byrange_expected() -> bytes:
    return make_content(90000, 500)


def hls_fmp4_expected() -> bytes:
    return make_content(1024, 600) + b"".join(make_content(40000, 610 + i) for i in range(2))


def hls_slow_expected() -> bytes:
    return b"".join(make_content(150000, 700 + i) for i in range(6))


def hls_flaky_expected() -> bytes:
    return b"".join(make_content(30000, 800 + i) for i in range(2))


def _hls_text(lines, crlf=False) -> bytes:
    return ("\r\n".join(lines) + "\r\n" if crlf else "\n".join(lines) + "\n").encode("utf-8")


def _build_hls_playlists():
    p = {}

    lines = ["#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:10",
             "#EXT-X-MEDIA-SEQUENCE:0"]
    for i in range(4):
        lines += ["#EXTINF:10.0,", f"plain-{i}.ts"]
    lines.append("#EXT-X-ENDLIST")
    p["plain.m3u8"] = _hls_text(lines)

    p["master.m3u8"] = _hls_text([
        "#EXTM3U",
        "#EXT-X-STREAM-INF:BANDWIDTH=500000",
        "low.m3u8",
        "#EXT-X-STREAM-INF:BANDWIDTH=2000000",
        "high.m3u8",
    ])
    for variant in ("low", "high"):
        lines = ["#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:10",
                 "#EXT-X-MEDIA-SEQUENCE:0"]
        for i in range(2):
            lines += ["#EXTINF:10.0,", f"{variant}-{i}.ts"]
        lines.append("#EXT-X-ENDLIST")
        p[f"{variant}.m3u8"] = _hls_text(lines)

    # UTF-8 BOM、CRLF、注释、未知标签与空行
    p["crlf.m3u8"] = b"\xef\xbb\xbf" + _hls_text([
        "#EXTM3U",
        "#EXT-X-VERSION:3",
        "#EXT-X-TARGETDURATION:10",
        "# comment",
        "#EXT-X-PROGRAM-DATE-TIME:2026-01-01T00:00:00Z",
        "#EXT-X-MEDIA-SEQUENCE:0",
        "#EXTINF:10.0,",
        "crlf-0.ts",
        "",
        "#EXTINF:10.0,",
        "crlf-1.ts",
        "#EXT-X-ENDLIST",
    ], crlf=True)

    p["aes.m3u8"] = _hls_text([
        "#EXTM3U",
        "#EXT-X-VERSION:3",
        "#EXT-X-TARGETDURATION:10",
        "#EXT-X-MEDIA-SEQUENCE:5",
        f'#EXT-X-KEY:METHOD=AES-128,URI="key.bin",IV=0x{HLS_AES_IV1_HEX}',
        "#EXTINF:10.0,",
        "aes-0.ts",
        "#EXTINF:10.0,",
        "aes-1.ts",
        '#EXT-X-KEY:URI="key.bin",METHOD=AES-128',
        "#EXTINF:10.0,",
        "aes-2.ts",
        "#EXT-X-ENDLIST",
    ])

    p["byrange.m3u8"] = _hls_text([
        "#EXTM3U",
        "#EXT-X-VERSION:4",
        "#EXT-X-TARGETDURATION:10",
        "#EXT-X-MEDIA-SEQUENCE:0",
        "#EXTINF:10.0,",
        "#EXT-X-BYTERANGE:30000@0",
        "all.ts",
        "#EXTINF:10.0,",
        "#EXT-X-BYTERANGE:30000",
        "all.ts",
        "#EXTINF:10.0,",
        "#EXT-X-BYTERANGE:30000",
        "all.ts",
        "#EXT-X-ENDLIST",
    ])

    p["fmp4.m3u8"] = _hls_text([
        "#EXTM3U",
        "#EXT-X-VERSION:7",
        "#EXT-X-TARGETDURATION:10",
        "#EXT-X-MEDIA-SEQUENCE:0",
        '#EXT-X-MAP:URI="init.mp4"',
        "#EXTINF:10.0,",
        "fmp4-0.m4s",
        "#EXTINF:10.0,",
        "fmp4-1.m4s",
        "#EXT-X-ENDLIST",
    ])

    lines = ["#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:10",
             "#EXT-X-MEDIA-SEQUENCE:0"]
    for i in range(6):
        lines += ["#EXTINF:10.0,", f"slow-{i}.ts"]
    lines.append("#EXT-X-ENDLIST")
    p["slow.m3u8"] = _hls_text(lines)

    p["flaky.m3u8"] = _hls_text([
        "#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:10",
        "#EXT-X-MEDIA-SEQUENCE:0",
        "#EXTINF:10.0,", "flaky-0.ts",
        "#EXTINF:10.0,", "flaky-1.ts",
        "#EXT-X-ENDLIST",
    ])

    p["badseg.m3u8"] = _hls_text([
        "#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:10",
        "#EXT-X-MEDIA-SEQUENCE:0",
        "#EXTINF:10.0,", "bad-0.ts",
        "#EXTINF:10.0,", "bad-1.ts",
        "#EXT-X-ENDLIST",
    ])
    return p


HLS_PLAYLISTS = _build_hls_playlists()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "NDMTest/1.0"

    def log_message(self, fmt, *args):
        pass

    def _log(self, extra=""):
        rng = self.headers.get("Range", "-")
        ua = self.headers.get("User-Agent", "-")
        ref = self.headers.get("Referer", "-")
        ck = self.headers.get("Cookie", "-")
        with LOCK:
            print(f"REQ {self.command} {self.path} RANGE={rng} UA={ua!r} REF={ref!r} CK={ck!r} {extra}", flush=True)

    def _parse(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        size = int(q.get("size", ["1048576"])[0])
        seed = int(q.get("seed", ["0"])[0])
        return u, q, size, seed

    def _send_digest_header(self, data, mode):
        # 按 digest 参数附加摘要响应头：sha256/md5 为正确摘要，bad-* 为错误摘要
        if mode == "sha256":
            self.send_header("Digest", "sha-256=" + base64.b64encode(hashlib.sha256(data).digest()).decode())
        elif mode == "bad-sha256":
            wrong = hashlib.sha256(data + b"bad").digest()
            self.send_header("Digest", "sha-256=" + base64.b64encode(wrong).decode())
        elif mode == "md5":
            self.send_header("Content-MD5", base64.b64encode(hashlib.md5(data).digest()).decode())
        elif mode == "bad-md5":
            wrong = hashlib.md5(data + b"bad").digest()
            self.send_header("Content-MD5", base64.b64encode(wrong).decode())

    def _send_content(self, size, seed, cd=None, allow_range=True, chunked=False, rate=0, head=False,
                      data=None, digest=None, digest_206=None):
        if data is None:
            data = make_content(size, seed)
        size = len(data)
        rng = self.headers.get("Range")
        start, end = 0, size - 1
        partial = False
        if allow_range and rng and rng.startswith("bytes="):
            spec = rng.split("=", 1)[1].split(",")[0].strip()
            a, _, b = spec.partition("-")
            try:
                if a == "":
                    start = max(0, size - int(b)); end = size - 1
                else:
                    start = int(a)
                    end = int(b) if b else size - 1
                end = min(end, size - 1)
                if start > end or start >= size:
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{size}")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                partial = True
            except ValueError:
                pass
        body = data[start:end + 1]
        self.send_response(206 if partial else 200)
        # 摘要头仅附加到 200 全量响应；206 仅在显式指定 digest_206 时附加（测试忽略逻辑）
        if not partial and digest:
            self._send_digest_header(body, digest)
        if partial and digest_206:
            self._send_digest_header(body, digest_206)
        self.send_header("Content-Type", "application/octet-stream")
        if allow_range:
            self.send_header("Accept-Ranges", "bytes")
        if partial:
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        if cd:
            self.send_header("Content-Disposition", cd)
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            if head:
                return
            pos = 0
            while pos < len(body):
                n = min(65536, len(body) - pos)
                chunk = body[pos:pos + n]
                self.wfile.write(f"{n:x}\r\n".encode() + chunk + b"\r\n")
                pos += n
                if rate:
                    time.sleep(n / rate)
            self.wfile.write(b"0\r\n\r\n")
            self.wfile.flush()
            return
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if head:
            return
        pos = 0
        try:
            while pos < len(body):
                n = min(65536, len(body) - pos)
                self.wfile.write(body[pos:pos + n])
                pos += n
                if rate:
                    time.sleep(n / rate)
            self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _send_body(self, body, content_type="text/plain"):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _hls(self, u, q):
        name = unquote(u.path[len("/hls/"):])
        rate = int(q.get("rate", ["0"])[0])
        if name in HLS_PLAYLISTS:
            self._send_body(HLS_PLAYLISTS[name], "text/plain")
            return
        if name == "key.bin":
            self._send_body(HLS_KEY, "application/octet-stream")
            return
        if name == "flaky-0.ts":
            with LOCK:
                HLS_FLAKY_COUNTS[name] = HLS_FLAKY_COUNTS.get(name, 0) + 1
                n = HLS_FLAKY_COUNTS[name]
            if n == 1:
                self.send_response(500)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            self._send_content(30000, 800, rate=rate)
            return
        if name == "bad-0.ts":
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if name == "all.ts":
            self._send_content(90000, 500, rate=rate)
            return
        if name == "init.mp4":
            self._send_content(1024, 600, rate=rate)
            return
        m = re.match(r"^(plain|low|high|crlf|aes|fmp4|slow|flaky|bad)-(\d+)\.(?:ts|m4s)$", name)
        if m:
            prefix, idx = m.group(1), int(m.group(2))
            size, base_seed = HLS_SEGMENT_SPECS[prefix]
            seed = base_seed + idx
            if prefix == "aes":
                iv = HLS_AES_IV1_HEX if idx < 2 else f"{5 + idx:032x}"
                data = _aes_encrypt(make_content(size, seed), iv)
                self._send_content(len(data), seed, rate=rate, data=data)
            elif prefix == "slow":
                self._send_content(size, seed, rate=rate or 80000)
            else:
                self._send_content(size, seed, rate=rate)
            return
        self.send_response(404)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_HEAD(self):
        self._log("HEAD")
        u, q, size, seed = self._parse()
        self._send_content(size, seed, cd=q.get("cd", [None])[0], head=True,
                           digest=q.get("digest", [None])[0])

    def do_GET(self):
        u, q, size, seed = self._parse()
        self._log()
        p = u.path
        digest = q.get("digest", [None])[0]
        digest_206 = q.get("digest_206", [None])[0]
        if p.startswith("/file/") or p.startswith("/big/"):
            self._send_content(size, seed, cd=q.get("cd", [None])[0],
                               digest=digest, digest_206=digest_206)
        elif p.startswith("/norange/"):
            self._send_content(size, seed, allow_range=False,
                               digest=digest, digest_206=digest_206)
        elif p.startswith("/chunked/"):
            self._send_content(size, seed, chunked=True)
        elif p.startswith("/redirect/"):
            name = p.split("/", 2)[2]
            self.send_response(302)
            self.send_header("Location", f"/file/{name}?size={size}&seed={seed}")
            self.send_header("Content-Length", "0")
            self.end_headers()
        elif p.startswith("/slow/"):
            rate = int(q.get("rate", ["262144"])[0])
            self._send_content(size, seed, rate=rate)
        elif p.startswith("/headers/"):
            self._send_content(size, seed)
        elif p.startswith("/flakyprobe/"):
            name = p.split("/", 2)[2]
            fails = int(q.get("fails", ["1"])[0])
            key = (name, size, seed)
            with LOCK:
                n = FLAKY_PROBE_COUNTS.get(key, 0)
                FLAKY_PROBE_COUNTS[key] = n + 1
            if n < fails:
                # 模拟服务器在返回响应前关闭连接（Qt 侧表现为 "Connection closed"）
                self.close_connection = True
                try:
                    self.connection.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
                return
            self._send_content(size, seed)
        elif p.startswith("/hls/"):
            self._hls(u, q)
        elif p == "/page":
            name = q.get("name", ["browser.bin"])[0]
            size = int(q.get("size", ["400000"])[0])
            seed = int(q.get("seed", ["7"])[0])
            html = (
                "<!doctype html><html><head><meta charset='utf-8'><title>NDM E2E Page</title></head><body>"
                f"<h1>E2E Download Page</h1>"
                f"<a id='dl' href='/file/{name}?size={size}&seed={seed}&cd=1' download='{name}'>Download {name}</a>"
                "</body></html>"
            ).encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Set-Cookie", "e2e=1; Path=/")
            self.send_header("Content-Length", str(len(html)))
            self.end_headers()
            self.wfile.write(html)
        elif p == "/echo":
            body = json.dumps({
                "method": self.command,
                "path": self.path,
                "headers": dict(self.headers.items()),
            }).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        else:
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length) if length > 0 else b""
        self._log(f"POSTBODY={body[:200]!r}")
        u, q, size, seed = self._parse()
        if u.path.startswith("/file/"):
            # 下载响应：返回确定性内容
            self._send_content(size, seed, cd=q.get("cd", [None])[0],
                               digest=q.get("digest", [None])[0])
        else:
            resp = json.dumps({
                "method": self.command,
                "path": self.path,
                "headers": dict(self.headers.items()),
                "body": base64.b64encode(body).decode(),
            }).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(resp)))
            self.end_headers()
            self.wfile.write(resp)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=18080)
    ap.add_argument("--host", default="127.0.0.1")
    args = ap.parse_args()
    srv = ThreadingHTTPServer((args.host, args.port), Handler)
    srv.daemon_threads = True
    print(f"LISTEN {args.host}:{args.port}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
