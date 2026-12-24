#!/usr/bin/env python3
"""自研 Chrome 扩展 E2E 测试：媒体面板、HLS 下载、未连接回退与弹窗状态。

流程：启动测试 HTTP 服务与无头 Linux 版 NDM -> 启动无头 Chrome 并通过 CDP
加载 extension/chrome -> 验证扩展加载与 WebSocket 连接 -> 普通下载被接管
（哈希、元数据、Cookie/Referer 透传）-> 页面 fetch m3u8 触发媒体面板并点击
下载 HLS -> 终止桌面端后验证浏览器原生下载回退 -> 打开弹窗验证未连接文案。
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
EXT = os.path.join(HERE, "..", "extension", "chrome")
CHROME = "/opt/google/chrome/chrome"
BASE = os.path.join(HERE, "tmp", "t_chrome_ext")
TEST_SERVER = os.path.join(HERE, "testserver.py")
SERVER_LOG = os.path.join(BASE, "server.log")
HTTP = "http://127.0.0.1:18080"
HTTP_PORT = 18080
CDP_PORT = 9222
WS_PORT = 10007
TASKS = os.path.join(BASE, "data", "NeatDM", "neatdm-linux", "tasks.json")

DISCONNECTED_TEXTS = ["NeatDM not running", "未连接 NeatDM 桌面程序"]
CONNECTED_TEXTS = ["Connected to NeatDM", "已连接 NeatDM"]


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


def eval_js(cdp, expr, await_promise=False):
    params = {"expression": expr, "returnByValue": True}
    if await_promise:
        params["awaitPromise"] = True
    res = cdp.call("Runtime.evaluate", params)
    if res.get("exceptionDetails"):
        return None
    return res.get("result", {}).get("value")


def read_tasks():
    try:
        with open(TASKS, "r", encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, list) else []
    except Exception:
        return []


def read_server_log():
    try:
        with open(SERVER_LOG, "r", encoding="utf-8", errors="replace") as f:
            return f.read()
    except Exception:
        return ""


def kill_proc(proc, timeout=5):
    if not proc:
        return
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout)
        except subprocess.TimeoutExpired:
            proc.kill()
            try:
                proc.wait(3)
            except Exception:
                pass


def cleanup_base():
    for _ in range(25):
        if not os.path.exists(BASE):
            break
        shutil.rmtree(BASE, ignore_errors=True)
        if not os.path.exists(BASE):
            break
        time.sleep(0.2)
    try:
        os.rmdir(os.path.join(HERE, "tmp"))
    except OSError:
        pass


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

    if socket_port_open("127.0.0.1", WS_PORT):
        raise RuntimeError("端口 10007 已被占用，请先停止正在运行的 NeatDM 桌面程序")
    if socket_port_open("127.0.0.1", CDP_PORT):
        raise RuntimeError("端口 9222 已被占用，无法启动测试 Chrome")

    server_proc = None
    server_log_file = None
    if not socket_port_open("127.0.0.1", HTTP_PORT):
        server_log_file = open(SERVER_LOG, "w", encoding="utf-8")
        server_proc = subprocess.Popen(
            [sys.executable, TEST_SERVER, "--port", str(HTTP_PORT)],
            stdout=server_log_file,
            stderr=subprocess.STDOUT,
        )
        if not wait_for(lambda: socket_port_open("127.0.0.1", HTTP_PORT), 10, 0.1):
            raise RuntimeError("测试 HTTP 服务未就绪")
    else:
        print("  注意: 127.0.0.1:18080 已在监听，复用已有测试服务")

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
    obs = None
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
        if not wait_for(lambda: socket_port_open("127.0.0.1", WS_PORT), 10, 0.1):
            raise RuntimeError("Linux 版 NDM 扩展服务端口未就绪")

        # 观察者 WS 客户端：验证服务端初始消息与 waiting/nowaiting 广播
        from ws_client_test import WS
        obs = WS()
        init = [obs.recv_text(3) for _ in range(4)]
        print("  observer initial:", init)
        check("观察者 WS 收到初始消息",
              len(init) == 4 and "Version" in init[0] and "ShowPanelChrome=1" in init,
              str(init))

        chrome = subprocess.Popen([
            CHROME, "--headless=new",
            f"--user-data-dir={BASE}/profile",
            "--no-first-run", "--no-default-browser-check", "--disable-gpu",
            "--enable-unsafe-extension-debugging",
            f"--remote-debugging-port={CDP_PORT}",
            "--remote-allow-origins=*",
            "about:blank",
        ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if not wait_for(lambda: port_http_ok(f"http://127.0.0.1:{CDP_PORT}/json/version"), 20):
            raise RuntimeError("Chrome CDP 未就绪")

        print("== 1. 加载扩展并检查连接 ==")
        ver = http_json(f"http://127.0.0.1:{CDP_PORT}/json/version")
        bcdp = CDP(ver["webSocketDebuggerUrl"])
        res = bcdp.call("Extensions.loadUnpacked", {"path": os.path.abspath(EXT)})
        print("  loadUnpacked ->", res)
        ext_id = res.get("id", "")
        check("扩展已加载（ID 32 位）", bool(ext_id) and len(ext_id) == 32, ext_id)

        def find_sw():
            for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list"):
                if t.get("type") == "service_worker" and ext_id in t.get("url", ""):
                    return t
            return None

        sw_target = wait_for(find_sw, 10)
        check("扩展 Service Worker 运行中", sw_target is not None)

        sw_cdp = None
        if sw_target and sw_target.get("webSocketDebuggerUrl"):
            try:
                sw_cdp = CDP(sw_target["webSocketDebuggerUrl"])
            except Exception as e:
                print("  SW CDP 连接失败:", e)

        connected_expr = """(async () => {
          try { if (typeof connected === 'boolean') return connected; } catch (e) {}
          try {
            const s = await chrome.storage.session.get('connected');
            return !!s.connected;
          } catch (e) { return null; }
        })()"""

        def sw_connected():
            if not sw_cdp:
                return None
            try:
                return eval_js(sw_cdp, connected_expr, await_promise=True)
            except Exception:
                return None

        ok = wait_for(lambda: sw_connected() is True, 10, 0.2)
        check("扩展已连接 WebSocket", ok is True, str(sw_connected()))

        print("== 2. 普通下载接管 ==")
        page = wait_for(lambda: next((t for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list")
                                      if t.get("type") == "page" and "about:blank" in t.get("url", "")), None), 10)
        if page is None:
            page = wait_for(lambda: next((t for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list")
                                          if t.get("type") == "page"), None), 10)
        pcdp = CDP(page["webSocketDebuggerUrl"])
        pcdp.call("Page.enable")
        pcdp.call("Browser.setDownloadBehavior", {"behavior": "allow", "downloadPath": BASE + "/chromedl"})
        pcdp.call("Page.navigate", {"url": f"{HTTP}/page?name=browser.bin&size=400000&seed=7"})
        wait_for(lambda: eval_js(pcdp, "document.readyState") == "complete", 10, 0.1)
        title = eval_js(pcdp, "document.title")
        check("测试页已加载", title == "NDM E2E Page", title)
        time.sleep(1.0)  # 等待内容脚本就绪
        pcdp.call("Runtime.evaluate", {"expression": "document.getElementById('dl').click()"})

        got = obs.recv_text(10)
        check("普通下载收到 waiting 广播", got == "waiting", got)

        out = os.path.join(BASE, "out", "browser.bin")
        ok = wait_for(lambda: os.path.exists(out) and os.path.getsize(out) == 400000, 20)
        check("普通下载文件由 Linux 版 NDM 完成", ok is not None, out)
        if os.path.exists(out):
            hh = hashlib.sha256(open(out, "rb").read()).hexdigest()
            check("普通下载内容哈希一致", hh == testserver.content_sha256(400000, 7), hh)

        got = obs.recv_text(10)
        check("普通下载完成收到 nowaiting", got == "nowaiting", got)

        time.sleep(0.5)
        chrome_files = os.listdir(os.path.join(BASE, "chromedl"))
        check("Chrome 自带下载已被扩展取消", len(chrome_files) == 0, str(chrome_files))

        tasks = wait_for(lambda: next((t for t in read_tasks()
                                       if "/file/browser.bin" in (t.get("url") or "")), None), 5)
        tasks = tasks or {}
        check("任务来源为 browser", tasks.get("origin") == "browser", tasks.get("origin"))
        check("任务描述取自页面标题", tasks.get("description") == "NDM E2E Page", tasks.get("description"))
        check("任务已完成", tasks.get("status") == "completed", tasks.get("status"))

        log_lines = [l for l in read_server_log().splitlines() if "/file/browser.bin" in l]
        print("  server log lines:")
        for l in log_lines:
            print("   ", l)
        range_line = next((l for l in log_lines if "RANGE=bytes=" in l and "bytes=0-0 " not in l), "")
        check("Referer 透传", "REF='http://127.0.0.1:18080/page?name=browser.bin&size=400000&seed=7'" in range_line, range_line)
        check("Cookie 透传", "CK='e2e=1'" in range_line, range_line)
        check("分段 Range 请求", "RANGE=bytes=0-" in range_line, range_line)

        print("== 3. 媒体面板与 HLS 下载 ==")
        playlist_text = eval_js(
            pcdp,
            "fetch('http://127.0.0.1:18080/hls/plain.m3u8').then(r => r.text())",
            await_promise=True,
        )
        check("页面触发 m3u8 请求", isinstance(playlist_text, str) and "#EXTM3U" in playlist_text,
              str(playlist_text)[:80])

        panel_text_expr = """(() => {
          const h = document.getElementById('neatdm-panel-host');
          if (!h || !h.shadowRoot) return '';
          return h.shadowRoot.textContent || '';
        })()"""
        panel_text = wait_for(lambda: (lambda s: s if "plain.m3u8" in s else None)(eval_js(pcdp, panel_text_expr) or ""), 15, 0.2)
        check("媒体面板出现并包含 plain.m3u8", panel_text is not None, str(eval_js(pcdp, panel_text_expr))[:120])
        panel_visible = eval_js(pcdp, """(() => {
          const h = document.getElementById('neatdm-panel-host');
          return !!(h && h.shadowRoot && h.shadowRoot.querySelector('.item') && getComputedStyle(h).display !== 'none');
        })()""")
        check("媒体面板可见且含可点击条目", panel_visible is True, str(panel_visible))

        clicked = eval_js(pcdp, """(() => {
          const h = document.getElementById('neatdm-panel-host');
          const item = h && h.shadowRoot && h.shadowRoot.querySelector('.item');
          if (!item) return false;
          item.click();
          return true;
        })()""")
        check("点击媒体面板条目", clicked is True, str(clicked))

        got = obs.recv_text(10)
        check("HLS 下载收到 waiting 广播", got == "waiting", got)

        plain_out = os.path.join(BASE, "out", "plain.ts")
        expected_plain = testserver.hls_plain_expected()
        ok = wait_for(lambda: os.path.exists(plain_out) and os.path.getsize(plain_out) > 0, 25)
        check("plain.ts 生成（大小 > 0）", ok is not None,
              f"{plain_out} size={os.path.getsize(plain_out) if os.path.exists(plain_out) else 'missing'}")
        if os.path.exists(plain_out):
            data = open(plain_out, "rb").read()
            check("plain.ts 内容与 HLS 期望一致", data == expected_plain,
                  f"size={len(data)} expected={len(expected_plain)}")

        got = obs.recv_text(10)
        check("HLS 下载完成收到 nowaiting", got == "nowaiting", got)

        hls_task = wait_for(lambda: next((t for t in read_tasks() if t.get("type") == "hls"), None), 10)
        check("tasks.json 存在 type 为 hls 的任务", hls_task is not None, str(read_tasks())[:200])
        if hls_task:
            print("  hls task:", {k: hls_task.get(k) for k in ("type", "url", "description", "status")})

        print("== 4. 未连接回退 ==")
        try:
            obs.close()
        except Exception:
            pass
        obs = None

        kill_proc(app, 5)
        app = None
        disconnected = wait_for(lambda: sw_connected() is False, 10, 0.2)
        check("扩展检测到桌面端断开", disconnected is not None, str(sw_connected()))

        pcdp.call("Page.navigate", {"url": f"{HTTP}/page?name=fallback.bin&size=1000&seed=3"})
        wait_for(lambda: eval_js(pcdp, "document.readyState") == "complete", 10, 0.1)
        wait_for(lambda: eval_js(pcdp, "!!document.getElementById('dl')") is True, 5, 0.1)
        time.sleep(0.5)
        pcdp.call("Runtime.evaluate", {"expression": "document.getElementById('dl').click()"})

        fallback_path = os.path.join(BASE, "chromedl", "fallback.bin")
        ok = wait_for(lambda: os.path.exists(fallback_path) and os.path.getsize(fallback_path) == 1000, 20, 0.2)
        check("未连接时回退 Chrome 原生下载", ok is not None,
              f"files={os.listdir(os.path.join(BASE, 'chromedl'))}")
        if os.path.exists(fallback_path):
            fh = hashlib.sha256(open(fallback_path, "rb").read()).hexdigest()
            check("回退下载内容哈希一致", fh == testserver.content_sha256(1000, 3), fh)

        print("== 5. 弹窗状态 ==")
        popup_url = f"chrome-extension://{ext_id}/popup.html"
        try:
            bcdp.call("Target.createTarget", {"url": popup_url})
        except Exception as e:
            print("  Target.createTarget 失败:", e)
        popup_target = wait_for(lambda: next((t for t in http_json(f"http://127.0.0.1:{CDP_PORT}/json/list")
                                              if t.get("type") == "page" and popup_url in t.get("url", "")), None), 10)
        check("弹窗页面已打开", popup_target is not None)
        if popup_target:
            pcdp_popup = CDP(popup_target["webSocketDebuggerUrl"])
            status_expr = """(() => {
              const el = document.getElementById('status-text');
              return el ? el.textContent : (document.body ? document.body.innerText : '');
            })()"""
            status = wait_for(lambda: (lambda s: s if s in DISCONNECTED_TEXTS else None)(eval_js(pcdp_popup, status_expr) or ""), 10, 0.2)
            body_text = eval_js(pcdp_popup, "document.body ? document.body.innerText : ''") or ""
            check("弹窗显示未连接文案", status is not None, str(eval_js(pcdp_popup, status_expr)))
            check("弹窗页面文本包含未连接文案", any(t in body_text for t in DISCONNECTED_TEXTS), body_text[:120])
        print("  popup connected texts for reference:", CONNECTED_TEXTS)

        print(f"\n结果: {passed} 通过, {failed} 失败")
    finally:
        if obs is not None:
            try:
                obs.close()
            except Exception:
                pass
        kill_proc(chrome, 5)
        kill_proc(app, 5)
        if server_proc is not None:
            kill_proc(server_proc, 5)
        if server_log_file is not None:
            try:
                server_log_file.close()
            except Exception:
                pass
        cleanup_base()

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
