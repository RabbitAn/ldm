#!/usr/bin/env python3
"""NDM 测试用 HTTP 服务器。

端点：
  /file/<name>?size=N[&cd=1]   支持 Range（206），返回确定性内容，可选 Content-Disposition
  /norange/<name>?size=N       忽略 Range，总是 200 全量
  /chunked/<name>?size=N       分块传输（无 Content-Length）
  /redirect/<name>?size=N      302 -> /file/<name>?size=N
  /slow/<name>?size=N&rate=B   慢速（每 64KB sleep，模拟限速）
  /echo                        回显请求信息（method/headers/body）
  /headers/<name>?size=N       返回确定性内容，同时记录请求头到日志
  /big/<name>?size=N           支持 Range；同 /file
日志：每个请求打印一行 "METHOD PATH RANGE HEADER..."
"""
import argparse
import base64
import hashlib
import json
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

    def _send_content(self, size, seed, cd=None, allow_range=True, chunked=False, rate=0, head=False):
        data = make_content(size, seed)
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

    def do_HEAD(self):
        self._log("HEAD")
        u, q, size, seed = self._parse()
        self._send_content(size, seed, cd=q.get("cd", [None])[0], head=True)

    def do_GET(self):
        u, q, size, seed = self._parse()
        self._log()
        p = u.path
        if p.startswith("/file/") or p.startswith("/big/"):
            self._send_content(size, seed, cd=q.get("cd", [None])[0])
        elif p.startswith("/norange/"):
            self._send_content(size, seed, allow_range=False)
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
            self._send_content(size, seed, cd=q.get("cd", [None])[0])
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
