// NeatDM Chrome extension protocol helpers.
// Classic script: loaded by bg.js via importScripts("protocol.js") and by tests in node:vm.
// All public functions are declared as globals (no top-level window/self access).

var NEAT_MAX_MESSAGE_BYTES = 118784;

var NEAT_MEDIA_EXTENSIONS = [
  ".m3u8",
  ".mp4",
  ".webm",
  ".mkv",
  ".mp3",
  ".m4a",
  ".flv",
  ".ts",
  ".mov",
  ".aac",
  ".ogg",
  ".wav"
];

function isInterceptableUrl(url) {
  return typeof url === "string" && /^https?:\/\//i.test(url);
}

function neatStripHash(url) {
  if (typeof url !== "string") return "";
  var idx = url.indexOf("#");
  return idx >= 0 ? url.slice(0, idx) : url;
}

function neatUrlPathname(url) {
  if (typeof url !== "string" || !url) return "";
  var s = url;
  var hash = s.indexOf("#");
  if (hash >= 0) s = s.slice(0, hash);
  var query = s.indexOf("?");
  if (query >= 0) s = s.slice(0, query);
  var scheme = s.match(/^[a-zA-Z][a-zA-Z0-9+.\-]*:\/\//);
  if (scheme) {
    var rest = s.slice(scheme[0].length);
    var slash = rest.indexOf("/");
    return slash >= 0 ? rest.slice(slash) : "";
  }
  return s;
}

function typeForUrl(url, mediaContext) {
  var path = neatUrlPathname(url).toLowerCase();
  if (path.length >= 5 && path.slice(-5) === ".m3u8") return "hls";
  if (mediaContext) return "media";
  return "normal";
}

function isMediaCandidate(url, contentType) {
  var ct = typeof contentType === "string" ? contentType : "";
  ct = ct.split(";")[0].trim().toLowerCase();
  if (ct) {
    if (ct.indexOf("video/") === 0 || ct.indexOf("audio/") === 0) return true;
    if (
      ct === "application/vnd.apple.mpegurl" ||
      ct === "application/x-mpegurl" ||
      ct === "application/dash+xml"
    ) {
      return true;
    }
  }
  var path = neatUrlPathname(url).toLowerCase();
  if (!path) return false;
  for (var i = 0; i < NEAT_MEDIA_EXTENSIONS.length; i++) {
    var ext = NEAT_MEDIA_EXTENSIONS[i];
    if (path.length >= ext.length && path.slice(-ext.length) === ext) return true;
  }
  return false;
}

function neatUtf8ByteLength(str) {
  var len = 0;
  for (var i = 0; i < str.length; i++) {
    var code = str.charCodeAt(i);
    if (code < 0x80) {
      len += 1;
    } else if (code < 0x800) {
      len += 2;
    } else if (code >= 0xd800 && code <= 0xdbff && i + 1 < str.length) {
      var next = str.charCodeAt(i + 1);
      if (next >= 0xdc00 && next <= 0xdfff) {
        len += 4;
        i++;
      } else {
        len += 3;
      }
    } else {
      len += 3;
    }
  }
  return len;
}

function neatAddExtraHeader(lines, name, value) {
  if (!name || value === undefined || value === null || value === "") return;
  var headerName = String(name);
  if (!/^x-/i.test(headerName)) headerName = "X-" + headerName;
  lines.push(headerName + ": " + String(value));
}

function neatAppendExtraHeaders(lines, extraHeaders) {
  if (!extraHeaders) return;
  if (Array.isArray(extraHeaders)) {
    for (var i = 0; i < extraHeaders.length; i++) {
      var item = extraHeaders[i];
      if (!item) continue;
      if (Array.isArray(item)) {
        neatAddExtraHeader(lines, item[0], item[1]);
      } else if (typeof item === "object") {
        neatAddExtraHeader(lines, item.name || item.key, item.value);
      }
    }
    return;
  }
  if (typeof extraHeaders === "object") {
    var keys = Object.keys(extraHeaders);
    for (var j = 0; j < keys.length; j++) {
      neatAddExtraHeader(lines, keys[j], extraHeaders[keys[j]]);
    }
  }
}

function buildMessage(fields) {
  if (!fields || typeof fields !== "object") return null;
  var url = typeof fields.url === "string" ? fields.url : "";
  if (!isInterceptableUrl(url)) return null;

  var method = String(fields.method || "GET").toUpperCase();
  if (method !== "POST") method = "GET";

  var type = fields.type ? String(fields.type) : "normal";
  if (type !== "normal" && type !== "media" && type !== "hls") type = "normal";

  var desc = fields.desc !== undefined && fields.desc !== null ? String(fields.desc) : "";
  var title = fields.title !== undefined && fields.title !== null ? String(fields.title) : "";
  var line4 = desc || title;

  var pageUrl = fields.pageUrl !== undefined && fields.pageUrl !== null ? String(fields.pageUrl) : "";
  var referer = fields.referer !== undefined && fields.referer !== null && fields.referer !== ""
    ? String(fields.referer)
    : pageUrl;
  referer = neatStripHash(referer);

  var contentType = fields.contentType !== undefined && fields.contentType !== null
    ? String(fields.contentType)
    : "";
  var contentLength = fields.contentLength;

  var lines = [];
  lines.push("1:" + method);
  lines.push("2:" + url);
  lines.push("6:" + type);
  lines.push("4:" + line4);
  if (fields.origin) lines.push("Origin: " + String(fields.origin));
  if (referer) lines.push("Referer: " + referer);
  if (pageUrl) lines.push("5:" + pageUrl);
  if (fields.cookie) lines.push("Cookie: " + String(fields.cookie));
  if (fields.userAgent) lines.push("User-Agent: " + String(fields.userAgent));
  if (method === "POST" && contentType) lines.push("Content-Type: " + contentType);
  if (fields.contentDisposition) {
    lines.push("Content-Disposition: " + String(fields.contentDisposition));
  }
  if (fields.mediaDesc) lines.push("9:" + String(fields.mediaDesc));
  neatAppendExtraHeaders(lines, fields.extraHeaders);

  var body = fields.postBody !== undefined && fields.postBody !== null
    ? String(fields.postBody)
    : "";
  var hasBody = method === "POST" && body.length > 0;

  if (method === "POST") {
    if (contentLength === undefined || contentLength === null || contentLength === "") {
      contentLength = hasBody ? neatUtf8ByteLength(body) : 0;
    }
    lines.push("7:" + String(contentLength));
    if (contentType) lines.push("8:" + contentType);
    if (hasBody) {
      lines.push("__0NeatPostData9__:" + body);
    } else {
      lines.push("Content-Length: 0");
    }
  } else if (fields.waiting) {
    if (contentType) lines.push("8:" + contentType);
    if (contentLength !== undefined && contentLength !== null && contentLength !== "") {
      lines.push("7:" + String(contentLength));
    }
  }

  var message = lines.join("\r\n");
  if (neatUtf8ByteLength(message) > NEAT_MAX_MESSAGE_BYTES) return null;
  return message;
}

if (typeof module !== "undefined" && module.exports) {
  module.exports = {
    buildMessage: buildMessage,
    isInterceptableUrl: isInterceptableUrl,
    typeForUrl: typeForUrl,
    isMediaCandidate: isMediaCandidate
  };
}
