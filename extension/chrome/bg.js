// LDM Chrome 扩展后台 Service Worker（经典脚本，非 module）。
importScripts("protocol.js");

const WS_URL = "ws://127.0.0.1:10007/download";
const WS_PROTOCOL = "neatextension.v1";
const MAX_CACHE_ENTRIES = 50;
const MAX_MEDIA_CANDIDATES = 50;
const MEDIA_REQUEST_TYPES = ["media", "xmlhttprequest", "other", "main_frame"];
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

// 通过 webRequest 捕获的最近请求数据，按 URL 索引。
const postCache = new Map();
const headerCache = new Map();

// 每个标签页的媒体候选列表；由媒体嗅探（内容脚本 / 响应观察）填充。
const mediaByTab = new Map();
// 用户关闭面板的标签页集合，持久化在 chrome.storage.local 的 panelHiddenTabs。
let hiddenTabs = new Set();
// 浏览器启动或扩展安装/更新后清空旧的标签页 ID，避免陈旧记录误隐藏新标签页。
let hiddenTabsReset = false;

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
    const clean = neatStripHash(String(url)).split("?")[0];
    return pathBaseName(clean);
  }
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
  broadcastPanelState();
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
  if (!hiddenTabsReset) {
    try {
      const local = await chrome.storage.local.get(["panelHiddenTabs"]);
      if (!hiddenTabsReset) {
        const arr = local && Array.isArray(local.panelHiddenTabs) ? local.panelHiddenTabs : [];
        hiddenTabs = new Set();
        for (let i = 0; i < arr.length; i++) {
          const id = Number(arr[i]);
          if (Number.isFinite(id)) hiddenTabs.add(id);
        }
      }
    } catch (e) {}
  }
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
    const cookies = await chrome.cookies.getAll({ url: neatStripHash(url) });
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
  const target = neatStripHash(pageUrl || "");
  try {
    const tabs = await chrome.tabs.query({});
    if (Array.isArray(tabs) && target) {
      const exact = tabs.find((t) => t && t.url && neatStripHash(t.url) === target);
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
  const initialReferrer = neatStripHash(item.referrer || initialHeader.referer || "");

  // 并行查询元数据，以便尽快取消浏览器下载。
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
  const referrer = neatStripHash(info.referrer || header.referer || initialReferrer);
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
    ? (body.length > 0 ? neatUtf8ByteLength(body) : 0)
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

function headerValue(headers, name) {
  if (!Array.isArray(headers)) return "";
  const lower = name.toLowerCase();
  for (let i = 0; i < headers.length; i++) {
    const h = headers[i];
    if (!h || typeof h.name !== "string") continue;
    if (h.name.toLowerCase() === lower) {
      return h.value === undefined || h.value === null ? "" : String(h.value);
    }
  }
  return "";
}

const MIN_STANDALONE_MEDIA_BYTES = 128 * 1024;

function isPlaylistUrl(url, contentType) {
  const ct = (contentType || "").split(";")[0].trim().toLowerCase();
  if (ct.indexOf("mpegurl") >= 0 || ct === "application/dash+xml") return true;
  const path = neatUrlPathname(url).toLowerCase();
  return path.slice(-5) === ".m3u8" || path.slice(-4) === ".mpd";
}

// 过滤嗅探噪声：HLS/DASH 分片（.ts/.m4s）以及过小的音效碎片，避免浮条在无关页面乱冒或列表被分片刷屏。
function isSniffNoiseCandidate(url, contentType, size) {
  if (isPlaylistUrl(url, contentType)) return false;
  const path = neatUrlPathname(url).toLowerCase();
  if (path.slice(-3) === ".ts" || path.slice(-4) === ".m4s") return true;
  const n = Number(size);
  if (isFinite(n) && n > 0 && n < MIN_STANDALONE_MEDIA_BYTES) return true;
  return false;
}

function addMediaCandidate(tabId, candidate) {
  if (typeof tabId !== "number" || tabId < 0 || !candidate || !candidate.url) return false;
  if (!isInterceptableUrl(candidate.url)) return false;
  if (isSniffNoiseCandidate(candidate.url, candidate.contentType || "", candidate.size)) return false;
  const url = neatStripHash(candidate.url);
  if (!url) return false;
  let list = mediaByTab.get(tabId);
  if (!Array.isArray(list)) {
    list = [];
    mediaByTab.set(tabId, list);
  }
  const hasContentType = typeof candidate.contentType === "string" && candidate.contentType !== "";
  const hasSize = candidate.size !== undefined && candidate.size !== null && candidate.size !== "";
  const title = candidate.title ? String(candidate.title) : urlBaseName(url);
  const idx = list.findIndex((c) => c && neatStripHash(c.url) === url);
  if (idx >= 0) {
    const existing = list[idx];
    let changed = false;
    if (hasContentType && !existing.contentType) {
      existing.contentType = candidate.contentType;
      changed = true;
    }
    if (hasSize && (existing.size === undefined || existing.size === null || existing.size === "")) {
      existing.size = candidate.size;
      changed = true;
    }
    if (isSniffNoiseCandidate(existing.url, existing.contentType, existing.size)) {
      list.splice(idx, 1);
      return true;
    }
    if (title && (!existing.title || existing.title === urlBaseName(existing.url))) {
      if (existing.title !== title) {
        existing.title = title;
        changed = true;
      }
    }
    return changed;
  }
  list.push({
    url: url,
    contentType: hasContentType ? candidate.contentType : "",
    size: hasSize ? candidate.size : undefined,
    title: title,
  });
  while (list.length > MAX_MEDIA_CANDIDATES) list.shift();
  return true;
}

function pushPanelState(tabId) {
  if (typeof tabId !== "number" || tabId < 0) return;
  try {
    chrome.tabs.sendMessage(tabId, {
      type: "mediaCandidates",
      candidates: mediaCandidatesForTab(tabId),
      showPanel: !!showPanel,
      panelHidden: hiddenTabs.has(tabId),
    }, () => {
      void chrome.runtime.lastError;
    });
  } catch (e) {}
}

async function broadcastPanelState() {
  let tabs = [];
  try {
    tabs = await chrome.tabs.query({});
  } catch (e) {
    return;
  }
  if (!Array.isArray(tabs)) return;
  for (let i = 0; i < tabs.length; i++) {
    const tab = tabs[i];
    if (tab && typeof tab.id === "number") pushPanelState(tab.id);
  }
}

function handleMediaResponse(details) {
  if (!details || typeof details.tabId !== "number" || details.tabId < 0) return;
  const url = details.url || "";
  if (!isInterceptableUrl(url)) return;
  let contentType = "";
  let size;
  if (Array.isArray(details.responseHeaders)) {
    contentType = headerValue(details.responseHeaders, "content-type");
    const len = headerValue(details.responseHeaders, "content-length").trim();
    if (/^\d+$/.test(len)) {
      const n = parseInt(len, 10);
      if (n > 0) size = n;
    }
  }
  if (!isMediaCandidate(url, contentType)) return;
  const changed = addMediaCandidate(details.tabId, {
    url: url,
    contentType: contentType,
    size: size,
    title: urlBaseName(url),
  });
  if (changed) pushPanelState(details.tabId);
}

async function persistHiddenTabs() {
  try {
    await chrome.storage.local.set({ panelHiddenTabs: Array.from(hiddenTabs) });
  } catch (e) {}
}

async function clearHiddenTabs() {
  hiddenTabsReset = true;
  hiddenTabs = new Set();
  try {
    await chrome.storage.local.remove("panelHiddenTabs");
  } catch (e) {}
}

function notifyToast(tabId, ok) {
  if (typeof tabId !== "number" || tabId < 0) return;
  try {
    chrome.tabs.sendMessage(tabId, { type: "toast", ok: !!ok }, () => {
      void chrome.runtime.lastError;
    });
  } catch (e) {}
}

async function resolvePanelTabId(message, sender) {
  if (message && typeof message.tabId === "number" && message.tabId >= 0) return message.tabId;
  if (sender && sender.tab && typeof sender.tab.id === "number") return sender.tab.id;
  try {
    const tabs = await chrome.tabs.query({ active: true, currentWindow: true });
    if (tabs && tabs[0] && typeof tabs[0].id === "number") return tabs[0].id;
  } catch (e) {}
  return null;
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
  const tabId = sender && sender.tab && typeof sender.tab.id === "number"
    ? sender.tab.id
    : (message && typeof message.tabId === "number" ? message.tabId : -1);
  let ok = false;
  if (isInterceptableUrl(url) && isWsOpen()) {
    const mediaTitle = (candidate && typeof candidate === "object" && (candidate.title || candidate.name)) ||
      urlBaseName(url);
    const pageUrl = (message && message.pageUrl) || (sender && sender.tab && sender.tab.url) || "";
    const pageTitle = (message && message.pageTitle) || (sender && sender.tab && sender.tab.title) || "";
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
    if (messageText && isWsOpen()) {
      const sock = ws;
      try {
        sock.send(messageText);
        ok = true;
      } catch (e) {
        ok = false;
      }
    }
  }
  notifyToast(tabId, ok);
  return { ok: ok };
}

chrome.runtime.onStartup.addListener(() => {
  clearHiddenTabs();
});

chrome.runtime.onInstalled.addListener(() => {
  clearHiddenTabs();
  try {
    chrome.contextMenus.removeAll(() => {
      void chrome.runtime.lastError;
      chrome.contextMenus.create({
        id: "ctx-download",
        title: chrome.i18n.getMessage("ctxDownload") || "Download with LDM",
        contexts: ["link", "image", "video", "audio", "page"],
      }, () => {
        void chrome.runtime.lastError;
      });
      chrome.contextMenus.create({
        id: "ctx-download-media",
        title: chrome.i18n.getMessage("ctxDownloadMedia") || "Download media with LDM",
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

chrome.webRequest.onHeadersReceived.addListener(
  (details) => {
    handleMediaResponse(details);
  },
  { urls: ["http://*/*", "https://*/*"], types: MEDIA_REQUEST_TYPES },
  ["responseHeaders"]
);

chrome.webRequest.onCompleted.addListener(
  (details) => {
    handleMediaResponse(details);
  },
  { urls: ["http://*/*", "https://*/*"], types: MEDIA_REQUEST_TYPES }
);

chrome.webNavigation.onBeforeNavigate.addListener((details) => {
  if (!details || details.frameId !== 0) return;
  if (typeof details.tabId === "number" && details.tabId >= 0) {
    mediaByTab.delete(details.tabId);
    // 同标签页跳转到新网址时重置「已关闭浮条」状态，避免关掉一次后整个标签页都不再提示
    if (hiddenTabs.delete(details.tabId)) persistHiddenTabs();
  }
});

chrome.tabs.onRemoved.addListener((tabId) => {
  mediaByTab.delete(tabId);
  if (hiddenTabs.delete(tabId)) persistHiddenTabs();
});

chrome.storage.onChanged.addListener((changes, areaName) => {
  if (areaName === "sync" && changes && changes.interceptDownloads) {
    interceptDownloads = changes.interceptDownloads.newValue !== false;
    settingsLoaded = true;
  }
});

chrome.runtime.onMessage.addListener((message, sender, sendResponse) => {
  if (!message || typeof message !== "object") return false;
  if (message.type === "mediaReport") {
    const tabId = sender && sender.tab && typeof sender.tab.id === "number" ? sender.tab.id : -1;
    const items = Array.isArray(message.items) ? message.items : [];
    let changed = false;
    if (tabId >= 0) {
      for (let i = 0; i < items.length; i++) {
        const raw = items[i];
        const item = typeof raw === "string" ? { url: raw } : (raw || {});
        const url = item.url || item.src || "";
        if (!isInterceptableUrl(url)) continue;
        const ct = item.contentType || "";
        if (!isMediaCandidate(url, ct) && !item.kind) continue;
        if (addMediaCandidate(tabId, {
          url: url,
          contentType: ct,
          size: item.size,
          title: item.title || urlBaseName(url),
        })) {
          changed = true;
        }
      }
      if (changed) pushPanelState(tabId);
    }
    try {
      sendResponse({ ok: true });
    } catch (e) {}
    return false;
  }
  if (message.type === "getPanelState") {
    if (sender && sender.tab && typeof sender.tab.id === "number") {
      const tabId = sender.tab.id;
      sendResponse({
        showPanel: !!showPanel,
        candidates: mediaCandidatesForTab(tabId),
        panelHidden: hiddenTabs.has(tabId),
      });
      return false;
    }
    resolvePanelTabId(message, sender)
      .then((tabId) => {
        sendResponse({
          showPanel: !!showPanel,
          candidates: mediaCandidatesForTab(tabId),
          panelHidden: tabId !== null && hiddenTabs.has(tabId),
        });
      })
      .catch(() => {
        sendResponse({ showPanel: !!showPanel, candidates: [], panelHidden: false });
      });
    return true;
  }
  if (message.type === "setPanelHidden") {
    const hidden = !!message.hidden;
    resolvePanelTabId(message, sender)
      .then(async (tabId) => {
        if (tabId !== null && tabId !== undefined) {
          if (hidden) hiddenTabs.add(tabId);
          else hiddenTabs.delete(tabId);
          await persistHiddenTabs();
          pushPanelState(tabId);
        }
        sendResponse({ ok: true, hidden: hidden });
      })
      .catch(() => {
        sendResponse({ ok: false });
      });
    return true;
  }
  if (message.type === "getState") {
    chrome.tabs.query({ active: true, currentWindow: true })
      .then((tabs) => {
        const tab = tabs && tabs[0];
        const tabId = tab && typeof tab.id === "number" ? tab.id : null;
        sendResponse({
          connected: !!connected,
          waiting: !!waiting,
          showPanel: !!showPanel,
          mediaCount: tabId !== null ? mediaCandidatesForTab(tabId).length : 0,
          panelHidden: tabId !== null ? hiddenTabs.has(tabId) : false,
          tabId: tabId,
        });
      })
      .catch(() => {
        sendResponse({
          connected: !!connected,
          waiting: !!waiting,
          showPanel: !!showPanel,
          mediaCount: 0,
          panelHidden: false,
          tabId: null,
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
