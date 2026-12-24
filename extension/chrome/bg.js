// NeatDM Chrome extension background service worker (classic, not a module).
importScripts("protocol.js");

const WS_URL = "ws://127.0.0.1:10007/download";
const WS_PROTOCOL = "neatextension.v1";
const MAX_CACHE_ENTRIES = 50;
const RECONNECT_MIN_MS = 1000;
const RECONNECT_MAX_MS = 5000;

let ws = null;
let connected = false;
let waiting = false;
let showPanel = true;
let reconnectDelay = RECONNECT_MIN_MS;
let reconnectTimer = null;

let interceptDownloads = true;
let settingsLoaded = false;

// Recent request data captured via webRequest, keyed by URL.
const postCache = new Map();
const headerCache = new Map();

// Media candidates per tab; populated by media sniffing (content script / response observation).
const mediaByTab = new Map();

function stateStorage() {
  try {
    if (chrome.storage && chrome.storage.session) return chrome.storage.session;
  } catch (e) {}
  return chrome.storage.local;
}

function defaultUserAgent() {
  try {
    if (typeof navigator !== "undefined" && navigator.userAgent) return navigator.userAgent;
  } catch (e) {}
  return "";
}

function stripHash(url) {
  if (typeof url !== "string") return "";
  const idx = url.indexOf("#");
  return idx >= 0 ? url.slice(0, idx) : url;
}

function originOf(url) {
  if (!url) return "";
  try {
    const origin = new URL(url).origin;
    return origin && origin !== "null" ? origin : "";
  } catch (e) {
    return "";
  }
}

function pathBaseName(filePath) {
  if (!filePath) return "";
  const parts = String(filePath).split(/[\\/]/);
  return parts[parts.length - 1] || "";
}

function urlBaseName(url) {
  if (!url) return "";
  try {
    const u = new URL(url);
    const name = pathBaseName(u.pathname || "");
    try {
      return decodeURIComponent(name);
    } catch (e) {
      return name;
    }
  } catch (e) {
    const clean = stripHash(String(url)).split("?")[0];
    return pathBaseName(clean);
  }
}

function utf8ByteLength(str) {
  try {
    if (typeof TextEncoder !== "undefined") return new TextEncoder().encode(str).length;
  } catch (e) {}
  let len = 0;
  for (let i = 0; i < str.length; i++) {
    const code = str.charCodeAt(i);
    if (code < 0x80) len += 1;
    else if (code < 0x800) len += 2;
    else if (code >= 0xd800 && code <= 0xdbff && i + 1 < str.length) {
      const next = str.charCodeAt(i + 1);
      if (next >= 0xdc00 && next <= 0xdfff) {
        len += 4;
        i++;
      } else {
        len += 3;
      }
    } else len += 3;
  }
  return len;
}

function cacheSet(map, key, value) {
  if (!key) return;
  if (map.has(key)) map.delete(key);
  map.set(key, value);
  while (map.size > MAX_CACHE_ENTRIES) {
    const oldest = map.keys().next().value;
    map.delete(oldest);
  }
}

function updateBadge() {
  try {
    chrome.action.setBadgeText({ text: connected ? "" : "!" }, () => {
      void chrome.runtime.lastError;
    });
    chrome.action.setBadgeBackgroundColor({ color: "#D93025" }, () => {
      void chrome.runtime.lastError;
    });
  } catch (e) {}
}

function markNotConnected() {
  try {
    chrome.action.setBadgeText({ text: "!" }, () => {
      void chrome.runtime.lastError;
    });
  } catch (e) {}
}

async function persistState() {
  try {
    await stateStorage().set({ connected: connected, waiting: waiting, showPanel: showPanel });
  } catch (e) {}
}

function broadcastState() {
  try {
    chrome.runtime.sendMessage(
      { type: "state", connected: connected, waiting: waiting, showPanel: showPanel },
      () => {
        void chrome.runtime.lastError;
      }
    );
  } catch (e) {}
}

function setConnected(value) {
  value = !!value;
  const changed = connected !== value;
  connected = value;
  let waitingChanged = false;
  if (!value && waiting) {
    waiting = false;
    waitingChanged = true;
  }
  updateBadge();
  if (changed || waitingChanged) {
    persistState();
    broadcastState();
  }
}

function setWaiting(value) {
  value = !!value;
  if (waiting === value) return;
  waiting = value;
  persistState();
  broadcastState();
}

function setShowPanel(value) {
  value = !!value;
  if (showPanel === value) return;
  showPanel = value;
  persistState();
  broadcastState();
}

function isWsOpen() {
  return connected && ws !== null && ws.readyState === 1;
}

function handleServerMessage(data) {
  if (typeof data !== "string") return;
  if (data.indexOf("Version") >= 0) return;
  const text = data.trim();
  if (!text) return;
  if (text === "waiting") {
    setWaiting(true);
    return;
  }
  if (text === "nowaiting") {
    setWaiting(false);
    return;
  }
  if (text.indexOf("ShowPanelChrome=") === 0) {
    setShowPanel(text.slice("ShowPanelChrome=".length) === "1");
  }
}

function scheduleReconnect() {
  if (reconnectTimer) return;
  const delay = reconnectDelay;
  reconnectDelay = Math.min(reconnectDelay * 2, RECONNECT_MAX_MS);
  reconnectTimer = setTimeout(() => {
    reconnectTimer = null;
    connectWS();
  }, delay);
}

function dropSocket(sock) {
  if (ws !== sock) return;
  ws = null;
  try {
    sock.close();
  } catch (e) {}
  setConnected(false);
  scheduleReconnect();
}

function connectWS() {
  if (reconnectTimer) {
    clearTimeout(reconnectTimer);
    reconnectTimer = null;
  }
  if (ws && (ws.readyState === 0 || ws.readyState === 1)) return;
  let sock;
  try {
    sock = new WebSocket(WS_URL, WS_PROTOCOL);
  } catch (e) {
    scheduleReconnect();
    return;
  }
  ws = sock;
  sock.onopen = () => {
    if (ws !== sock) return;
    reconnectDelay = RECONNECT_MIN_MS;
    if (waiting) setWaiting(false);
    setConnected(true);
  };
  sock.onmessage = (event) => {
    if (ws !== sock) return;
    handleServerMessage(event.data);
  };
  sock.onclose = () => {
    dropSocket(sock);
  };
  sock.onerror = () => {
    dropSocket(sock);
  };
}

async function loadSettings() {
  try {
    const items = await chrome.storage.sync.get({ interceptDownloads: true });
    interceptDownloads = items.interceptDownloads !== false;
  } catch (e) {}
  settingsLoaded = true;
}

async function loadState() {
  try {
    const stored = await stateStorage().get(["waiting", "showPanel"]);
    if (stored) {
      if (typeof stored.waiting === "boolean") waiting = stored.waiting;
      if (typeof stored.showPanel === "boolean") showPanel = stored.showPanel;
    }
  } catch (e) {}
  await loadSettings();
}

async function init() {
  await loadState();
  updateBadge();
  broadcastState();
  connectWS();
}

async function getCookieString(url) {
  try {
    const cookies = await chrome.cookies.getAll({ url: stripHash(url) });
    if (!Array.isArray(cookies) || cookies.length === 0) return "";
    return cookies
      .map((c) => c.name + "=" + (c.value === undefined || c.value === null ? "" : c.value))
      .join("; ");
  } catch (e) {
    return "";
  }
}

function extractPostBody(requestBody) {
  if (!requestBody) return "";
  if (Array.isArray(requestBody.raw) && requestBody.raw.length > 0) {
    const chunks = [];
    for (let i = 0; i < requestBody.raw.length; i++) {
      const part = requestBody.raw[i];
      if (!part || !part.bytes) continue;
      try {
        if (typeof part.bytes === "string") {
          chunks.push(part.bytes);
        } else if (typeof TextDecoder !== "undefined") {
          let bytes;
          if (part.bytes instanceof Uint8Array) bytes = part.bytes;
          else bytes = new Uint8Array(part.bytes);
          chunks.push(new TextDecoder("utf-8").decode(bytes));
        }
      } catch (e) {}
    }
    if (chunks.length > 0) return chunks.join("");
  }
  if (requestBody.formData) {
    const params = [];
    const keys = Object.keys(requestBody.formData);
    for (let i = 0; i < keys.length; i++) {
      const key = keys[i];
      const values = requestBody.formData[key];
      if (Array.isArray(values)) {
        for (let j = 0; j < values.length; j++) {
          params.push(encodeURIComponent(key) + "=" + encodeURIComponent(String(values[j])));
        }
      } else if (values !== undefined) {
        params.push(encodeURIComponent(key) + "=" + encodeURIComponent(String(values)));
      }
    }
    return params.join("&");
  }
  return "";
}

async function findPageTitle(pageUrl, fallback) {
  const target = stripHash(pageUrl || "");
  try {
    const tabs = await chrome.tabs.query({});
    if (Array.isArray(tabs) && target) {
      const exact = tabs.find((t) => t && t.url && stripHash(t.url) === target);
      if (exact && exact.title) return exact.title;
    }
  } catch (e) {}
  try {
    const activeTabs = await chrome.tabs.query({ active: true, currentWindow: true });
    if (activeTabs && activeTabs[0] && activeTabs[0].title) return activeTabs[0].title;
  } catch (e) {}
  return fallback || "";
}

async function handleDownloadCreated(item) {
  if (!item || typeof item.id !== "number") return;
  if (!settingsLoaded) await loadSettings();
  if (!interceptDownloads) return;

  const initialUrl = item.finalUrl || item.url || "";
  if (!isInterceptableUrl(initialUrl)) return;
  if (!isWsOpen()) return;

  const initialHeader = headerCache.get(initialUrl) || headerCache.get(item.url || "") || {};
  const initialReferrer = stripHash(item.referrer || initialHeader.referer || "");

  // Run the metadata lookups in parallel so the browser download can be cancelled quickly.
  const results = await Promise.all([
    (async () => {
      try {
        return await chrome.downloads.search({ id: item.id });
      } catch (e) {
        return [];
      }
    })(),
    getCookieString(initialUrl),
    findPageTitle(initialReferrer, ""),
  ]);
  const found = results[0];
  let info = item;
  if (Array.isArray(found) && found.length > 0) info = found[0];

  const targetUrl = info.finalUrl || info.url || initialUrl;
  if (!isInterceptableUrl(targetUrl)) return;
  if (!isWsOpen()) return;

  const header = headerCache.get(targetUrl) || headerCache.get(info.url || "") || initialHeader;
  const post = postCache.get(targetUrl) || postCache.get(info.url || "") || null;
  const method = post ? "POST" : "GET";
  const referrer = stripHash(info.referrer || header.referer || initialReferrer);
  const pageUrl = referrer;
  let pageTitle = results[2];
  let cookie = results[1];
  if (targetUrl !== initialUrl || referrer !== initialReferrer) {
    const extra = await Promise.all([getCookieString(targetUrl), findPageTitle(referrer, "")]);
    cookie = extra[0];
    pageTitle = extra[1];
  }
  const filename = pathBaseName(info.filename) || urlBaseName(targetUrl);
  const body = method === "POST" ? post.postBody || "" : "";
  const contentType = method === "POST"
    ? (post.contentType || header.contentType || "")
    : (info.mime || header.contentType || "");
  const contentLength = method === "POST"
    ? (body.length > 0 ? utf8ByteLength(body) : 0)
    : (typeof info.totalBytes === "number" && info.totalBytes > 0 ? info.totalBytes : undefined);

  const message = buildMessage({
    method: method,
    url: targetUrl,
    type: "normal",
    desc: pageTitle || filename,
    title: filename,
    pageUrl: pageUrl,
    referer: referrer,
    origin: header.origin || originOf(pageUrl) || "",
    cookie: cookie,
    userAgent: header.userAgent || defaultUserAgent(),
    contentType: contentType,
    contentLength: contentLength,
    postBody: method === "POST" ? body : undefined,
    extraHeaders: header.extraHeaders || {},
    waiting: method === "GET" ? waiting : false,
  });
  if (!message) return;
  if (!isWsOpen()) return;

  const sock = ws;
  try {
    sock.send(message);
  } catch (e) {
    return;
  }
  try {
    await chrome.downloads.cancel(item.id);
  } catch (e) {}
  try {
    await chrome.downloads.erase({ id: item.id });
  } catch (e) {}
}

async function handleContextMenuClick(info, tab) {
  if (!info) return;
  const url = info.linkUrl || info.srcUrl || info.pageUrl || (tab && tab.url) || "";
  if (!isInterceptableUrl(url)) {
    markNotConnected();
    return;
  }
  if (!isWsOpen()) {
    markNotConnected();
    return;
  }
  const mediaContext = info.menuItemId === "ctx-download-media" ||
    info.context === "video" || info.context === "audio";
  const type = typeForUrl(url, mediaContext);
  const pageUrl = info.pageUrl || (tab && tab.url) || "";
  const filename = urlBaseName(url);
  const selection = info.selectionText ? String(info.selectionText).trim() : "";
  const desc = selection || info.documentTitle || (tab && tab.title) || filename;
  const cookie = await getCookieString(url);
  const header = headerCache.get(url) || {};
  const mediaDesc = (type === "media" || type === "hls") ? desc : "";
  const message = buildMessage({
    method: "GET",
    url: url,
    type: type,
    desc: desc,
    title: filename,
    pageUrl: pageUrl,
    referer: pageUrl,
    origin: originOf(pageUrl) || pageUrl,
    cookie: cookie,
    userAgent: header.userAgent || defaultUserAgent(),
    mediaDesc: mediaDesc,
    extraHeaders: header.extraHeaders || {},
    waiting: waiting,
  });
  if (!message) {
    markNotConnected();
    return;
  }
  if (!isWsOpen()) {
    markNotConnected();
    return;
  }
  const sock = ws;
  try {
    sock.send(message);
  } catch (e) {
    markNotConnected();
  }
}

function mediaCandidatesForTab(tabId) {
  if (tabId === undefined || tabId === null) return [];
  const list = mediaByTab.get(tabId);
  return Array.isArray(list) ? list : [];
}

async function getActiveMediaCount() {
  try {
    const tabs = await chrome.tabs.query({ active: true, currentWindow: true });
    if (!tabs || !tabs[0]) return 0;
    return mediaCandidatesForTab(tabs[0].id).length;
  } catch (e) {
    return 0;
  }
}

async function handleDownloadMedia(message, sender) {
  const candidate = message && message.candidate;
  const url = typeof candidate === "string"
    ? candidate
    : (candidate && (candidate.url || candidate.src)) || "";
  if (!isInterceptableUrl(url)) return { ok: false };
  if (!isWsOpen()) return { ok: false };

  const mediaTitle = (candidate && typeof candidate === "object" && (candidate.title || candidate.name)) ||
    urlBaseName(url);
  const pageUrl = message.pageUrl || (sender && sender.tab && sender.tab.url) || "";
  const pageTitle = message.pageTitle || (sender && sender.tab && sender.tab.title) || "";
  const type = typeForUrl(url, true);
  const cookie = await getCookieString(url);
  const header = headerCache.get(url) || {};
  const contentLength = candidate && typeof candidate === "object" &&
    candidate.size !== undefined && candidate.size !== null && candidate.size !== ""
    ? candidate.size
    : undefined;
  const messageText = buildMessage({
    method: "GET",
    url: url,
    type: type,
    desc: mediaTitle,
    title: pageTitle || mediaTitle,
    pageUrl: pageUrl,
    referer: pageUrl,
    origin: header.origin || originOf(pageUrl) || "",
    cookie: cookie,
    userAgent: header.userAgent || defaultUserAgent(),
    contentType: (candidate && typeof candidate === "object" && candidate.contentType) ||
      header.contentType || "",
    contentLength: contentLength,
    mediaDesc: mediaTitle,
    extraHeaders: header.extraHeaders || {},
    waiting: waiting,
  });
  if (!messageText) return { ok: false };
  if (!isWsOpen()) return { ok: false };
  const sock = ws;
  try {
    sock.send(messageText);
  } catch (e) {
    return { ok: false };
  }
  return { ok: true };
}

chrome.runtime.onInstalled.addListener(() => {
  try {
    chrome.contextMenus.removeAll(() => {
      void chrome.runtime.lastError;
      chrome.contextMenus.create({
        id: "ctx-download",
        title: chrome.i18n.getMessage("ctxDownload") || "Download with NeatDM",
        contexts: ["link", "image", "video", "audio", "page"],
      }, () => {
        void chrome.runtime.lastError;
      });
      chrome.contextMenus.create({
        id: "ctx-download-media",
        title: chrome.i18n.getMessage("ctxDownloadMedia") || "Download media with NeatDM",
        contexts: ["video", "audio", "link"],
      }, () => {
        void chrome.runtime.lastError;
      });
    });
  } catch (e) {}
});

chrome.contextMenus.onClicked.addListener((info, tab) => {
  handleContextMenuClick(info, tab).catch(() => {});
});

chrome.webRequest.onBeforeRequest.addListener(
  (details) => {
    if (!details || !details.url || details.method !== "POST") return;
    const body = extractPostBody(details.requestBody);
    cacheSet(postCache, details.url, { method: "POST", postBody: body, contentType: "" });
  },
  { urls: ["http://*/*", "https://*/*"] },
  ["requestBody"]
);

chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (!details || !details.url) return;
    const prev = headerCache.get(details.url) || {};
    const next = Object.assign({}, prev);
    let extra = null;
    const headers = details.requestHeaders || [];
    for (let i = 0; i < headers.length; i++) {
      const h = headers[i];
      if (!h || !h.name) continue;
      const lower = h.name.toLowerCase();
      const value = h.value === undefined || h.value === null ? "" : String(h.value);
      if (lower === "referer") next.referer = value;
      else if (lower === "origin") next.origin = value;
      else if (lower === "user-agent") next.userAgent = value;
      else if (lower === "content-type") next.contentType = value;
      else if (lower.indexOf("x-") === 0) {
        if (!extra) extra = Object.assign({}, prev.extraHeaders || {});
        extra[h.name] = value;
      }
    }
    if (extra) next.extraHeaders = extra;
    if (Object.keys(next).length > 0) cacheSet(headerCache, details.url, next);
    const post = postCache.get(details.url);
    if (post && next.contentType) post.contentType = next.contentType;
  },
  { urls: ["http://*/*", "https://*/*"] },
  ["requestHeaders"]
);

chrome.downloads.onCreated.addListener((item) => {
  handleDownloadCreated(item).catch(() => {});
});

chrome.storage.onChanged.addListener((changes, areaName) => {
  if (areaName === "sync" && changes && changes.interceptDownloads) {
    interceptDownloads = changes.interceptDownloads.newValue !== false;
    settingsLoaded = true;
  }
});

chrome.runtime.onMessage.addListener((message, sender, sendResponse) => {
  if (!message || typeof message !== "object") return false;
  if (message.type === "getState") {
    getActiveMediaCount()
      .then((mediaCount) => {
        sendResponse({
          connected: !!connected,
          waiting: !!waiting,
          showPanel: !!showPanel,
          mediaCount: mediaCount,
        });
      })
      .catch(() => {
        sendResponse({
          connected: !!connected,
          waiting: !!waiting,
          showPanel: !!showPanel,
          mediaCount: 0,
        });
      });
    return true;
  }
  if (message.type === "setIntercept") {
    const value = !!message.value;
    interceptDownloads = value;
    settingsLoaded = true;
    chrome.storage.sync
      .set({ interceptDownloads: value })
      .then(() => sendResponse({ ok: true }))
      .catch(() => sendResponse({ ok: false }));
    return true;
  }
  if (message.type === "downloadMedia") {
    handleDownloadMedia(message, sender)
      .then((result) => sendResponse(result))
      .catch(() => sendResponse({ ok: false }));
    return true;
  }
  return false;
});

init().catch(() => {});
