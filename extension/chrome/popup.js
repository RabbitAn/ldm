(function () {
  "use strict";

  function $(id) {
    return document.getElementById(id);
  }

  function t(key, substitutions) {
    try {
      var text = chrome.i18n.getMessage(key, substitutions);
      return text || key;
    } catch (e) {
      return key;
    }
  }

  function applyStaticText() {
    try {
      var lang = chrome.i18n.getUILanguage ? chrome.i18n.getUILanguage() : "en";
      document.documentElement.lang = lang && lang.toLowerCase().indexOf("zh") === 0 ? "zh-CN" : "en";
    } catch (e) {}
    document.title = t("extName");
    $("ext-name").textContent = t("extName");
    var manifest = chrome.runtime.getManifest ? chrome.runtime.getManifest() : null;
    $("version").textContent = "v" + (manifest && manifest.version ? manifest.version : "3.0.0");
    $("toggle-label").textContent = t("popupToggleIntercept");
    $("waiting-row").textContent = t("popupWaiting");
    $("hint").textContent = t("popupHint");
    $("status-text").textContent = t("popupDisconnected");
  }

  function formatMediaCount(count) {
    var text = t("popupMediaCount", [String(count)]);
    return text.replace(/\$COUNT\$/g, String(count));
  }

  function render(state) {
    var connected = !!(state && state.connected);
    var waiting = !!(state && state.waiting);
    var mediaCount = state && typeof state.mediaCount === "number" ? state.mediaCount : 0;
    var dot = $("status-dot");
    dot.classList.toggle("connected", connected);
    dot.classList.toggle("disconnected", !connected);
    $("status-text").textContent = connected ? t("popupConnected") : t("popupDisconnected");
    $("waiting-row").classList.toggle("hidden", !waiting);
    $("media-count").textContent = formatMediaCount(mediaCount);
    var barBtn = $("bar-toggle-btn");
    barToggleTabId = (state && typeof state.tabId === "number") ? state.tabId : null;
    var canToggleBar = !!(state && state.showPanel !== false && mediaCount > 0 && state.tabId !== null && state.tabId !== undefined);
    barBtn.classList.toggle("hidden", !canToggleBar);
    if (canToggleBar) {
      barBtn.textContent = state.panelHidden ? t("popupShowBar") : t("popupHideBar");
      barBtn.setAttribute("data-hidden", state.panelHidden ? "1" : "0");
    }
  }

  function refresh() {
    try {
      chrome.runtime.sendMessage({ type: "getState" }, function (state) {
        if (chrome.runtime.lastError || !state) {
          render({ connected: false, waiting: false, showPanel: true, mediaCount: 0 });
          return;
        }
        render(state);
      });
    } catch (e) {
      render({ connected: false, waiting: false, showPanel: true, mediaCount: 0 });
    }
  }

  var toggle = $("intercept-toggle");

  function loadSetting() {
    try {
      chrome.storage.sync.get({ interceptDownloads: true }, function (items) {
        if (chrome.runtime.lastError) return;
        toggle.checked = items.interceptDownloads !== false;
      });
    } catch (e) {}
  }

  toggle.addEventListener("change", function () {
    var value = !!toggle.checked;
    try {
      chrome.storage.sync.set({ interceptDownloads: value }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
    try {
      chrome.runtime.sendMessage({ type: "setIntercept", value: value }, function () {
        void chrome.runtime.lastError;
      });
    } catch (e) {}
  });

  chrome.runtime.onMessage.addListener(function (message) {
    if (message && message.type === "state") refresh();
  });

  var barToggleTabId = null;
  var barToggleBtn = $("bar-toggle-btn");
  barToggleBtn.addEventListener("click", function () {
    var currentlyHidden = barToggleBtn.getAttribute("data-hidden") === "1";
    try {
      chrome.runtime.sendMessage({ type: "setPanelHidden", hidden: !currentlyHidden, tabId: barToggleTabId }, function () {
        void chrome.runtime.lastError;
        if (currentlyHidden) {
          window.close();
        } else {
          refresh();
        }
      });
    } catch (e) {}
  });

  applyStaticText();
  render({ connected: false, waiting: false, showPanel: true, mediaCount: 0 });
  loadSetting();
  refresh();
  var timer = setInterval(refresh, 500);
  window.addEventListener("unload", function () {
    clearInterval(timer);
  });
})();
