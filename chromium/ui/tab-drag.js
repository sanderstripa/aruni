import {DropTargetReceiver, DropTargetRegistrationRemote, TabDragService} from '/tab_drag_api.mojom-webui.js';

const service = TabDragService.getRemote();
const selector = '[data-tab-id],[data-active-tab]';
const tabId = element => Number(element.dataset.tabId ?? element.dataset.activeTab);
const classic = document.querySelector('.classic-toolbar .tabs-zone');
const compact = document.querySelector('#compactTabFlow');
const classicAddress = document.querySelector('#classicAddressForm');
function band() {
  const {layout, adaptiveExpanded} = document.body.dataset;
  if (layout === 'compact') return compact;
  return layout === 'adaptive' && adaptiveExpanded === 'false' ? classicAddress : classic;
}
let tabs = new Map();
let press;
let suppressClick = false;
let drag;
let registration;
let frame;
let lastBounds;

function clearPreview() {
  if (!drag) return;
  for (const tab of drag.styled) {
    tab.style.translate = '';
    tab.classList.remove('tab-reordering', 'tab-reorder-peer');
  }
  drag.styled.clear();
}

function endPreview() {
  clearPreview();
  drag = undefined;
}

function slotAt(x) {
  const source = tabs.get(drag.id);
  const node = [...band().querySelectorAll(selector)].find(tab => tabId(tab) === drag.id);
  if (!source || !node || !node.getClientRects().length) return;

  const peers = [...node.parentElement.children].filter(tab =>
    tab.matches(selector) && tab.getClientRects().length &&
    tabs.get(tabId(tab))?.pinned === source.pinned);
  const slots = peers.map(tab => {
    const rect = tab.getBoundingClientRect();
    const translation = parseFloat(getComputedStyle(tab).translate) || 0;
    return {tab, left: rect.left - translation, width: rect.width};
  });
  const from = peers.indexOf(node);
  const center = x + slots[from].width * (0.5 - drag.ratio);
  let to = from;
  while (to > 0 && center < slots[to - 1].left + slots[to - 1].width / 2) --to;
  while (to + 1 < slots.length &&
         center > slots[to + 1].left + slots[to + 1].width / 2) ++to;
  return {slots, from, to, center};
}

function paintPreview() {
  if (!drag) return;
  const position = slotAt(drag.x);
  clearPreview();
  if (!position) return;
  const {slots, from, to, center} = position;
  const origin = slots[from];
  const bounds = band().getBoundingClientRect();
  const left = Math.max(bounds.left, Math.min(center - origin.width / 2,
                                              bounds.right - origin.width));
  slots.forEach(({tab}, index) => {
    let shift = 0;
    if (index === from) shift = left - origin.left;
    else if (index > from && index <= to) shift = origin.left - slots[from + 1].left;
    else if (index < from && index >= to) shift = origin.left - slots[from - 1].left;
    tab.classList.add(index === from ? 'tab-reordering' : 'tab-reorder-peer');
    tab.style.translate = shift + 'px 0';
    drag.styled.add(tab);
  });
}

function scheduleLayout() {
  if (frame) return;
  frame = requestAnimationFrame(() => {
    frame = 0;
    const {left, top, right, bottom} = band().getBoundingClientRect();
    const x = Math.round(left);
    const y = Math.round(top);
    const bounds = {x, y, width: Math.max(0, Math.round(right) - x),
      height: Math.max(0, Math.round(bottom) - y)};
    const signature = JSON.stringify(bounds);
    if (registration && signature !== lastBounds) {
      registration.onBoundsChanged(bounds);
      lastBounds = signature;
    }
    paintPreview();
  });
}

const receiver = new DropTargetReceiver({
  onDragEntered([id], point, ratio) {
    endPreview();
    drag = {id: Number(id.split(':')[0]), x: point.x, ratio, styled: new Set()};
    scheduleLayout();
  },
  onDrag(point) {
    if (!drag) return;
    drag.x = point.x;
    scheduleLayout();
  },
  onDragLeave: endPreview,
  onDragCancelled: endPreview,
  onDrop([id], point) {
    if (drag && Number(id.split(':')[0]) === drag.id) {
      const position = slotAt(point.x);
      if (position && position.from !== position.to) {
        window.browserShell.reorderTab(drag.id, tabId(position.slots[position.to].tab))
            .catch(console.error);
      }
    }
    endPreview();
  },
});
const registrationRemote = new DropTargetRegistrationRemote();
service.registerDropTarget(receiver.$.associateAndPassRemote(),
    registrationRemote.$.associateAndPassReceiver()).then(() => {
  registration = registrationRemote;
  scheduleLayout();
}).catch(console.error);

function updateState(state) {
  tabs = new Map(state.tabs.map(tab => [tab.id, tab]));
  scheduleLayout();
}
window.souluChromiumOnState(updateState);
window.browserShell.getState().then(updateState).catch(console.error);
const observer = new ResizeObserver(scheduleLayout);
observer.observe(classic);
observer.observe(compact);
observer.observe(classicAddress);
new MutationObserver(scheduleLayout).observe(document.body, {
  attributes: true,
  attributeFilter: ['data-layout', 'data-adaptive-expanded', 'data-bookmarks-bar',
    'data-bookmarks-position', 'data-fullscreen'],
});
window.addEventListener('resize', scheduleLayout);
classic.addEventListener('transitionend', scheduleLayout);

document.addEventListener('pointerdown', event => {
  suppressClick = false;
  press = undefined;
  if (!registration || !lastBounds || event.button !== 0 || event.pointerType !== 'mouse') return;
  const targetBand = band();
  // A single tab may be represented by its address pill. Let its page menu
  // button start a drag, while a press without movement still opens the menu.
  const singleTabGrip = tabs.size === 1 &&
      event.target.closest('[data-page-menu],#classicPageMenu');
  if (!singleTabGrip && event.target.closest('button,input,select,textarea')) return;
  const tab = targetBand === classicAddress && singleTabGrip ?
      classicAddress : event.target.closest(selector);
  if (!tab || !targetBand.contains(tab)) return;
  const id = (tab === classicAddress ? tabs.values().next().value :
      tabs.get(tabId(tab)))?.guestTabId;
  if (!id) return;
  const rect = tab.getBoundingClientRect();
  const offset = event.clientX - rect.left;
  press = {id, pointer: event.pointerId, x: event.screenX, y: event.screenY,
    offset, ratio: offset / Math.max(1, rect.width)};
});
document.addEventListener('pointermove', event => {
  if (!press || press.pointer !== event.pointerId) return;
  if (!(event.buttons & 1)) {
    press = undefined;
    return;
  }
  if (Math.hypot(event.screenX - press.x, event.screenY - press.y) < 5) return;
  const {id, offset, ratio} = press;
  press = undefined;
  suppressClick = true;
  service.startDrag([id], {x: Math.round(event.screenX), y: Math.round(event.screenY)},
      Math.round(offset), ratio).catch(console.error);
});
for (const type of ['pointerup', 'pointercancel']) {
  document.addEventListener(type, () => { press = undefined; });
}
window.addEventListener('blur', () => { press = undefined; });
document.addEventListener('dragstart', event => {
  if (event.target.closest(selector)?.closest('.browser-toolbar')) event.preventDefault();
});
document.addEventListener('click', event => {
  if (!suppressClick || event.detail === 0) return;
  suppressClick = false;
  event.preventDefault();
  event.stopImmediatePropagation();
}, true);
