/* Native Chromium WebUI request bridge. */
(() => {
  'use strict';
  if (location.protocol !== 'chrome:' || location.host !== 'webui-browser' ||
      window.top !== window || typeof globalThis.chrome?.send !== 'function') return;
  let sequence = 0;
  const pending = new Map();
  const stateListeners = new Set();
  window.aruniChromiumOnState = callback => {
    stateListeners.add(callback);
    return () => stateListeners.delete(callback);
  };
  window.aruniChromiumState = state => {
    for (const callback of stateListeners) callback(state);
    window.__aruniEmit?.('state', state);
  };
  window.aruniChromiumReply = (id, success, result) => {
    const item = pending.get(id);
    if (!item) return;
    pending.delete(id);
    clearTimeout(item.timeout);
    if (success) item.onSuccess?.(JSON.stringify(result));
    else item.onFailure?.(501, String(result));
  };
  window.aruniQuery = ({request, persistent, onSuccess, onFailure}) => {
    // Existing Aruni scripts use this request signature.
    if (persistent) { onFailure?.(400, 'Persistent requests are not supported'); return; }
    let data;
    try { data = JSON.parse(request); }
    catch { onFailure?.(400, 'Malformed request'); return; }
    if (!data || typeof data.action !== 'string') {
      onFailure?.(400, 'Missing action'); return;
    }
    const id = String(++sequence);
    const usesFilePicker = data.action === 'settings.chooseFolder' ||
        data.action === 'browser.downloads.chooseFolder' || data.action === 'browser.bookmarks.export' ||
        data.action === 'browser.import.file' || data.action === 'browser.import.portable';
    const waitsForAuthentication = data.action === 'browser.passwords.reveal' ||
        data.action === 'browser.passwords.copy';
    const waitsForMenuSelection = data.action === 'browser.menu.show';
    const waitsForImport = data.action === 'browser.import.run';
    let timeoutMs = ['browser.translate.model', 'browser.adblock.update'].includes(data.action) ? 125000 : 15000;
    if (data.action === 'browser.settings.service') {
      // Include the release lookup and final file verification in the budget.
      if (data.payload === 'download') timeoutMs = 20 * 60 * 1000;
      if (data.payload === 'check' || data.payload === 'install') timeoutMs = 60 * 1000;
    }
    const timeout = usesFilePicker || waitsForAuthentication || waitsForImport || waitsForMenuSelection ? null : setTimeout(() => {
      pending.delete(id);
      onFailure?.(408, 'Native Chromium request timed out');
    }, timeoutMs);
    pending.set(id, {onSuccess, onFailure, timeout});
    try { chrome.send('aruni.request', [id, data.action, data.payload ?? null]); }
    catch (error) { window.aruniChromiumReply(id, false, error.message); }
  };
  addEventListener('pagehide', () => {
    for (const item of pending.values()) clearTimeout(item.timeout);
    pending.clear();
    stateListeners.clear();
  }, {once: true});
})();
