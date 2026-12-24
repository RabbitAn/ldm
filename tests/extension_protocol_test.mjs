import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const PROTOCOL_PATH = path.join(HERE, "..", "extension", "chrome", "protocol.js");

let passed = 0;
let failed = 0;

function check(name, fn) {
  try {
    fn();
    passed++;
    console.log(`  PASS  ${name}`);
  } catch (err) {
    failed++;
    console.log(`  FAIL  ${name}  ${err && err.message ? err.message : err}`);
  }
}

if (!fs.existsSync(PROTOCOL_PATH)) {
  console.error(`缺少文件: ${PROTOCOL_PATH}`);
  process.exit(1);
}

const code = fs.readFileSync(PROTOCOL_PATH, "utf8");
const context = vm.createContext({});
vm.runInContext(code, context, { filename: "protocol.js" });
const { buildMessage, isInterceptableUrl, typeForUrl, isMediaCandidate } = context;

check("protocol.js 暴露全局函数", () => {
  assert.equal(typeof buildMessage, "function");
  assert.equal(typeof isInterceptableUrl, "function");
  assert.equal(typeof typeForUrl, "function");
  assert.equal(typeof isMediaCandidate, "function");
});

check("普通 GET 字段顺序与无末尾 CRLF", () => {
  const msg = buildMessage({
    method: "GET",
    url: "http://e/x.zip",
    type: "normal",
    desc: "Page",
    pageUrl: "http://e/p",
    title: "Page",
    origin: "http://e",
    referer: "http://e/p",
    cookie: "a=1; b=2",
  });
  assert.equal(typeof msg, "string");
  assert.equal(msg.endsWith("\r\n"), false);
  assert.deepEqual(msg.split("\r\n"), [
    "1:GET",
    "2:http://e/x.zip",
    "6:normal",
    "4:Page",
    "Origin: http://e",
    "Referer: http://e/p",
    "5:http://e/p",
    "Cookie: a=1; b=2",
  ]);
});

check("waiting GET 末尾追加 8/7", () => {
  const msg = buildMessage({
    method: "GET",
    url: "http://e/f.zip",
    type: "normal",
    desc: "Page",
    pageUrl: "http://e/p",
    referer: "http://e/p",
    waiting: true,
    contentType: "application/zip",
    contentLength: 1234,
  });
  assert.equal(typeof msg, "string");
  assert.equal(msg.endsWith("\r\n"), false);
  assert.equal(msg.endsWith("8:application/zip\r\n7:1234"), true);
});

check("POST 带请求体字段与末尾 marker", () => {
  const msg = buildMessage({
    method: "POST",
    url: "http://e/post",
    type: "normal",
    desc: "Form",
    pageUrl: "http://e/form",
    referer: "http://e/form",
    origin: "http://e",
    contentType: "application/x-www-form-urlencoded",
    contentLength: 7,
    postBody: "a=1&b=2",
  });
  assert.equal(typeof msg, "string");
  assert.equal(msg.endsWith("\r\n"), false);
  const lines = msg.split("\r\n");
  assert.equal(lines[0], "1:POST");
  assert.ok(lines.includes("Content-Type: application/x-www-form-urlencoded"));
  assert.ok(lines.includes("7:7"));
  assert.ok(lines.includes("8:application/x-www-form-urlencoded"));
  assert.equal(lines[lines.length - 1], "__0NeatPostData9__:a=1&b=2");
  assert.ok(lines.indexOf("7:7") < lines.indexOf("8:application/x-www-form-urlencoded"));
  assert.ok(lines.indexOf("8:application/x-www-form-urlencoded") < lines.length - 1);
});

check("POST 无请求体包含 Content-Length: 0", () => {
  const msg = buildMessage({
    method: "POST",
    url: "http://e/post",
    type: "normal",
    desc: "Form",
    pageUrl: "http://e/form",
    contentType: "application/x-www-form-urlencoded",
  });
  assert.equal(typeof msg, "string");
  assert.equal(msg.endsWith("\r\n"), false);
  assert.ok(msg.split("\r\n").includes("Content-Length: 0"));
  assert.equal(msg.includes("__0NeatPostData9__"), false);
});

check("typeForUrl", () => {
  assert.equal(typeForUrl("http://e/v.m3u8?token=1"), "hls");
  assert.equal(typeForUrl("http://e/a.mp4", true), "media");
  assert.equal(typeForUrl("http://e/a.zip"), "normal");
  assert.equal(typeForUrl("http://e/v.m3u8?token=1", true), "hls");
});

check("isInterceptableUrl", () => {
  assert.equal(isInterceptableUrl("http://e/a"), true);
  assert.equal(isInterceptableUrl("https://e/a"), true);
  assert.equal(isInterceptableUrl("blob:https://e/1"), false);
  assert.equal(isInterceptableUrl("data:text/plain,hi"), false);
  assert.equal(isInterceptableUrl("ftp://e/a"), false);
});

check("isMediaCandidate", () => {
  assert.equal(isMediaCandidate("http://e/a", "video/mp4"), true);
  assert.equal(isMediaCandidate("http://e/a", "audio/mpeg"), true);
  assert.equal(isMediaCandidate("http://e/a", "application/vnd.apple.mpegurl"), true);
  assert.equal(isMediaCandidate("http://e/a", "application/x-mpegurl"), true);
  assert.equal(isMediaCandidate("http://e/a", "application/dash+xml"), true);
  assert.equal(isMediaCandidate("http://e/v.m3u8?x=1", "text/plain"), true);
  assert.equal(isMediaCandidate("http://e/v.mp4", "text/html"), true);
  assert.equal(isMediaCandidate("http://e/page.html", "text/html"), false);
  assert.equal(isMediaCandidate("http://e/a", ""), false);
});

check("超长消息返回 null", () => {
  const longUrl = "http://e/" + "a".repeat(120000);
  assert.equal(buildMessage({ method: "GET", url: longUrl, type: "normal", desc: "x" }), null);
});

check("URL 不可用返回 null", () => {
  assert.equal(buildMessage({ method: "GET", url: "", type: "normal" }), null);
  assert.equal(buildMessage({ method: "GET", url: "blob:http://e/1", type: "normal" }), null);
  assert.equal(buildMessage(null), null);
});

console.log(`\n结果: ${passed} 通过, ${failed} 失败`);
process.exit(failed === 0 ? 0 : 1);
