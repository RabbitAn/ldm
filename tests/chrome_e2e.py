#!/usr/bin/env python3
"""真实 Chrome + 官方 NDM 扩展 E2E 测试。

流程：启动无头 Chrome -> CDP Extensions.loadUnpacked 加载官方扩展 -> 打开测试页 ->
点击下载链接 -> 扩展通过 WebSocket 把下载请求发给 Linux 版 NDM ->
验证文件落到本程序下载目录且哈希一致、扩展取消了 Chrome 自带下载、Cookie/Referer 透传。
"""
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
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import testserver  # noqa: E402

APP = os.path.join(HERE, "..", "src", "neatdm-linux", "build", "neatdm-linux")
EXT = os.path.join(HERE, "..", "artifacts", "extension", "ext_chrome")
CHROME = "/opt/google/chrome/chrome"
BASE = os.path.join(HERE, "tmp", "t_chrome")
HTTP = "http://127.0.0.1:18080"
CDP_PORT = 9222
WS_PORT = 10007


class CDP:
    def __init__(self, url):
        assert url.startswith("ws://")
        rest = url[5:]
        hostport, _, path = rest.partition("/")
        host, _, port = hostport.partition(":")
        self.s = socket.create_connection((host, int(port)), timeout=15)
        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            f"GET /{path} HTTP/1.1\r\nHost: {hostport}\r\nUpgrade: websocket\r\n"
            f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n"
        )
        self.s.sendall(req.encode())
        self.buf = b""
        while b"\r\n\r\n" not in self.buf:
            self.buf += self.s.recv(4096)
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        assert b"101" in head.split(b"\r\n")[0], head
        self.next_id = 0

    def _send(self, text):
        payload = text.encode()
        mask = os.urandom(4)
        n = len(payload)
        hdr = bytearray([0x81])
        if n < 126:
            hdr.append(0x80 | n)
        elif n < 65536:
            hdr.append(0x80 | 126)
            hdr += struct.pack(">H", n)
        else:
            hdr.append(0x80 | 127)
            hdr += struct.pack(">Q", n)
        hdr += mask
        self.s.sendall(bytes(hdr) + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))

    def _need(self, n):
        while len(self.buf) < n:
            d = self.s.recv(65536)
            if not d:
                raise RuntimeError("CDP 连接关闭")
            self.buf += d

    def _recv(self, timeout=15):
        self.s.settimeout(timeout)
        self._need(2)
        b0, b1 = self.buf[0], self.buf[1]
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
        return json.loads(payload.decode())

    def call(self, method, params=None):
        self.next_id += 1
        mid = self.next_id
        self._send(json.dumps({"id": mid, "method": method, "params": params or {}}))
        deadline = time.time() + 15
        while time.time() < deadline:
            msg = self._recv(15)
            if msg.get("id") == mid:
                if "error" in msg:
                    raise RuntimeError(f"{method} 失败: {msg['error']}")
                return msg.get("result", {})
        raise TimeoutError(method)


def http_json(url):
    with urllib.request.urlopen(url, timeout=5) as r:
        return json.loads(r.read().decode())


def wait_for(cond, timeout=20, interval=0.2):
    t0 = time.time()
    while time.time() - t0 < timeout:
        v = cond()
        if v:
            return v
        time.sleep(interval)
    return None


def main():
    shutil.rmtree(BASE, ignore_errors=True)
    for sub in ("config/NeatDM/neatdm-linux", "data", "cache", "out", "profile", "chromedl"):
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
    chrome = None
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
        ok = wait_for(lambda: socket_port_open("127.0.0.1", WS_PORT), 10)
        if not ok:
            raise RuntimeError("NDM 扩展服务端口未就绪")

        # 观察者 WS 客户端（模拟另一扩展面板），验证 waiting/nowaiting 广播
        from ws_client_test import WS
        obs = WS()
        init = [obs.recv_text(3) for _ in range(4)]
        print("  observer initial:", init)

        chrome = subprocess.Popen([
            CHROME, "--headless=new",
            f"--user-data-dir={BASE}/profile",
            "--no-first-run", "--no-default-browser-check", "--disable-gpu",
            "--enable-unsafe-extension-debugging",
            f"--remote-debugging-port={CDP_PORT}",
            "--remote-allow-origins=*",
            "about:blank",
        ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        ok = wait_for(lambda: port_http_ok(f"http://127.0.0.1:{CDP_PORT}/json/version"), 20)
        if not ok:
            raise RuntimeError("Chrome CDP 未就绪")

        print("== 1. 通过 CDP 加载官方扩展 ==")
        ver = http_json(f"http://127.0.0.1:{CDP_PORT}/json/version")
        bcdp = CDP(ver["webSocketDebuggerUrl"])
        res = bcdp.call("Extensions.loadUnpacked", {"path": os.path.abspath(EXT)})
        print("  loadUnpacked ->", res)
        ext_id = res.get("id", "")
        # 注意：解包加载时 Chrome 按目录路径计算 ID，与商店 CRX 的 ID（cpcif...）不同，协议不受影响
        check("扩展已加载", bool(ext_id) and len(ext_id) == 32, ext_id)

        def ext_worker():
            for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list"):
                if t.get("type") == "service_worker" and ext_id in t.get("url", ""):
                    return t
            return None
        sw = wait_for(ext_worker, 10)
        check("扩展 Service Worker 运行中", sw is not None)

        print("== 2. 打开测试页并点击下载链接 ==")
        page = wait_for(lambda: next((t for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list")
                                      if t.get("type") == "page"), None), 10)
        pcdp = CDP(page["webSocketDebuggerUrl"])
        pcdp.call("Page.enable")
        pcdp.call("Browser.setDownloadBehavior", {"behavior": "allow", "downloadPath": BASE + "/chromedl"})
        pcdp.call("Page.navigate", {"url": f"{HTTP}/page?name=browser.bin&size=400000&seed=7"})
        wait_for(lambda: pcdp.call("Runtime.evaluate", {
            "expression": "document.readyState", "returnByValue": True
        }).get("result", {}).get("value") == "complete", 10)
        title = pcdp.call("Runtime.evaluate", {
            "expression": "document.title", "returnByValue": True
        }).get("result", {}).get("value")
        check("测试页已加载", title == "NDM E2E Page", title)
        time.sleep(1.0)  # 等待内容脚本就绪
        pcdp.call("Runtime.evaluate", {"expression": "document.getElementById('dl').click()"})

        print("== 3. 验证扩展消息与下载结果 ==")
        got = obs.recv_text(10)
        check("收到 waiting 广播", got == "waiting", got)

        out = os.path.join(BASE, "out", "browser.bin")
        ok = wait_for(lambda: os.path.exists(out) and os.path.getsize(out) == 400000, 20)
        check("文件由 Linux 版 NDM 下载完成", ok is not None, out)
        if os.path.exists(out):
            hh = hashlib.sha256(open(out, "rb").read()).hexdigest()
            check("内容哈希一致", hh == testserver.content_sha256(400000, 7), hh)

        got = obs.recv_text(10)
        check("完成后收到 nowaiting", got == "nowaiting", got)

        # Chrome 自带下载目录应为空（扩展取消并删除了浏览器下载）
        time.sleep(0.5)
        chrome_files = [f for f in os.listdir(os.path.join(BASE, "chromedl"))]
        check("Chrome 自带下载已被扩展取消", len(chrome_files) == 0, str(chrome_files))

        print("== 4. 校验任务元数据与请求头透传 ==")
        tasks = json.load(open(os.path.join(BASE, "data/NeatDM/neatdm-linux/tasks.json")))
        t = tasks[0]
        check("任务来源为 browser", t.get("origin") == "browser", t.get("origin"))
        check("任务描述取自页面标题", t.get("description") == "NDM E2E Page", t.get("description"))
        check("任务已完成", t.get("status") == "completed", t.get("status"))
        log = open(os.path.join(HERE, "tmp", "run1", "server.log"), "rb").read().decode("utf-8", "replace").replace("\x00", "")
        lines = [l for l in log.splitlines() if "/file/browser.bin" in l]
        print("  server log lines:")
        for l in lines:
            print("   ", l)
        range_line = next((l for l in lines if "RANGE=bytes=" in l and "bytes=0-0 " not in l), "")
        check("Referer 透传", "REF='http://127.0.0.1:18080/page?name=browser.bin&size=400000&seed=7'" in range_line, range_line)
        check("Cookie 透传", "CK='e2e=1'" in range_line, range_line)
        check("分段 Range 请求", "RANGE=bytes=0-" in range_line, range_line)
        obs.close()
        print(f"\n结果: {passed} 通过, {failed} 失败")
    finally:
        if chrome:
            chrome.terminate()
            try:
                chrome.wait(5)
            except subprocess.TimeoutExpired:
                chrome.kill()
        app.terminate()
        try:
            app.wait(3)
        except subprocess.TimeoutExpired:
            app.kill()
    sys.exit(0 if failed == 0 else 1)


def socket_port_open(host, port):
    try:
        socket.create_connection((host, port), timeout=0.3).close()
        return True
    except OSError:
        return False


def port_http_ok(url):
    try:
        with urllib.request.urlopen(url, timeout=0.5) as r:
            return r.status == 200
    except Exception:
        return False


if __name__ == "__main__":
    main()
