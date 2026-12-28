// LDM Chrome 扩展内容脚本：媒体候选嗅探与视频左上角「主按钮 + 下拉」紧凑浮条（Shadow DOM 隔离）。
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
    ".mov",
    ".aac",
    ".ogg",
    ".wav"
  ];

  // 配色与官网一致：深墨蓝底 + 品牌薄荷绿强调。
  var PANEL_CSS = [
    ":host { position: absolute; left: 0; top: 0; z-index: 2147483647; }",
    "* { box-sizing: border-box; }",
    ".root {",
    "  position: relative;",
    "  color: #E6E8EA;",
    "  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, sans-serif;",
    "  font-size: 12px;",
    "  line-height: 1.35;",
    "  user-select: none;",
    "  -webkit-user-select: none;",
    "}",
    ".bar {",
    "  display: inline-flex;",
    "  align-items: stretch;",
    "  height: 34px;",
    "  border-radius: 999px;",
    "  background: rgba(13, 22, 30, 0.94);",
    "  border: 1px solid rgba(62, 198, 168, 0.34);",
    "  box-shadow: 0 6px 22px rgba(0, 0, 0, 0.26), 0 1px 3px rgba(0, 0, 0, 0.2);",
    "  backdrop-filter: blur(8px);",
    "  -webkit-backdrop-filter: blur(8px);",
    "  overflow: hidden;",
    "}",
    ".dl-btn {",
    "  appearance: none;",
    "  display: inline-flex;",
    "  align-items: center;",
    "  gap: 7px;",
    "  height: 100%;",
    "  margin: 0;",
    "  padding: 0 5px 0 12px;",
    "  border: 0;",
    "  background: transparent;",
    "  color: #F4F1EA;",
    "  font: inherit;",
    "  font-size: 12.5px;",
    "  font-weight: 600;",
    "  line-height: 1;",
    "  cursor: pointer;",
    "  transition: background .15s ease;",
    "}",
    ".dl-btn:hover { background: rgba(62, 198, 168, 0.14); }",
    ".dl-btn:active { background: rgba(62, 198, 168, 0.22); }",
    ".logo { display: inline-flex; width: 19px; height: 19px; color: #F4F1EA; flex: 0 0 auto; }",
    ".logo svg { width: 19px; height: 19px; display: block; }",
    ".dl-text { white-space: nowrap; color: #F4F1EA; }",
    ".count {",
    "  display: inline-flex;",
    "  align-items: center;",
    "  justify-content: center;",
    "  min-width: 18px;",
    "  height: 17px;",
    "  padding: 0 5px;",
    "  border-radius: 999px;",
    "  background: #3EC6A8;",
    "  color: #06231B;",
    "  font-size: 11px;",
    "  font-weight: 700;",
    "  font-variant-numeric: tabular-nums;",
    "  margin-left: 1px;",
    "}",
    ".caret-btn {",
    "  appearance: none;",
    "  width: 31px;",
    "  height: 100%;",
    "  margin: 0;",
    "  padding: 0;",
    "  border: 0;",
    "  border-left: 1px solid rgba(255, 255, 255, 0.09);",
    "  background: transparent;",
    "  color: rgba(244, 241, 234, 0.78);",
    "  display: inline-flex;",
    "  align-items: center;",
    "  justify-content: center;",
    "  cursor: pointer;",
    "  transition: background .15s ease, color .15s ease;",
    "}",
    ".caret-btn:hover { background: rgba(62, 198, 168, 0.14); color: #3EC6A8; }",
    ".caret-btn.open { background: rgba(62, 198, 168, 0.16); color: #3EC6A8; }",
    ".chev { width: 13px; height: 13px; display: block; transition: transform .18s ease; }",
    ".caret-btn.open .chev { transform: rotate(180deg); }",
    ".menu {",
    "  position: absolute;",
    "  left: 0;",
    "  top: calc(100% + 8px);",
    "  width: 264px;",
    "  max-height: 252px;",
    "  display: none;",
    "  flex-direction: column;",
    "  background: rgba(13, 22, 30, 0.97);",
    "  color: #E6E8EA;",
    "  border-radius: 12px;",
    "  border: 1px solid rgba(62, 198, 168, 0.28);",
    "  box-shadow: 0 12px 30px rgba(0, 0, 0, 0.36);",
    "  backdrop-filter: blur(10px);",
    "  -webkit-backdrop-filter: blur(10px);",
    "  overflow: hidden;",
    "  z-index: 2;",
    "}",
    ".menu.open { display: flex; }",
    ".menu.above { bottom: calc(100% + 8px); top: auto; }",
    ".menu-head {",
    "  display: flex;",
    "  align-items: center;",
    "  justify-content: space-between;",
    "  gap: 8px;",
    "  padding: 7px 8px 7px 12px;",
    "  border-bottom: 1px solid rgba(255, 255, 255, 0.07);",
    "  flex: 0 0 auto;",
    "}",
    ".menu-title { font-size: 12px; font-weight: 600; color: rgba(230, 232, 234, 0.88); white-space: nowrap; }",
    ".close {",
    "  appearance: none;",
    "  width: 22px;",
    "  height: 22px;",
    "  margin: 0;",
    "  padding: 0;",
    "  border: 0;",
    "  border-radius: 6px;",
    "  background: transparent;",
    "  color: #9AA0A6;",
    "  font-size: 15px;",
    "  line-height: 1;",
    "  cursor: pointer;",
    "  display: inline-flex;",
    "  align-items: center;",
    "  justify-content: center;",
    "}",
    ".close:hover { color: #F4F1EA; background: rgba(255, 255, 255, 0.09); }",
    ".list {",
    "  overflow-y: auto;",
    "  max-height: 206px;",
    "  padding: 6px;",
    "  display: flex;",
    "  flex-direction: column;",
    "  gap: 4px;",
    "  scrollbar-width: thin;",
    "  scrollbar-color: rgba(255,255,255,0.18) transparent;",
    "}",
    ".item {",
    "  display: flex;",
    "  flex-direction: column;",
    "  gap: 3px;",
    "  padding: 7px 9px;",
    "  border-radius: 8px;",
    "  background: rgba(255, 255, 255, 0.04);",
    "  border: 1px solid transparent;",
    "  cursor: pointer;",
    "  transition: background .12s ease, border-color .12s ease;",
    "}",
    ".item:hover { background: rgba(62, 198, 168, 0.13); border-color: rgba(62, 198, 168, 0.38); }",
    ".item.sent { border-color: rgba(62, 198, 168, 0.65); }",
    ".item .name {",
    "  font-size: 12px;",
    "  font-weight: 500;",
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
    "  gap: 7px;",
    "}",
    ".item .type { color: #3EC6A8; font-weight: 600; }",
    ".toast {",
    "  position: absolute;",
    "  left: 0;",
    "  top: calc(100% + 8px);",
    "  z-index: 3;",
    "  display: none;",
    "  white-space: nowrap;",
    "  padding: 6px 11px;",
    "  border-radius: 999px;",
    "  font-size: 12px;",
    "  line-height: 1.25;",
    "  box-shadow: 0 6px 18px rgba(0, 0, 0, 0.3);",
    "  pointer-events: none;",
    "}",
    ".toast.above { bottom: calc(100% + 8px); top: auto; }",
    ".toast.ok { display: block; background: #122B26; color: #5FE0C2; border: 1px solid rgba(62, 198, 168, 0.45); }",
    ".toast.fail { display: block; background: #2C1618; color: #FF9D9D; border: 1px solid rgba(217, 48, 37, 0.45); }"
  ].join("\n");

  // 品牌标识：LDM 字母标识，与图标一致
  var LOGO_SVG =
    '<svg viewBox="0 0 24 24" fill="none" aria-hidden="true" data-logo="ldm">' +
    '<g stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">' +
    '<path d="M4.5 7.1 V16.1 H7.9"/>' +
    '<path d="M9.75 7.1 H11.6 C13.5 7.1 14.6 8.6 14.6 11.6 C14.6 14.6 13.5 16.1 11.6 16.1 H9.75 Z"/>' +
    '</g>' +
    '<path d="M16.5 16.1 V7.5 L18.75 12 L21 7.5 V16.1" stroke="#3EC6A8" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>' +
    "</svg>";

  var CHEV_SVG =
    '<svg class="chev" viewBox="0 0 16 16" fill="none" aria-hidden="true">' +
    '<path d="M4 6l4 4 4-4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>' +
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
  var menuOpen = false;
  var preferredUrl = "";

  var host = null;
  var shadow = null;
  var dlBtnEl = null;
  var dlTextEl = null;
  var countEl = null;
  var caretBtnEl = null;
  var menuEl = null;
  var menuTitleEl = null;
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
        var entry = entries[i] || {};
        var name = entry.name;
        if (!isInterceptable(name)) continue;
        if (!hasMediaExtension(name)) continue;
        var bodySize = Number(entry.encodedBodySize) || Number(entry.transferSize) || 0;
        queueReport(name, {
          url: name,
          title: urlFileName(name),
          contentType: "",
          size: bodySize > 0 ? bodySize : undefined,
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

  function isHlsCandidate(c) {
    var path = urlPathname(c.url || "");
    var ct = (c.contentType || "").toLowerCase();
    return (path.length >= 5 && path.slice(-5) === ".m3u8") || ct.indexOf("mpegurl") >= 0;
  }

  function typeLabel(candidate) {
    var path = urlPathname(candidate.url || "");
    var ct = (candidate.contentType || "").toLowerCase();
    if (isHlsCandidate(candidate)) return t("panelTypeHls", "HLS");
    if (ct.indexOf("video/") === 0) return t("panelTypeVideo", "Video");
    if (ct.indexOf("audio/") === 0) return t("panelTypeAudio", "Audio");
    if (/\.(mp4|webm|mkv|mov|flv)$/.test(path)) return t("panelTypeVideo", "Video");
    if (/\.(mp3|m4a|aac|ogg|wav)$/.test(path)) return t("panelTypeAudio", "Audio");
    return t("panelTypeMedia", "Media");
  }

  // 排序：HLS 清单优先，其次视频，再音频；同类优先已知体积更大的完整资源。
  function rankScore(c) {
    if (isHlsCandidate(c)) return 3;
    var ct = (c.contentType || "").toLowerCase();
    var path = urlPathname(c.url || "");
    if (ct.indexOf("video/") === 0 || /\.(mp4|webm|mkv|mov|flv)$/.test(path)) return 2;
    return 1;
  }

  function sortedCandidates() {
    return candidates.map(function (c, idx) {
      return { c: c, idx: idx };
    }).sort(function (a, b) {
      var ra = rankScore(a.c), rb = rankScore(b.c);
      if (ra !== rb) return rb - ra;
      var sa = Number(a.c.size) || 0, sb = Number(b.c.size) || 0;
      if (sa !== sb && (sa > 0 || sb > 0)) return sb - sa;
      return a.idx - b.idx;
    }).map(function (x) { return x.c; });
  }

  function primaryCandidate() {
    if (!candidates.length) return null;
    if (preferredUrl) {
      for (var i = 0; i < candidates.length; i++) {
        if (candidates[i] && candidates[i].url === preferredUrl) return candidates[i];
      }
    }
    var sorted = sortedCandidates();
    return sorted[0] || null;
  }

  function shouldShow() {
    return isTopFrame && !!showPanel && !panelHidden && candidates.length > 0;
  }

  function createPanel() {
    if (!isTopFrame) return false;
    if (host && host.isConnected && listEl) return true;
    if (!document.documentElement) return false;

    var existing = document.getElementById("ldm-panel-host");
    if (existing) existing.remove();

    host = document.createElement("div");
    host.id = "ldm-panel-host";
    host.style.position = "absolute";
    host.style.left = "0px";
    host.style.top = "0px";
    host.style.right = "auto";
    host.style.zIndex = "2147483647";
    host.style.display = "none";

    shadow = host.attachShadow({ mode: "open" });
    var style = document.createElement("style");
    style.textContent = PANEL_CSS;
    shadow.appendChild(style);

    var root = document.createElement("div");
    root.className = "root";

    // 结果提示（小胶囊气泡，自动消失，不撑开浮条）
    var toast = document.createElement("div");
    toast.className = "toast";
    toast.setAttribute("role", "status");

    // 下拉资源选择面板（默认收起）
    var menu = document.createElement("div");
    menu.className = "menu";

    var menuHead = document.createElement("div");
    menuHead.className = "menu-head";

    var menuTitle = document.createElement("span");
    menuTitle.className = "menu-title";
    menuTitle.textContent = t("panelSelect", "选择资源下载");

    var close = document.createElement("button");
    close.type = "button";
    close.className = "close";
    close.textContent = "×";
    close.title = t("panelClose", "Close");
    close.setAttribute("aria-label", t("panelClose", "Close"));
    close.addEventListener("click", function (e) {
      e.stopPropagation();
      onCloseClick();
    });

    menuHead.appendChild(menuTitle);
    menuHead.appendChild(close);

    var list = document.createElement("div");
    list.className = "list";
    menu.appendChild(menuHead);
    menu.appendChild(list);

    // 常驻胶囊条：主下载按钮 + 下拉切换按钮
    var bar = document.createElement("div");
    bar.className = "bar";

    var dlBtn = document.createElement("button");
    dlBtn.type = "button";
    dlBtn.className = "dl-btn";

    var logo = document.createElement("span");
    logo.className = "logo";
    logo.innerHTML = LOGO_SVG;

    var dlText = document.createElement("span");
    dlText.className = "dl-text";
    dlText.textContent = t("panelDownload", "下载");

    var count = document.createElement("span");
    count.className = "count";

    dlBtn.appendChild(logo);
    dlBtn.appendChild(dlText);
    dlBtn.appendChild(count);
    dlBtn.addEventListener("click", function (e) {
      e.stopPropagation();
      closeMenu();
      var target = primaryCandidate();
      if (target) onItemClick(target, null);
    });

    var caretBtn = document.createElement("button");
    caretBtn.type = "button";
    caretBtn.className = "caret-btn";
    caretBtn.innerHTML = CHEV_SVG;
    caretBtn.title = t("panelSelect", "选择资源下载");
    caretBtn.setAttribute("aria-label", t("panelSelect", "选择资源下载"));
    caretBtn.setAttribute("aria-expanded", "false");
    caretBtn.addEventListener("click", function (e) {
      e.stopPropagation();
      toggleMenu();
    });

    bar.appendChild(dlBtn);
    bar.appendChild(caretBtn);

    root.appendChild(toast);
    root.appendChild(menu);
    root.appendChild(bar);
    shadow.appendChild(root);

    dlBtnEl = dlBtn;
    dlTextEl = dlText;
    countEl = count;
    caretBtnEl = caretBtn;
    menuEl = menu;
    menuTitleEl = menuTitle;
    listEl = list;
    toastEl = toast;
    lastListKey = "";

    document.documentElement.appendChild(host);
    return true;
  }

  // 查找文档内所有可见 <video>（含开放的 Shadow DOM 内部）
  var cachedLocalVideos = [];
  var lastVideoCollectAt = 0;

  function collectVideosInRoot(root, out, depth) {
    if (!root || !root.querySelectorAll || depth > 8) return;
    try {
      var vs = root.querySelectorAll("video");
      for (var i = 0; i < vs.length; i++) out.push(vs[i]);
      var all = root.querySelectorAll("*");
      for (var j = 0; j < all.length; j++) {
        if (all[j].shadowRoot) collectVideosInRoot(all[j].shadowRoot, out, depth + 1);
      }
    } catch (e) {}
  }

  function refreshLocalVideos(force) {
    var now = Date.now();
    if (!force && now - lastVideoCollectAt < 1000) return;
    lastVideoCollectAt = now;
    var found = [];
    collectVideosInRoot(document, found, 0);
    var visible = [];
    for (var i = 0; i < found.length; i++) {
      if (isVisibleVideo(found[i])) visible.push(found[i]);
    }
    cachedLocalVideos = visible;
  }

  // 判断是否为有效视频元素（布局尺寸与 CSS 可见性即可，不要求当前在视口内，保证滚动时锚点不丢失）
  function isVisibleVideo(v) {
    if (!v || !v.isConnected || !v.getBoundingClientRect) return false;
    var r = v.getBoundingClientRect();
    if (r.width < 120 || r.height < 68) return false;
    try {
      var st = window.getComputedStyle(v);
      if (st && (st.display === "none" || st.visibility === "hidden")) return false;
    } catch (e) {}
    return true;
  }

  function neatStripHashLocal(u) {
    var str = String(u || "");
    var idx = str.indexOf("#");
    return idx >= 0 ? str.slice(0, idx) : str;
  }

  function bestLocalVideoInfo() {
    refreshLocalVideos(false);
    var vw = window.innerWidth || 0;
    var vh = window.innerHeight || 0;
    var best = null;
    var bestArea = 0;
    for (var i = 0; i < cachedLocalVideos.length; i++) {
      var v = cachedLocalVideos[i];
      if (!isVisibleVideo(v)) continue;
      var r = v.getBoundingClientRect();
      var visW = Math.min(r.right, vw) - Math.max(r.left, 0);
      var visH = Math.min(r.bottom, vh) - Math.max(r.top, 0);
      var area = Math.max(0, visW) * Math.max(0, visH) + r.width * r.height * 0.001;
      if (area > bestArea) {
        bestArea = area;
        var src = "";
        try { src = v.currentSrc || v.src || ""; } catch (e) {}
        best = { left: r.left, top: r.top, width: r.width, height: r.height, src: src, area: area };
      }
    }
    return best;
  }

  // 跨 iframe 视频坐标上报：子框架无法直接拿到跨域 frameElement，
  // 通过 window.parent.postMessage 逐级换算 iframe 偏移并转发，最终在顶层汇总。
  var remoteVideoEntries = []; // { key: iframeEl, relLeft, relTop, width, height, src, ts }

  function postLocalVideoToParent() {
    if (!isTopFrame && window.parent && window.parent !== window) {
      var info = bestLocalVideoInfo();
      if (info) {
        try {
          window.parent.postMessage({
            __ldmVideoAnchor: 1,
            rect: { left: info.left, top: info.top, width: info.width, height: info.height },
            src: info.src
          }, "*");
        } catch (e) {}
      }
    }
  }

  function broadcastVideoQuery() {
    try {
      var fs = document.querySelectorAll("iframe, frame");
      for (var i = 0; i < fs.length; i++) {
        if (fs[i].contentWindow) {
          try { fs[i].contentWindow.postMessage({ __ldmVideoQuery: 1 }, "*"); } catch (err) {}
        }
      }
    } catch (e) {}
  }

  function onFrameVideoMessage(e) {
    var d = e && e.data;
    if (!d || typeof d !== "object") return;
    if (d.__ldmVideoQuery === 1) {
      if (window.parent && e.source === window.parent) {
        postLocalVideoToParent();
        broadcastVideoQuery();
      }
      return;
    }
    if (d.__ldmVideoAnchor !== 1 || !d.rect) return;
    var rc = d.rect;
    if (typeof rc.left !== "number" || typeof rc.top !== "number" ||
        typeof rc.width !== "number" || typeof rc.height !== "number") return;
    if (!isFinite(rc.left) || !isFinite(rc.top) || !isFinite(rc.width) || !isFinite(rc.height)) return;

    var frames = document.querySelectorAll("iframe, frame");
    var owner = null;
    for (var i = 0; i < frames.length; i++) {
      try {
        if (frames[i].contentWindow === e.source) { owner = frames[i]; break; }
      } catch (err) {}
    }
    if (!owner) return;
    var fr = owner.getBoundingClientRect();
    if (fr.width < 10 || fr.height < 10) return;
    try {
      var st = window.getComputedStyle(owner);
      if (st && (st.display === "none" || st.visibility === "hidden")) return;
    } catch (err2) {}

    var left = fr.left + (owner.clientLeft || 0) + rc.left;
    var top = fr.top + (owner.clientTop || 0) + rc.top;

    // 继续向上一层父框架转发（跨域嵌套 iframe 也适用）
    if (!isTopFrame && window.parent && window.parent !== window) {
      try {
        window.parent.postMessage({
          __ldmVideoAnchor: 1,
          rect: { left: left, top: top, width: rc.width, height: rc.height },
          src: d.src || ""
        }, "*");
      } catch (err3) {}
      return;
    }

    // 顶层：只存视频相对该 iframe 内容区的偏移，位置在每帧用 iframe 实时矩形换算
    var now = Date.now();
    var relLeft = left - (fr.left + (owner.clientLeft || 0));
    var relTop = top - (fr.top + (owner.clientTop || 0));
    var found = false;
    for (var k = 0; k < remoteVideoEntries.length; k++) {
      if (remoteVideoEntries[k].key === owner) {
        remoteVideoEntries[k] = { key: owner, relLeft: relLeft, relTop: relTop, width: rc.width, height: rc.height, src: d.src || "", ts: now };
        found = true;
        break;
      }
    }
    if (!found) remoteVideoEntries.push({ key: owner, relLeft: relLeft, relTop: relTop, width: rc.width, height: rc.height, src: d.src || "", ts: now });
    schedulePositionHost();
  }

  var anchorCandRef = null;
  var anchorTargetUrlCache = "";

  function getAnchorRectInTop() {
    var now = Date.now();
    if (candidates !== anchorCandRef) {
      anchorCandRef = candidates;
      var primary = primaryCandidate();
      anchorTargetUrlCache = (primary && primary.url) ? neatStripHashLocal(primary.url) : "";
    }
    var targetUrl = anchorTargetUrlCache;
    var vw = window.innerWidth || 0;
    var vh = window.innerHeight || 0;
    var best = null;
    var bestScore = 0;

    function consider(rect, src) {
      var visW = Math.min(rect.left + rect.width, vw) - Math.max(rect.left, 0);
      var visH = Math.min(rect.top + rect.height, vh) - Math.max(rect.top, 0);
      // 不拒绝滚出视口的视频：评分 = URL 匹配 > 视口内可见面积 > 元素自身面积；锚点全程锁定文档左上角不跳变
      var score = Math.max(0, visW) * Math.max(0, visH) + rect.width * rect.height * 0.01;
      if (targetUrl && src) {
        var clean = neatStripHashLocal(src);
        if (clean === targetUrl || src === targetUrl) score += 1e12;
      }
      if (score > bestScore) {
        bestScore = score;
        best = rect;
      }
    }

    for (var i = 0; i < cachedLocalVideos.length; i++) {
      var v = cachedLocalVideos[i];
      if (!v.isConnected) continue;
      var r = v.getBoundingClientRect();
      var src = "";
      try { src = v.currentSrc || v.src || ""; } catch (e) {}
      consider({ left: r.left, top: r.top, width: r.width, height: r.height }, src);
    }

    var kept = [];
    for (var j = 0; j < remoteVideoEntries.length; j++) {
      var ent = remoteVideoEntries[j];
      if (now - ent.ts > 5000 || !ent.key || !ent.key.isConnected) continue;
      var fr2 = ent.key.getBoundingClientRect();
      if (fr2.width < 10 || fr2.height < 10) continue;
      kept.push(ent);
      var liveLeft = fr2.left + (ent.key.clientLeft || 0) + ent.relLeft;
      var liveTop = fr2.top + (ent.key.clientTop || 0) + ent.relTop;
      consider({ left: liveLeft, top: liveTop, width: ent.width, height: ent.height }, ent.src);
    }
    remoteVideoEntries = kept;
    return best;
  }

  var absBaseDocLeft = null;
  var absBaseDocTop = null;
  var lastHostLeftStyle = null;
  var lastHostTopStyle = null;
  var lastHostPosMode = "";

  function measureAbsOrigin() {
    if (!host) return;
    var prevLeft = host.style.left;
    var prevTop = host.style.top;
    host.style.left = "0px";
    host.style.top = "0px";
    var r = host.getBoundingClientRect();
    absBaseDocLeft = r.left + (window.pageXOffset || 0);
    absBaseDocTop = r.top + (window.pageYOffset || 0);
    lastHostLeftStyle = null;
    lastHostTopStyle = null;
    host.style.left = prevLeft;
    host.style.top = prevTop;
  }

  function positionHost() {
    if (!host || host.style.display === "none") return;
    var vw = window.innerWidth || 800;
    var vh = window.innerHeight || 600;
    refreshLocalVideos(false);
    var r = getAnchorRectInTop();

    if (r) {
      // 视频锚定：用 position:absolute 放在文档坐标上，页面滚动时由浏览器合成器与视频一起移动，零 JS 跟随延迟
      var docX = r.left + (window.pageXOffset || 0) + 12;
      var docY = r.top + (window.pageYOffset || 0) + 12;
      if (lastHostPosMode !== "absolute" || absBaseDocLeft === null) {
        host.style.position = "absolute";
        lastHostPosMode = "absolute";
        measureAbsOrigin();
      }
      var styleLeft = Math.round((docX - absBaseDocLeft) * 10) / 10;
      var styleTop = Math.round((docY - absBaseDocTop) * 10) / 10;
      if (styleLeft !== lastHostLeftStyle || styleTop !== lastHostTopStyle) {
        lastHostLeftStyle = styleLeft;
        lastHostTopStyle = styleTop;
        host.style.left = styleLeft + "px";
        host.style.top = styleTop + "px";
      }
    } else {
      // 无可见视频（纯音频/接口嗅探）兜底：视口左上角固定胶囊
      var fx = 12;
      var fy = 12;
      fx = Math.max(8, Math.min(fx, vw - 140));
      fy = Math.max(8, Math.min(fy, vh - 44));
      if (lastHostPosMode !== "fixed") {
        host.style.position = "fixed";
        lastHostPosMode = "fixed";
        lastHostLeftStyle = null;
        lastHostTopStyle = null;
      }
      if (lastHostLeftStyle !== fx || lastHostTopStyle !== fy) {
        lastHostLeftStyle = fx;
        lastHostTopStyle = fy;
        host.style.left = fx + "px";
        host.style.top = fy + "px";
      }
    }
  }

  // 轻量布局巡检：跟随 CSS 动画、吸顶容器尺寸变化等（滚动本身由文档流天然同步）
  var layoutRafId = 0;
  function layoutWatchTick() {
    layoutRafId = 0;
    if (!isTopFrame || document.hidden || !host || host.style.display === "none") return;
    positionHost();
    layoutRafId = window.requestAnimationFrame(layoutWatchTick);
  }

  function startFollowLoop() {
    if (!isTopFrame || layoutRafId || document.hidden) return;
    if (!window.requestAnimationFrame) return;
    layoutRafId = window.requestAnimationFrame(layoutWatchTick);
  }

  var posRafPending = false;
  function schedulePositionHost() {
    if (posRafPending) return;
    posRafPending = true;
    var raf = window.requestAnimationFrame || function (cb) { return setTimeout(cb, 16); };
    raf(function () {
      posRafPending = false;
      positionHost();
    });
  }

  function positionMenu() {
    if (!host || !menuEl || !menuOpen) return;
    var rect = host.getBoundingClientRect();
    var estMenuHeight = Math.min(252, menuEl.offsetHeight || 200);
    var spaceAbove = rect.top;
    var spaceBelow = window.innerHeight - rect.bottom;
    // 浮条在视频左上角，下拉默认向下展开；下方空间不够才向上翻
    if (spaceBelow < estMenuHeight + 12 && spaceAbove > spaceBelow) {
      menuEl.classList.add("above");
    } else {
      menuEl.classList.remove("above");
    }
  }

  function clearToast() {
    if (toastTimer) { clearTimeout(toastTimer); toastTimer = null; }
    if (toastEl) { toastEl.className = "toast"; toastEl.textContent = ""; }
  }

  function openMenu() {
    if (!host || !menuEl) return;
    clearToast();
    menuOpen = true;
    menuEl.classList.add("open");
    caretBtnEl.classList.add("open");
    caretBtnEl.setAttribute("aria-expanded", "true");
    positionMenu();
    window.addEventListener("pointerdown", onOutsidePointerDown, true);
    window.addEventListener("keydown", onKeyDown, true);
    window.addEventListener("scroll", onMenuAutoCloseScroll, true);
  }

  function closeMenu() {
    if (!menuOpen) return;
    menuOpen = false;
    if (menuEl) menuEl.classList.remove("open");
    if (caretBtnEl) {
      caretBtnEl.classList.remove("open");
      caretBtnEl.setAttribute("aria-expanded", "false");
    }
    window.removeEventListener("pointerdown", onOutsidePointerDown, true);
    window.removeEventListener("keydown", onKeyDown, true);
    window.removeEventListener("scroll", onMenuAutoCloseScroll, true);
  }

  function toggleMenu() {
    if (menuOpen) closeMenu();
    else openMenu();
  }

  function onOutsidePointerDown(e) {
    if (!menuOpen || !host) return;
    var path = e && e.composedPath ? e.composedPath() : [];
    if (path.indexOf(host) !== -1) return;
    closeMenu();
  }

  function onKeyDown(e) {
    if (e && (e.key === "Escape" || e.keyCode === 27)) closeMenu();
  }

  function onWindowResize() {
    refreshLocalVideos(true);
    postLocalVideoToParent();
    if (isTopFrame) {
      absBaseDocLeft = null;
      lastHostPosMode = "";
      positionHost();
    }
  }

  var childReportRaf = 0;
  var lastChildScrollAt = 0;

  function onWindowScroll() {
    if (isTopFrame) { return; } // 文档流 absolute 定位随页面原生滚动，无需 JS 逐帧干预
    if (!window.requestAnimationFrame) { postLocalVideoToParent(); return; }
    lastChildScrollAt = performance.now();
    if (childReportRaf) return;
    function step() {
      refreshLocalVideos(false);
      postLocalVideoToParent();
      if (performance.now() - lastChildScrollAt < 260) childReportRaf = window.requestAnimationFrame(step);
      else childReportRaf = 0;
    }
    childReportRaf = window.requestAnimationFrame(step);
  }

  function onMenuAutoCloseScroll(e) {
    var path = e && e.composedPath ? e.composedPath() : [];
    if (host && path.indexOf(host) !== -1) return;
    if (menuOpen) closeMenu();
  }

  var anchorTrackStarted = false;
  function startAnchorTracking() {
    if (anchorTrackStarted) return;
    anchorTrackStarted = true;
    window.addEventListener("message", onFrameVideoMessage, false);
    document.addEventListener("visibilitychange", function () {
      if (!document.hidden && isTopFrame) { positionHost(); startFollowLoop(); }
    }, false);
    window.addEventListener("scroll", onWindowScroll, true);
    window.addEventListener("resize", onWindowResize, true);
    document.addEventListener("fullscreenchange", onAnyAnchorEvent, true);
    refreshLocalVideos(true);
    // 子框架定时向父框架汇报本地视频矩形；顶层兜底重算位置
    setInterval(function () {
      refreshLocalVideos(false);
      postLocalVideoToParent();
      if (isTopFrame) broadcastVideoQuery();
    }, 800);
  }

  function onAnyAnchorEvent() {
    if (isTopFrame) {
      absBaseDocLeft = null;
      lastHostPosMode = "";
      positionHost();
    }
  }

  function render() {
    if (!isTopFrame) return;
    if (!shouldShow()) {
      closeMenu();
      if (host) host.style.display = "none";
      return;
    }
    if (!createPanel()) return;
    host.style.display = "block";
    broadcastVideoQuery();
    positionHost();
    startFollowLoop();

    countEl.textContent = String(candidates.length);
    var target = primaryCandidate();
    var label = t("panelDownload", "下载");
    dlTextEl.textContent = label;
    if (target) {
      dlBtnEl.title = label + " · " + (target.title || urlFileName(target.url));
    }
    menuTitleEl.textContent = t("panelSelect", "选择资源下载");

    var sorted = sortedCandidates();
    var key = sorted.map(function (c) {
      return (c.url || "") + "\n" + (c.title || "") + "\n" +
        (c.size === undefined || c.size === null ? "" : c.size) + "\n" + (c.contentType || "");
    }).join("\n---\n") + "\nSEL:" + (target ? target.url : "");

    if (key !== lastListKey) {
      lastListKey = key;
      listEl.textContent = "";
      for (var i = 0; i < sorted.length; i++) {
        (function (cand) {
          if (!cand || !cand.url) return;
          var item = document.createElement("div");
          item.className = "item" + (target && cand.url === target.url ? " sent" : "");
          item.setAttribute("data-url", cand.url);
          item.title = cand.url;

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
          item.addEventListener("click", function () {
            onItemClick(cand, item);
          });
          listEl.appendChild(item);
        })(sorted[i]);
      }
    }
    if (menuOpen) positionMenu();
  }

  function showToast(ok) {
    if (!isTopFrame) return;
    if (menuOpen) closeMenu();
    if (!createPanel()) return;
    if (!toastEl) return;
    toastEl.textContent = ok
      ? t("panelSent", "Sent to LDM")
      : t("panelFailed", "LDM not connected");
    toastEl.className = "toast " + (ok ? "ok" : "fail");
    var hrect = host ? host.getBoundingClientRect() : { bottom: 0, top: 0 };
    if (hrect.bottom + 48 > window.innerHeight && hrect.top > 56) toastEl.classList.add("above");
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
    closeMenu();
    render();
    try {
      chrome.runtime.sendMessage({ type: "setPanelHidden", hidden: true }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
  }

  function onItemClick(cand, item) {
    preferredUrl = cand.url;
    if (item && item.classList) item.classList.add("sent");
    closeMenu();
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
    if (panelHidden || candidates.length === 0) closeMenu();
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
    startAnchorTracking();
    if (isTopFrame) {
      requestPanelState();
      setTimeout(postLocalVideoToParent, 1200);
    }
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init, { once: true });
    setTimeout(init, 0);
  } else {
    init();
  }
})();
