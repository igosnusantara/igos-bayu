const hostName = "com.bayu.ChromeTabBadge";
let nativePort = null;
let updateTimer = 0;
let queryGeneration = 0;

function connectHost() {
  if (nativePort) return nativePort;
  try {
    nativePort = chrome.runtime.connectNative(hostName);
    const port = nativePort;
    port.onDisconnect.addListener(() => {
      // Reading lastError consumes Chrome's expected notification when the
      // optional native host is not installed or exits during shutdown.
      void chrome.runtime.lastError;
      if (nativePort === port) nativePort = null;
    });
  } catch (_) {
    nativePort = null;
  }
  return nativePort;
}

function updateCount() {
  const generation = ++queryGeneration;
  chrome.tabs.query({}, tabs => {
    if (generation !== queryGeneration) return;
    const port = connectHost();
    if (port) {
      try {
        port.postMessage({count: tabs.length});
      } catch (_) {
        if (nativePort === port) nativePort = null;
      }
    }
  });
}

function scheduleUpdate() {
  if (updateTimer) clearTimeout(updateTimer);
  updateTimer = setTimeout(() => {
    updateTimer = 0;
    updateCount();
  }, 40);
}

chrome.tabs.onCreated.addListener(scheduleUpdate);
chrome.tabs.onRemoved.addListener(scheduleUpdate);
chrome.tabs.onMoved.addListener(scheduleUpdate);
chrome.tabs.onAttached.addListener(scheduleUpdate);
chrome.tabs.onDetached.addListener(scheduleUpdate);
chrome.tabs.onReplaced.addListener(scheduleUpdate);
chrome.windows.onCreated.addListener(scheduleUpdate);
chrome.windows.onRemoved.addListener(scheduleUpdate);
chrome.runtime.onStartup.addListener(scheduleUpdate);
chrome.runtime.onInstalled.addListener(scheduleUpdate);

connectHost();
scheduleUpdate();
