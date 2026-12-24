#!/usr/bin/env python3
"""模拟官方 NDM 浏览器扩展的 WebSocket 客户端，测试 Linux 版协议兼容性。"""
import base64
import hashlib
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, "..", "src", "neatdm-linux", "build", "neatdm-linux")
BASE = os.path.join(HERE, "tmp", "t_ws")
HTTP_PORT = 18080
WS_PORT = 10007
GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def content_sha256(size, seed=0):
    sys.path.insert(0, HERE)
    import testserver
    return testserver.content_sha256(size, seed)


class WS:
    def __init__(self, host="127.0.0.1", port=WS_PORT, path="/download", proto="neatextension.v1"):
        self.s = socket.create_connection((host, port), timeout=10)
        self.buf = b""
        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            f"GET {path} HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            "Sec-WebSocket-Version: 13\r\n"
            f"Sec-WebSocket-Protocol: {proto}\r\n"
            "Origin: chrome-extension://cpcifbdmkopohnnofedkjghjiclmhdah\r\n"
            "User-Agent: Mozilla/5.0 (X11; Linux x86_64) Chrome/120\r\n\r\n"
        )
        self.s.sendall(req.encode())
        while b"\r\n\r\n" not in self.buf:
            d = self.s.recv(4096)
            if not d:
                raise RuntimeError("连接被关闭")
            self.buf += d
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        lines = head.split(b"\r\n")
        assert b"101" in lines[0], head
        hdrs = {}
        for l in lines[1:]:
            if b":" in l:
                k, v = l.split(b":", 1)
                hdrs[k.strip().lower()] = v.strip()
        assert hdrs.get(b"sec-websocket-accept") == base64.b64encode(
            hashlib.sha1((key + GUID).encode()).digest()), "Accept 校验失败"
        assert hdrs.get(b"sec-websocket-protocol") == b"neatextension.v1", hdrs
        self.handshake_headers = hdrs

    def _frame(self, opcode, payload: bytes, fin=True):
        b0 = (0x80 if fin else 0) | opcode
        mask = os.urandom(4)
        n = len(payload)
        hdr = bytearray([b0])
        if n < 126:
            hdr.append(0x80 | n)
        elif n < 65536:
            hdr.append(0x80 | 126)
            hdr += struct.pack(">H", n)
        else:
            hdr.append(0x80 | 127)
            hdr += struct.pack(">Q", n)
        hdr += mask
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.s.sendall(bytes(hdr) + masked)

    def send_text(self, text):
        self._frame(0x1, text.encode("utf-8"))

    def send_text_fragmented(self, text, parts=3):
        data = text.encode("utf-8")
        n = len(data)
        step = max(1, n // parts)
        chunks = [data[i:i + step] for i in range(0, n, step)]
        for i, ch in enumerate(chunks):
            self._frame(0x1 if i == 0 else 0x0, ch, fin=(i == len(chunks) - 1))

    def ping(self, data=b"hi"):
        self._frame(0x9, data)

    def _need(self, n):
        while len(self.buf) < n:
            d = self.s.recv(4096)
            if not d:
                raise RuntimeError("连接关闭")
            self.buf += d

    def recv_frame(self, timeout=5.0):
        self.s.settimeout(timeout)
        self._need(2)
        b0, b1 = self.buf[0], self.buf[1]
        opcode = b0 & 0x0F
        ln = b1 & 0x7F
        pos = 2
        if ln == 126:
            self._need(4)
            ln = struct.unpack(">H", self.buf[2:4])[0]
            pos = 4
        elif ln == 127:
            self._need(10)
            ln = struct.unpack(">Q", self.buf[2:10])[0]
            pos = 10
        self._need(pos + ln)
        payload = self.buf[pos:pos + ln]
        self.buf = self.buf[pos + ln:]
        return opcode, payload

    def recv_text(self, timeout=5.0):
        op, payload = self.recv_frame(timeout)
        assert op == 0x1, f"expected text frame, got opcode {op}"
        return payload.decode("utf-8")

    def close(self):
        try:
            self._frame(0x8, b"")
        except Exception:
            pass
        self.s.close()


def wait_file(path, timeout=15):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if os.path.exists(path):
            return True
        time.sleep(0.1)
    return False


def main():
    shutil.rmtree(BASE, ignore_errors=True)
    for sub in ("config/NeatDM/neatdm-linux", "data", "cache", "out"):
        os.makedirs(os.path.join(BASE, sub), exist_ok=True)
    cfg = os.path.join(BASE, "config/NeatDM/neatdm-linux/config.ini")
    with open(cfg, "w") as f:
        f.write("[General]\n")
        f.write(f"DownloadDirectory={BASE}/out\n")
        f.write(f"TempDirectory={BASE}/cache/temp\n")
        f.write("MaxConnections=4\n")

    env = dict(os.environ)
    env.update({
        "XDG_CONFIG_HOME": BASE + "/config",
        "XDG_DATA_HOME": BASE + "/data",
        "XDG_CACHE_HOME": BASE + "/cache",
        "QT_QPA_PLATFORM": "offscreen",
    })
    app = subprocess.Popen([APP, "--headless"], env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    passed = 0
    failed = 0

    def check(name, cond, detail=""):
        nonlocal passed, failed
        if cond:
            passed += 1
            print(f"  PASS  {name}")
        else:
            failed += 1
            print(f"  FAIL  {name}  {detail}")

    try:
        # 等待端口就绪
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", WS_PORT), timeout=0.5).close()
                break
            except OSError:
                time.sleep(0.1)

        print("== 1. 握手与初始消息 ==")
        ws = WS()
        initial = [ws.recv_text(3) for _ in range(4)]
        print("  initial:", initial)
        check("初始版本串", initial[0] == "WinVersion1424", initial[0])
        check("ShowPanelChrome", initial[1] == "ShowPanelChrome=1", initial[1])
        check("ShowPanelFox", initial[2] == "ShowPanelFox=1", initial[2])
        check("ShowPanelEdge", initial[3] == "ShowPanelEdge=1", initial[3])

        print("== 2. GET 消息（模拟扩展 normal 下载）==")
        msg = ("1:GET\r\n"
               "2:http://127.0.0.1:18080/echo\r\n"
               "6:normal\r\n"
               "4:Test Page Title\r\n"
               "Origin: http://example.com\r\n"
               "Referer: http://example.com/page.html\r\n"
               "5:http://example.com/page.html\r\n"
               "Cookie: sid=abc123; theme=dark\r\n"
               "X-Custom: hello world\r\n")
        ws.send_text(msg)
        got = ws.recv_text(5)
        check("收到 waiting 广播", got == "waiting", got)
        out = os.path.join(BASE, "out", "echo.json")
        check("文件已下载", wait_file(out), out)
        if os.path.exists(out):
            info = json.load(open(out))
            h = info["headers"]
            check("GET 方法", info["method"] == "GET", info["method"])
            check("Referer 透传", h.get("Referer") == "http://example.com/page.html", h.get("Referer"))
            check("Origin 透传", h.get("Origin") == "http://example.com", h.get("Origin"))
            check("Cookie 透传", h.get("Cookie") == "sid=abc123; theme=dark", h.get("Cookie"))
            check("X-* 透传", h.get("X-Custom") == "hello world", h.get("X-Custom"))
            check("User-Agent 默认值", "Chrome/107" in h.get("User-Agent", ""), h.get("User-Agent"))
        got = ws.recv_text(5)
        check("完成后收到 nowaiting", got == "nowaiting", got)

        print("== 3. POST 消息（带 __0NeatPostData9__）==")
        msg = ("1:POST\r\n"
               "2:http://127.0.0.1:18080/echo\r\n"
               "6:normal\r\n"
               "4:Post Title\r\n"
               "Origin: http://example.com\r\n"
               "Referer: http://example.com/form\r\n"
               "5:http://example.com/form\r\n"
               "Cookie: sid=abc123\r\n"
               "Content-Type: application/x-www-form-urlencoded\r\n"
               "7:21\r\n"
               "8:application/json\r\n"
               "__0NeatPostData9__:a=1&b=hello%20world")
        ws.send_text(msg)
        got = ws.recv_text(5)
        check("POST 后收到 waiting", got == "waiting", got)
        out2 = os.path.join(BASE, "out", "echo (1).json")
        check("POST 文件已下载", wait_file(out2), out2)
        if os.path.exists(out2):
            info = json.load(open(out2))
            h = info["headers"]
            check("POST 方法", info["method"] == "POST", info["method"])
            body = base64.b64decode(info["body"]).decode()
            check("POST 请求体", body == "a=1&b=hello%20world", body)
            check("Content-Type", h.get("Content-Type") == "application/x-www-form-urlencoded",
                  h.get("Content-Type"))
            check("POST Cookie", h.get("Cookie") == "sid=abc123", h.get("Cookie"))
        got = ws.recv_text(5)
        check("POST 完成后 nowaiting", got == "nowaiting", got)

        print("== 4. GET 消息（waiting 状态下扩展在末尾追加 7/8）==")
        size = 100000
        msg = ("1:GET\r\n"
               "2:http://127.0.0.1:18080/file/wtest.bin?size=100000\r\n"
               "6:normal\r\n"
               "4:File Title\r\n"
               "Origin: http://example.com\r\n"
               "Referer: http://example.com/files\r\n"
               "5:http://example.com/files\r\n"
               "Cookie: k=v\r\n"
               "8:application/octet-stream\r\n"
               "7:100000\r\n")
        ws.send_text(msg)
        got = ws.recv_text(5)
        check("waiting 广播", got == "waiting", got)
        out3 = os.path.join(BASE, "out", "wtest.bin")
        check("文件已下载", wait_file(out3), out3)
        if os.path.exists(out3):
            hh = hashlib.sha256(open(out3, "rb").read()).hexdigest()
            check("内容校验", hh == content_sha256(size), hh)
        got = ws.recv_text(5)
        check("nowaiting 广播", got == "nowaiting", got)

        print("== 5. 分片帧 + ping/pong ==")
        ws.ping(b"pingdata")
        op, payload = ws.recv_frame(3)
        check("pong 响应", op == 0xA and payload == b"pingdata", f"op={op} payload={payload}")
        size2 = 65536
        msg = ("1:GET\r\n"
               "2:http://127.0.0.1:18080/file/frag.bin?size=65536\r\n"
               "6:normal\r\n"
               "4:Fragmented\r\n"
               "Cookie: f=1\r\n")
        ws.send_text_fragmented(msg, parts=4)
        got = ws.recv_text(5)
        check("分片消息触发 waiting", got == "waiting", got)
        out4 = os.path.join(BASE, "out", "frag.bin")
        check("分片消息下载成功", wait_file(out4), out4)
        if os.path.exists(out4):
            hh = hashlib.sha256(open(out4, "rb").read()).hexdigest()
            check("分片消息内容校验", hh == content_sha256(size2), hh)
        got = ws.recv_text(5)
        check("nowaiting", got == "nowaiting", got)

        print("== 6. 第二个客户端连接时状态 ==")
        ws2 = WS()
        init2 = [ws2.recv_text(3) for _ in range(4)]
        check("第二客户端初始消息", init2[0] == "WinVersion1424" and init2[1].startswith("ShowPanelChrome="), str(init2))
        ws2.close()
        ws.close()

        print("== 7. 探测阶段瞬时连接关闭自动重试 ==")
        ws3 = WS()
        for _ in range(4):
            ws3.recv_text(3)
        size3 = 120000
        msg = ("1:GET\r\n"
               f"2:http://127.0.0.1:18080/flakyprobe/flaky.bin?size={size3}&fails=2\r\n"
               "6:normal\r\n"
               "4:Flaky Probe\r\n")
        ws3.send_text(msg)
        got = ws3.recv_text(5)
        check("重试用例收到 waiting", got == "waiting", got)
        out5 = os.path.join(BASE, "out", "flaky.bin")
        check("瞬时关闭后自动重试成功", wait_file(out5, timeout=20), out5)
        if os.path.exists(out5):
            hh = hashlib.sha256(open(out5, "rb").read()).hexdigest()
            check("重试用例内容校验", hh == content_sha256(size3), hh)
        got = ws3.recv_text(10)
        check("重试用例 nowaiting", got == "nowaiting", got)

        print("== 8. 持续连接关闭最终报错 ==")
        ws4 = WS()
        for _ in range(4):
            ws4.recv_text(3)
        msg = ("1:GET\r\n"
               "2:http://127.0.0.1:18080/flakyprobe/flakyfail.bin?size=1000&fails=10\r\n"
               "6:normal\r\n"
               "4:Flaky Fail\r\n")
        ws4.send_text(msg)
        got = ws4.recv_text(5)
        check("持续失败收到 waiting", got == "waiting", got)
        got = ws4.recv_text(15)
        check("持续失败后 nowaiting", got == "nowaiting", got)
        time.sleep(0.2)
        tasks = json.load(open(os.path.join(BASE, "data/NeatDM/neatdm-linux/tasks.json")))
        bad = [t for t in tasks if "flakyfail" in t["url"]]
        check("持续失败标记为错误", bool(bad) and bad[0]["status"] == "error", str(bad))

        print(f"\n结果: {passed} 通过, {failed} 失败")
    finally:
        app.terminate()
        try:
            app.wait(3)
        except subprocess.TimeoutExpired:
            app.kill()
    sys.exit(0 if failed == 0 else 1)


if __name__ == "__main__":
    main()
