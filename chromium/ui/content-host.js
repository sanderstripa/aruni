// Chromium's own Webium content-region keeps each tab's native surface attached.
// Webium modules read loadTimeData at construction time.
import '/strings.m.js';
import {ContentRegionElement} from '/content_region.js';
import {browserProxyFactory} from '/browser.mojom-webui.js';
import {TrackedElementManager} from 'chrome://resources/js/tracked_element/tracked_element_manager.js';

const region = new ContentRegionElement();
region.id = 'aruniChromiumContent';
document.body.append(region);
const attached = new Set();
const update = state => {
  region.inert = Boolean(state.overviewVisible || state.readerActive || state.onboardingActive);
  const live = new Set(state.tabs.map(tab => tab.guestTabId));
  for (const id of attached) {
    if (!live.has(id)) { region.removeTab(id); attached.delete(id); }
  }
  for (const tab of state.tabs) {
    if (!attached.has(tab.guestTabId)) {
      region.createWebView(tab.guestTabId, tab.active);
      attached.add(tab.guestTabId);
    } else if (tab.active && region.activeWebview?.tabId !== tab.guestTabId) {
      region.activateTab(tab.guestTabId);
    }
  }
};
window.aruniChromiumOnState(update);
window.browserShell.getState().then(update).catch(console.error);

const callback = browserProxyFactory.getInstance().callbackRouter;
callback.setFocusToLocationBar.addListener(() => window.__aruniEmit?.('focusAddress', true));
document.addEventListener('keydown', event => {
  if (!event.defaultPrevented && event.ctrlKey && !event.altKey &&
      !event.shiftKey && event.key.toLowerCase() === 'f') {
    event.preventDefault();
    window.__aruniEmit?.('requestFind');
  }
});
let fullscreenRevision = 0;
callback.onFullscreenModeChanged.addListener(fullscreen => {
  const revision = ++fullscreenRevision;
  document.body.dataset.fullscreen = String(fullscreen);
  window.browserShell.getState().then(state => {
    if (revision === fullscreenRevision) window.aruniChromiumState(state);
  }).catch(console.error);
});
// Native Chromium permission and menu anchors must track original Aruni controls.
const tracker = TrackedElementManager.getInstance();
for (const [selector, name] of [
  ['#classicPageMenu', 'kLocationIconElementId'],
  ['#backButton', 'kToolbarBackButtonElementId'],
  ['#aruniChromiumContent', 'kContentsContainerViewElementId'],
]) {
  const element = document.querySelector(selector);
  if (element) tracker.startTracking(element, name);
}
for (const host of document.querySelectorAll('[data-extension-toolbar]')) {
  const track = button => {
    if (button.dataset.extensionId) {
      tracker.startTracking(button, 'kToolbarActionViewElementId', {
        secondaryId: `ext:${button.dataset.extensionId}`,
      });
    }
  };
  for (const button of host.children) track(button);
  new MutationObserver(records => {
    for (const record of records) {
      for (const button of record.removedNodes) {
        if (button instanceof HTMLElement) tracker.stopTracking(button);
      }
      for (const button of record.addedNodes) {
        if (button instanceof HTMLElement) track(button);
      }
    }
  }).observe(host, {childList: true});
}
