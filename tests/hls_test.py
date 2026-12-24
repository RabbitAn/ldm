#!/usr/bin/env python3
"""HLS（6:hls）下载测试：解析、master 选码率、BYTERANGE、fMP4、重试、错误与暂停续传（后者在 hls_pause_test.cpp）。"""
import hashlib, json, os, shutil, socket, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import testserver as ts
from ws_client_test import WS

APP = os.path.join(HERE, "..", "src", "neatdm-linux", "build", "neatdm-linux")
BASE = os.path.join(HERE, "tmp", "t_hls")

def wait_for(cond, timeout=25, interval=0.1):
    t0 = time.time()
    while time.time() - t0 < timeout:
        v = cond()
        if v: return v
        time.sleep(interval)
    return None

def main():
    shutil.rmtree(BASE, ignore_errors=True)
    for sub in ("config/NeatDM/neatdm-linux", "data", "cache", "out"):
        os.makedirs(os.path.join(BASE, sub), exist_ok=True)
    with open(os.path.join(BASE, "config/NeatDM/neatdm-linux/config.ini"), "w") as f:
        f.write("[General]\n")
        f.write(f"DownloadDirectory={BASE}/out\n")
        f.write(f"TempDirectory={BASE}/cache/temp\n")
        f.write("MaxConnections=4\n")
    env = dict(os.environ)
    env.update({"XDG_CONFIG_HOME": BASE + "/config", "XDG_DATA_HOME": BASE + "/data",
                "XDG_CACHE_HOME": BASE + "/cache", "QT_QPA_PLATFORM": "offscreen"})
    app = subprocess.Popen([APP, "--headless"], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    passed = failed = 0
    def check(name, cond, detail=""):
        nonlocal passed, failed
        if cond: passed += 1; print(f"  PASS  {name}")
        else: failed += 1; print(f"  FAIL  {name}  {detail}")
    try:
        wait_for(lambda: _port_open(10007), 10)
        ws = WS()
        for _ in range(4): ws.recv_text(3)

        def send_hls(url, desc, expect_file, expected, timeout=25):
            ws.send_text(f"1:GET\r\n2:{url}\r\n6:hls\r\n4:{desc}\r\nOrigin: http://example.com\r\n"
                         f"Referer: http://example.com/page\r\n5:http://example.com/page\r\nCookie: sid=abc\r\n")
            check(f"{expect_file}: waiting 广播", ws.recv_text(5) == "waiting")
            out = os.path.join(BASE, "out", expect_file)
            ok = wait_for(lambda: os.path.exists(out) and os.path.getsize(out) == len(expected), timeout)
            check(f"{expect_file}: 文件生成且大小一致", bool(ok), out)
            if ok:
                got = open(out, "rb").read()
                check(f"{expect_file}: 内容一致", got == expected, hashlib.sha256(got).hexdigest())
            check(f"{expect_file}: nowaiting 广播", ws.recv_text(10) == "nowaiting")

        send_hls("http://127.0.0.1:18080/hls/plain.m3u8", "Plain Test", "plain.ts", ts.hls_plain_expected())
        send_hls("http://127.0.0.1:18080/hls/master.m3u8", "HLS Master Test", "HLS Master Test.ts", ts.hls_master_expected())
        send_hls("http://127.0.0.1:18080/hls/crlf.m3u8", "CRLF Test", "crlf.ts", ts.hls_crlf_expected())
        send_hls("http://127.0.0.1:18080/hls/byrange.m3u8", "ByRange Test", "byrange.ts", ts.hls_byrange_expected())
        send_hls("http://127.0.0.1:18080/hls/fmp4.m3u8", "FMP4 Test", "fmp4.mp4", ts.hls_fmp4_expected())
        send_hls("http://127.0.0.1:18080/hls/flaky.m3u8", "Flaky Test", "flaky.ts", ts.hls_flaky_expected(), timeout=15)
        send_hls("http://127.0.0.1:18080/hls/aes.m3u8", "AES Test", "aes.ts", ts.hls_aes_expected())

        # 播放列表 404 → 任务 Error
        ws.send_text("1:GET\r\n2:http://127.0.0.1:18080/hls/missing.m3u8\r\n6:hls\r\n4:Missing\r\n")
        check("missing: waiting", ws.recv_text(5) == "waiting")
        tasks = os.path.join(BASE, "data/NeatDM/neatdm-linux/tasks.json")
        st = wait_for(lambda: next((t["status"] for t in json.load(open(tasks))
                                    if t["url"].endswith("missing.m3u8")), None) in ("error",), 15)
        check("missing: 任务进入 error", bool(st))
        check("missing: nowaiting", ws.recv_text(10) == "nowaiting")

        # 分片永久 404 → 重试后 Error
        ws.send_text("1:GET\r\n2:http://127.0.0.1:18080/hls/badseg.m3u8\r\n6:hls\r\n4:BadSeg\r\n")
        check("badseg: waiting", ws.recv_text(5) == "waiting")
        st = wait_for(lambda: next((t["status"] for t in json.load(open(tasks))
                                    if t["url"].endswith("badseg.m3u8")), None) in ("error",), 20)
        check("badseg: 重试用尽后进入 error", bool(st))
        check("badseg: nowaiting", ws.recv_text(10) == "nowaiting")
        ws.close()
        print(f"\n结果: {passed} 通过, {failed} 失败")
    finally:
        app.terminate()
        try: app.wait(3)
        except subprocess.TimeoutExpired: app.kill()
    sys.exit(0 if failed == 0 else 1)

def _port_open(port):
    try:
        socket.create_connection(("127.0.0.1", port), timeout=0.3).close()
        return True
    except OSError:
        return False

if __name__ == "__main__":
    main()
