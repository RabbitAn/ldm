#include <QCoreApplication>
#include <cstdio>
#include "core/downloadtask.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    DownloadTask t;
    t.id = "id-1"; t.url = "http://x/a.m3u8"; t.type = "hls";
    t.hlsParsed = true; t.hlsPlaylistUrl = t.url; t.hlsFmp4 = true; t.hlsPartsDone = 2;
    HlsPart p0; p0.url = "http://x/init.mp4"; p0.init = true; p0.size = 1024;
    HlsPart p1; p1.url = "http://x/s0.m4s"; p1.seq = 5; p1.keyUri = "http://x/key.bin";
    p1.iv = QByteArray::fromHex("0f0e0d0c0b0a09080706050403020100"); p1.rangeStart = 0; p1.rangeEnd = 99;
    t.hlsParts << p0 << p1;
    DownloadTask r = DownloadTask::fromJson(t.toJson());
    bool ok = r.type == "hls" && r.hlsParsed && r.hlsFmp4 && r.hlsPartsDone == 2 && r.hlsParts.size() == 2
        && r.hlsParts[0].init && r.hlsParts[0].size == 1024 && !r.hlsParts[0].init == false
        && r.hlsParts[1].seq == 5 && r.hlsParts[1].keyUri == "http://x/key.bin"
        && r.hlsParts[1].iv == p1.iv && r.hlsParts[1].rangeStart == 0 && r.hlsParts[1].rangeEnd == 99
        && r.hlsParts[1].url == "http://x/s0.m4s" && r.hlsPlaylistUrl == t.url;
    printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
