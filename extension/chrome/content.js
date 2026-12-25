// LDM Chrome 扩展内容脚本：媒体候选嗅探与页面内 Shadow DOM 面板。
(function () {
  "use strict";

  var MEDIA_EXTENSIONS = [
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

  var PANEL_CSS = [
    ":host { position: fixed; right: 16px; bottom: 16px; z-index: 2147483647; }",
    "* { box-sizing: border-box; }",
    ".panel {",
    "  width: 300px;",
    "  max-height: 320px;",
    "  display: flex;",
    "  flex-direction: column;",
    "  background: #1B1D20;",
    "  color: #E6E8EA;",
    "  border-radius: 12px;",
    "  box-shadow: 0 10px 30px rgba(0, 0, 0, 0.45), 0 0 0 1px rgba(255, 255, 255, 0.06);",
    "  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif;",
    "  font-size: 13px;",
    "  line-height: 1.4;",
    "  overflow: hidden;",
    "}",
    ".header {",
    "  display: flex;",
    "  align-items: center;",
    "  gap: 8px;",
    "  padding: 10px 12px;",
    "  border-bottom: 1px solid rgba(255, 255, 255, 0.08);",
    "  flex: 0 0 auto;",
    "  cursor: grab;",
    "  user-select: none;",
    "  -webkit-user-select: none;",
    "  touch-action: none;",
    "}",
    ".header.dragging { cursor: grabbing; }",
    ".logo { display: inline-flex; width: 18px; height: 18px; color: #F4F1EA; flex: 0 0 auto; }",
    ".logo svg { width: 18px; height: 18px; display: block; }",
    ".title {",
    "  flex: 1 1 auto;",
    "  font-weight: 600;",
    "  font-size: 13px;",
    "  color: #E6E8EA;",
    "  white-space: nowrap;",
    "  overflow: hidden;",
    "  text-overflow: ellipsis;",
    "}",
    ".close {",
    "  appearance: none;",
    "  border: 0;",
    "  background: transparent;",
    "  color: #9AA0A6;",
    "  font-size: 18px;",
    "  line-height: 1;",
    "  cursor: pointer;",
    "  padding: 0 3px;",
    "  border-radius: 4px;",
    "  flex: 0 0 auto;",
    "}",
    ".close:hover { color: #E6E8EA; background: rgba(255, 255, 255, 0.08); }",
    ".toast {",
    "  display: none;",
    "  margin: 8px 12px 0;",
    "  padding: 6px 8px;",
    "  border-radius: 8px;",
    "  font-size: 12px;",
    "  flex: 0 0 auto;",
    "}",
    ".toast.ok {",
    "  display: block;",
    "  color: #E6E8EA;",
    "  background: rgba(62, 198, 168, 0.22);",
    "  border: 1px solid rgba(62, 198, 168, 0.5);",
    "}",
    ".toast.fail {",
    "  display: block;",
    "  color: #FFD5D5;",
    "  background: rgba(217, 48, 37, 0.22);",
    "  border: 1px solid rgba(217, 48, 37, 0.5);",
    "}",
    ".list {",
    "  flex: 1 1 auto;",
    "  min-height: 0;",
    "  max-height: 264px;",
    "  overflow-y: auto;",
    "  padding: 8px;",
    "  display: flex;",
    "  flex-direction: column;",
    "  gap: 6px;",
    "}",
    ".item {",
    "  display: flex;",
    "  flex-direction: column;",
    "  gap: 2px;",
    "  padding: 8px 10px;",
    "  border-radius: 8px;",
    "  background: rgba(255, 255, 255, 0.04);",
    "  border: 1px solid rgba(255, 255, 255, 0.06);",
    "  cursor: pointer;",
    "}",
    ".item:hover { background: rgba(62, 198, 168, 0.14); border-color: rgba(62, 198, 168, 0.45); }",
    ".item.sent { border-color: rgba(62, 198, 168, 0.65); }",
    ".item .name {",
    "  font-size: 12px;",
    "  font-weight: 600;",
    "  color: #E6E8EA;",
    "  white-space: nowrap;",
    "  overflow: hidden;",
    "  text-overflow: ellipsis;",
    "}",
    ".item .meta {",
    "  font-size: 11px;",
    "  color: #9AA0A6;",
    "  display: flex;",
    "  align-items: center;",
    "  gap: 6px;",
    "}",
    ".item .type { color: #3EC6A8; font-weight: 600; }"
  ].join("\n");

  // 品牌标识：LDM 字母标识，与新版图标一致
  var LOGO_SVG =
    '<svg viewBox="0 0 24 24" fill="none" aria-hidden="true" data-logo="ldm">' +
    '<g stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">' +
    '<path d="M4.5 7.1 V16.1 H7.9"/>' +
    '<path d="M9.75 7.1 H11.6 C13.5 7.1 14.6 8.6 14.6 11.6 C14.6 14.6 13.5 16.1 11.6 16.1 H9.75 Z"/>' +
    '</g>' +
    '<path d="M16.5 16.1 V7.5 L18.75 12 L21 7.5 V16.1" stroke="#3EC6A8" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>' +
    "</svg>";

  var isTopFrame = false;
  try {
    isTopFrame = window.top === window;
  } catch (e) {
    isTopFrame = false;
  }

  var candidates = [];
  var showPanel = true;
  var panelHidden = false;

  var PANEL_POS_KEY = "panelPos";
  var PANEL_MARGIN = 8;
  var panelPos = null;
  var panelPosApplied = false;
  var dragState = null;

  var host = null;
  var shadow = null;
  var listEl = null;
  var toastEl = null;
  var toastTimer = null;
  var lastListKey = "";

  var reported = Object.create(null);
  var pendingReport = Object.create(null);
  var reportTimer = null;
  var observersStarted = false;

  function t(key, fallback) {
    try {
      var text = chrome.i18n.getMessage(key);
      if (text) return text;
    } catch (e) {}
    return fallback || key;
  }

  function isInterceptable(url) {
    return typeof url === "string" && /^https?:\/\//i.test(url);
  }

  function urlPathname(url) {
    try {
      return new URL(url).pathname.toLowerCase();
    } catch (e) {
      return "";
    }
  }

  function hasMediaExtension(url) {
    var path = urlPathname(url);
    for (var i = 0; i < MEDIA_EXTENSIONS.length; i++) {
      var ext = MEDIA_EXTENSIONS[i];
      if (path.length >= ext.length && path.slice(-ext.length) === ext) return true;
    }
    return false;
  }

  function urlFileName(url) {
    try {
      var name = new URL(url).pathname.split("/").pop() || "";
      try {
        return decodeURIComponent(name);
      } catch (e) {
        return name;
      }
    } catch (e) {
      var clean = String(url).split("#")[0].split("?")[0];
      return clean.split("/").pop() || "";
    }
  }

  function queueReport(url, item) {
    if (!isInterceptable(url)) return;
    var key = url.split("#")[0];
    if (reported[key]) return;
    pendingReport[key] = item;
    if (reportTimer) return;
    reportTimer = setTimeout(flushReports, 300);
  }

  function flushReports() {
    reportTimer = null;
    var keys = Object.keys(pendingReport);
    if (keys.length === 0) return;
    var items = [];
    for (var i = 0; i < keys.length; i++) {
      var key = keys[i];
      reported[key] = true;
      items.push(pendingReport[key]);
    }
    pendingReport = Object.create(null);
    try {
      chrome.runtime.sendMessage({ type: "mediaReport", items: items }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
  }

  function scanMediaElements(root) {
    if (!root) return;
    var nodes = [];
    if (root.nodeType === 1) {
      var rootTag = (root.tagName || "").toUpperCase();
      if (rootTag === "VIDEO" || rootTag === "AUDIO" || rootTag === "SOURCE") {
        nodes.push(root);
      }
    }
    if (root.querySelectorAll) {
      var found = root.querySelectorAll("video, audio, source");
      for (var i = 0; i < found.length; i++) nodes.push(found[i]);
    }
    for (var j = 0; j < nodes.length; j++) {
      var el = nodes[j];
      var tag = (el.tagName || "").toLowerCase();
      var src = el.currentSrc || el.src ||
        (el.getAttribute ? (el.getAttribute("src") || "") : "") || "";
      if (!isInterceptable(src)) continue;
      queueReport(src, {
        url: src,
        title: urlFileName(src),
        contentType: "",
        size: undefined,
        kind: tag === "source" ? "video" : tag
      });
    }
  }

  function scanPerformanceResources() {
    try {
      if (typeof performance === "undefined" || !performance.getEntriesByType) return;
      var entries = performance.getEntriesByType("resource") || [];
      for (var i = 0; i < entries.length; i++) {
        var name = entries[i] && entries[i].name;
        if (!isInterceptable(name)) continue;
        if (!hasMediaExtension(name)) continue;
        queueReport(name, {
          url: name,
          title: urlFileName(name),
          contentType: "",
          size: undefined,
          kind: "resource"
        });
      }
    } catch (e) {}
  }

  function startObservers() {
    if (observersStarted) return;
    if (!document.documentElement) {
      setTimeout(startObservers, 10);
      return;
    }
    observersStarted = true;
    scanMediaElements(document.documentElement);
    scanPerformanceResources();
    try {
      var mo = new MutationObserver(function (mutations) {
        for (var i = 0; i < mutations.length; i++) {
          var mutation = mutations[i];
          if (mutation.type === "attributes") {
            if (mutation.target && mutation.target.nodeType === 1) {
              scanMediaElements(mutation.target);
            }
            continue;
          }
          var added = mutation.addedNodes;
          for (var j = 0; j < added.length; j++) {
            if (added[j] && added[j].nodeType === 1) scanMediaElements(added[j]);
          }
        }
      });
      mo.observe(document.documentElement, {
        childList: true,
        subtree: true,
        attributes: true,
        attributeFilter: ["src"]
      });
    } catch (e) {}
    setInterval(function () {
      scanPerformanceResources();
    }, 2000);
    if (document.readyState !== "complete") {
      window.addEventListener("load", function () {
        scanMediaElements(document.documentElement);
        scanPerformanceResources();
      }, { once: true });
    }
  }

  function formatSize(size) {
    var n = Number(size);
    if (!isFinite(n) || n <= 0) return "";
    if (n < 1024) return n + " B";
    if (n < 1024 * 1024) return (n / 1024).toFixed(n < 10240 ? 1 : 0) + " KB";
    if (n < 1024 * 1024 * 1024) return (n / (1024 * 1024)).toFixed(1) + " MB";
    return (n / (1024 * 1024 * 1024)).toFixed(2) + " GB";
  }

  function typeLabel(candidate) {
    var url = candidate.url || "";
    var ct = (candidate.contentType || "").toLowerCase();
    var path = urlPathname(url);
    if (path.length >= 5 && path.slice(-5) === ".m3u8") return t("panelTypeHls", "HLS");
    if (ct.indexOf("mpegurl") >= 0) return t("panelTypeHls", "HLS");
    if (ct.indexOf("video/") === 0) return t("panelTypeVideo", "Video");
    if (ct.indexOf("audio/") === 0) return t("panelTypeAudio", "Audio");
    if (/\.(mp4|webm|mkv|mov|flv)$/.test(path)) return t("panelTypeVideo", "Video");
    if (/\.(mp3|m4a|aac|ogg|wav)$/.test(path)) return t("panelTypeAudio", "Audio");
    return t("panelTypeMedia", "Media");
  }

  function clampPanelPosition(left, top) {
    var rect = host ? host.getBoundingClientRect() : { width: 300, height: 200 };
    var width = rect.width || 300;
    var height = rect.height || 200;
    var maxLeft = Math.max(PANEL_MARGIN, window.innerWidth - width - PANEL_MARGIN);
    var maxTop = Math.max(PANEL_MARGIN, window.innerHeight - height - PANEL_MARGIN);
    return {
      left: Math.round(Math.min(Math.max(left, PANEL_MARGIN), maxLeft)),
      top: Math.round(Math.min(Math.max(top, PANEL_MARGIN), maxTop))
    };
  }

  function applyPanelPos() {
    if (!host || !panelPos || panelPosApplied) return;
    var left = Number(panelPos.left);
    var top = Number(panelPos.top);
    if (!isFinite(left) || !isFinite(top)) return;
    var pos = clampPanelPosition(left, top);
    host.style.left = pos.left + "px";
    host.style.top = pos.top + "px";
    host.style.right = "auto";
    host.style.bottom = "auto";
    panelPosApplied = true;
  }

  function savePanelPos(left, top) {
    panelPos = { left: Math.round(left), top: Math.round(top) };
    try {
      chrome.storage.local.set({ panelPos: panelPos }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
  }

  function loadPanelPos() {
    try {
      chrome.storage.local.get([PANEL_POS_KEY], function (items) {
        if (chrome.runtime.lastError || !items) return;
        var pos = items[PANEL_POS_KEY];
        if (!pos || typeof pos.left !== "number" || typeof pos.top !== "number") return;
        if (!isFinite(pos.left) || !isFinite(pos.top)) return;
        panelPos = pos;
        panelPosApplied = false;
        applyPanelPos();
      });
    } catch (e) {}
  }

  function onHeaderPointerDown(e) {
    if (!e || e.button !== 0 || !host) return;
    var target = e.target;
    if (target && target.closest && target.closest(".close")) return;
    e.preventDefault();
    var rect = host.getBoundingClientRect();
    dragState = {
      pointerId: e.pointerId,
      header: e.currentTarget,
      startX: e.clientX,
      startY: e.clientY,
      left: rect.left,
      top: rect.top,
      moved: false
    };
    // 首次拖动时从默认的 right/bottom 定位切换为 left/top 定位
    host.style.left = Math.round(rect.left) + "px";
    host.style.top = Math.round(rect.top) + "px";
    host.style.right = "auto";
    host.style.bottom = "auto";
    if (e.currentTarget && e.currentTarget.classList) {
      e.currentTarget.classList.add("dragging");
    }
    try {
      if (e.currentTarget && e.currentTarget.setPointerCapture) {
        e.currentTarget.setPointerCapture(e.pointerId);
      }
    } catch (err) {}
    window.addEventListener("pointermove", onHeaderPointerMove);
    window.addEventListener("pointerup", onHeaderPointerUp);
    window.addEventListener("pointercancel", onHeaderPointerUp);
  }

  function onHeaderPointerMove(e) {
    if (!dragState || !host || e.pointerId !== dragState.pointerId) return;
    var dx = e.clientX - dragState.startX;
    var dy = e.clientY - dragState.startY;
    if (Math.abs(dx) > 2 || Math.abs(dy) > 2) dragState.moved = true;
    var pos = clampPanelPosition(dragState.left + dx, dragState.top + dy);
    host.style.left = pos.left + "px";
    host.style.top = pos.top + "px";
    host.style.right = "auto";
    host.style.bottom = "auto";
    e.preventDefault();
  }

  function onHeaderPointerUp(e) {
    if (!dragState || e.pointerId !== dragState.pointerId) return;
    var state = dragState;
    dragState = null;
    window.removeEventListener("pointermove", onHeaderPointerMove);
    window.removeEventListener("pointerup", onHeaderPointerUp);
    window.removeEventListener("pointercancel", onHeaderPointerUp);
    if (state.header && state.header.classList) state.header.classList.remove("dragging");
    try {
      if (state.header && state.header.releasePointerCapture &&
          state.header.hasPointerCapture && state.header.hasPointerCapture(e.pointerId)) {
        state.header.releasePointerCapture(e.pointerId);
      }
    } catch (err) {}
    if (state.moved && host) {
      var rect = host.getBoundingClientRect();
      var pos = clampPanelPosition(rect.left, rect.top);
      host.style.left = pos.left + "px";
      host.style.top = pos.top + "px";
      savePanelPos(pos.left, pos.top);
    }
  }

  function createPanel() {
    if (!isTopFrame) return false;
    if (host && host.isConnected) return true;
    if (!document.documentElement) return false;
    var existing = document.getElementById("ldm-panel-host");
    if (existing && existing.shadowRoot) {
      host = existing;
      shadow = host.shadowRoot;
      listEl = shadow.querySelector(".list");
      toastEl = shadow.querySelector(".toast");
      panelPosApplied = false;
      return !!listEl;
    }

    host = document.createElement("div");
    host.id = "ldm-panel-host";
    host.style.position = "fixed";
    host.style.right = "16px";
    host.style.bottom = "16px";
    host.style.zIndex = "2147483647";
    host.style.display = "none";

    shadow = host.attachShadow({ mode: "open" });
    var style = document.createElement("style");
    style.textContent = PANEL_CSS;
    shadow.appendChild(style);

    var panel = document.createElement("div");
    panel.className = "panel";

    var header = document.createElement("div");
    header.className = "header";
    header.addEventListener("pointerdown", onHeaderPointerDown);

    var logo = document.createElement("span");
    logo.className = "logo";
    logo.innerHTML = LOGO_SVG;

    var title = document.createElement("span");
    title.className = "title";
    title.textContent = t("panelTitle", "LDM");

    var close = document.createElement("button");
    close.type = "button";
    close.className = "close";
    close.textContent = "×";
    close.title = t("panelClose", "Close");
    close.setAttribute("aria-label", t("panelClose", "Close"));
    close.addEventListener("click", onCloseClick);

    header.appendChild(logo);
    header.appendChild(title);
    header.appendChild(close);

    var toast = document.createElement("div");
    toast.className = "toast";

    var list = document.createElement("div");
    list.className = "list";

    panel.appendChild(header);
    panel.appendChild(toast);
    panel.appendChild(list);
    shadow.appendChild(panel);

    listEl = list;
    toastEl = toast;
    panelPosApplied = false;
    document.documentElement.appendChild(host);
    return true;
  }

  function shouldShow() {
    return isTopFrame && !!showPanel && !panelHidden && candidates.length > 0;
  }

  function render() {
    if (!isTopFrame) return;
    if (!shouldShow()) {
      if (host) host.style.display = "none";
      return;
    }
    if (!createPanel()) return;
    host.style.display = "block";
    applyPanelPos();
    var key = candidates.map(function (c) {
      return (c.url || "") + "\n" + (c.title || "") + "\n" +
        (c.size === undefined || c.size === null ? "" : c.size) + "\n" + (c.contentType || "");
    }).join("\n---\n");
    if (key === lastListKey) return;
    lastListKey = key;
    listEl.textContent = "";
    for (var i = 0; i < candidates.length; i++) {
      var cand = candidates[i];
      if (!cand || !cand.url) continue;
      var item = document.createElement("div");
      item.className = "item";
      item.setAttribute("data-url", cand.url);

      var name = document.createElement("div");
      name.className = "name";
      name.textContent = cand.title || urlFileName(cand.url);

      var meta = document.createElement("div");
      meta.className = "meta";

      var typeEl = document.createElement("span");
      typeEl.className = "type";
      typeEl.textContent = typeLabel(cand);
      meta.appendChild(typeEl);

      var sizeText = formatSize(cand.size);
      if (sizeText) {
        var sizeEl = document.createElement("span");
        sizeEl.className = "size";
        sizeEl.textContent = sizeText;
        meta.appendChild(sizeEl);
      }

      item.appendChild(name);
      item.appendChild(meta);
      item.addEventListener("click", (function (c, el) {
        return function () {
          onItemClick(c, el);
        };
      })(cand, item));
      listEl.appendChild(item);
    }
  }

  function showToast(ok) {
    if (!isTopFrame) return;
    if (!createPanel()) return;
    if (!toastEl) return;
    toastEl.textContent = ok
      ? t("panelSent", "Sent to LDM")
      : t("panelFailed", "LDM not connected");
    toastEl.className = "toast " + (ok ? "ok" : "fail");
    if (toastTimer) clearTimeout(toastTimer);
    toastTimer = setTimeout(function () {
      toastTimer = null;
      if (toastEl) {
        toastEl.className = "toast";
        toastEl.textContent = "";
      }
    }, 2000);
  }

  function onCloseClick() {
    panelHidden = true;
    render();
    try {
      chrome.runtime.sendMessage({ type: "setPanelHidden", hidden: true }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
  }

  function onItemClick(cand, item) {
    if (item) item.classList.add("sent");
    try {
      chrome.runtime.sendMessage({
        type: "downloadMedia",
        candidate: cand,
        pageUrl: location.href,
        pageTitle: document.title
      }, function (result) {
        if (chrome.runtime.lastError) {
          showToast(false);
          return;
        }
        if (result && result.ok === false) showToast(false);
      });
    } catch (e) {
      showToast(false);
    }
  }

  function applyPanelState(state) {
    if (!state) return;
    candidates = Array.isArray(state.candidates) ? state.candidates.slice() : [];
    if (typeof state.showPanel === "boolean") showPanel = state.showPanel;
    if (typeof state.panelHidden === "boolean") panelHidden = state.panelHidden;
    render();
  }

  function requestPanelState() {
    try {
      chrome.runtime.sendMessage({ type: "getPanelState" }, function (state) {
        if (chrome.runtime.lastError || !state) return;
        applyPanelState(state);
      });
    } catch (e) {}
  }

  function onRuntimeMessage(message) {
    if (!message || typeof message !== "object") return;
    if (message.type === "mediaCandidates") {
      applyPanelState(message);
      return;
    }
    if (message.type === "toast") {
      showToast(!!message.ok);
    }
  }

  try {
    chrome.runtime.onMessage.addListener(onRuntimeMessage);
  } catch (e) {}

  function init() {
    startObservers();
    if (isTopFrame) {
      requestPanelState();
      loadPanelPos();
    }
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init, { once: true });
    // document_start 时也立即尝试启动，避免等待 DOMContentLoaded 过久
    setTimeout(init, 0);
  } else {
    init();
  }
})();
