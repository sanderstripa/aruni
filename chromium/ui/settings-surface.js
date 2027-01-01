const surface = document.createElement('dialog');
surface.id = 'aruniSettingsSurface';
const frame = document.createElement('iframe');
frame.title = 'Aruni';
surface.append(frame);
document.body.append(surface);

let previousFocus;
let session;

// Aruni: Settings is revealed only after its content has rendered, with a
// compositor-only fade/slide (opacity + transform), and the document stays
// loaded after first use so reopening is a data refresh, not a page load.
const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
let revealTimer = 0;
let motion = [];
function stopMotion() {
  for (const animation of motion) animation.cancel();
  motion = [];
}
function animateSurface(frames, backdrop, options) {
  stopMotion();
  motion = [surface.animate(frames, options),
            surface.animate(backdrop, {...options, pseudoElement: '::backdrop'})];
  return motion[0];
}
function reveal() {
  clearTimeout(revealTimer);
  if (!surface.open || !surface.classList.contains('aruni-pending')) return;
  surface.classList.remove('aruni-pending');
  if (reducedMotion.matches) return;
  animateSurface([{opacity: 0, transform: 'translateY(-8px)'}, {opacity: 1, transform: 'none'}],
                 [{opacity: 0}, {opacity: 1}],
                 {duration: 200, easing: 'cubic-bezier(.22,1,.36,1)'});
}

function emitToSettings(event, value) {
  if (!surface.open || frame.contentWindow?.location.href !== frame.src) return;
  frame.contentWindow.__aruniEmit?.(event, value);
}

let featureRequestToken;
function handleFeatureSettings(state) {
  const request = state.featuresSettingsRequest;
  if (!request?.token || request.token === featureRequestToken) return;
  featureRequestToken = request.token;
  nativeRequest('browser.features.consumeSettings',request.token).then(section=>{
    if (['features','vpn','privacy','history','translation','reading','interface','mcp','extensions'].includes(section))
      window.aruniOpenSettingsSurface(section);
  }).catch(error=>{featureRequestToken=undefined;console.error(error);});
}
window.browserShell.onState(state => {
  emitToSettings('state', state);
  handleFeatureSettings(state);
});
window.vpn.onState(state => emitToSettings('vpnState', state));

function nativeRequest(action, payload = null) {
  return new Promise((resolve, reject) => window.aruniQuery({
    request: JSON.stringify({action, payload}),
    persistent: false,
    onSuccess: response => resolve(JSON.parse(response)),
    onFailure: (_, error) => reject(new Error(error)),
  }));
}

async function begin(current) {
  const [state, defaults, sites, reader, blocking] = await Promise.all([
    window.browserShell.getState(), nativeRequest('settings.permissionDefaults.get'),
    nativeRequest('settings.siteExceptions.get'), nativeRequest('settings.reader.get'),
    nativeRequest('settings.adblock.get'),
  ]);
  let vpn = {};
  if (!state.incognito && state.chromiumPortCapabilities?.vpn) {
    try {
      vpn = await nativeRequest('vpn.settings.get');
      current.vpnAvailable = true;
    } catch (error) {
      current.vpnError = error.message;
    }
  }
  current.snapshot = {
    profile: state.activeProfileId,
    settings: state.settings,
    reader: reader.preferences,
    readerFonts: reader.fonts,
    rules: {defaults, sites, blocking},
    vpn,
    requestedSection: current.section,
    requestedAction: current.action,
  };
  return current.snapshot;
}

async function save(current, requested) {
  const state = await window.browserShell.getState();
  const {snapshot} = current;
  if (current !== session || !snapshot || requested?.profile !== snapshot.profile ||
      state.activeProfileId !== snapshot.profile) {
    throw new Error('Reopen settings for the active Aruni profile');
  }
  const payload = Object.fromEntries(Object.entries(requested.settings ?? {}).filter(
    ([key, value]) => JSON.stringify(snapshot.settings[key]) !== JSON.stringify(value)));
  const vpnPatch = Object.fromEntries(Object.entries(requested.vpn ?? {}).filter(
    ([key, value]) => JSON.stringify(snapshot.vpn[key]) !== JSON.stringify(value)));
  const readerPatch = Object.fromEntries(Object.entries(requested.reader ?? {}).filter(
    ([key, value]) => snapshot.reader[key] !== value));
  const permissionPatch = Object.fromEntries(Object.entries(requested.rules?.defaults ?? {}).filter(
    ([key, value]) => snapshot.rules.defaults[key] !== value));
  const before = snapshot.rules.sites;
  const after = requested.rules?.sites ?? {};
  const exceptionPatch = [];
  const blockingPatch = {};
  const oldBlocking = snapshot.rules.blocking;
  const nextBlocking = requested.rules?.blocking ?? oldBlocking;
  if (oldBlocking.enabled !== nextBlocking.enabled) blockingPatch.enabled = nextBlocking.enabled;
  const siteChanges = Object.fromEntries([...new Set([
    ...Object.keys(oldBlocking.sites), ...Object.keys(nextBlocking.sites),
  ])].filter(host => oldBlocking.sites[host] !== nextBlocking.sites[host]).map(
    host => [host, nextBlocking.sites[host] ?? null]));
  if (Object.keys(siteChanges).length) blockingPatch.sites = siteChanges;
  for (const origin of new Set([...Object.keys(before), ...Object.keys(after)])) {
    for (const key of new Set([...Object.keys(before[origin] ?? {}), ...Object.keys(after[origin] ?? {})])) {
      const value = after[origin]?.[key] ?? -1;
      if ((before[origin]?.[key] ?? -1) !== value) exceptionPatch.push({origin, key, value});
    }
  }
  try {
    if (Object.keys(vpnPatch).length && !current.vpnAvailable) {
      throw new Error(current.vpnError || 'Change VPN settings in a regular browser window');
    }
    snapshot.settings = Object.keys(payload).length ?
      await nativeRequest('browser.settings.set', payload) : state.settings;
    if (Object.keys(vpnPatch).length) {
      snapshot.vpn = await nativeRequest('vpn.settings.set', vpnPatch);
    }
    if (Object.keys(permissionPatch).length) {
      snapshot.rules.defaults = await nativeRequest('settings.permissionDefaults.set', permissionPatch);
    }
    if (exceptionPatch.length) {
      snapshot.rules.sites = await nativeRequest('settings.siteExceptions.set', exceptionPatch);
    }
    if (Object.keys(readerPatch).length) {
      snapshot.reader = (await nativeRequest('settings.reader.set', readerPatch)).preferences;
    }
    if (Object.keys(blockingPatch).length) {
      snapshot.rules.blocking = await nativeRequest('settings.adblock.set', blockingPatch);
    }
    return {ok: true, persisted: snapshot};
  } catch (error) {
    snapshot.settings = await nativeRequest('browser.settings.get');
    snapshot.rules.defaults = await nativeRequest('settings.permissionDefaults.get');
    snapshot.rules.sites = await nativeRequest('settings.siteExceptions.get');
    snapshot.reader = (await nativeRequest('settings.reader.get')).preferences;
    snapshot.rules.blocking = await nativeRequest('settings.adblock.get');
    if (current.vpnAvailable) {
      snapshot.vpn = await nativeRequest('vpn.settings.get').catch(() => snapshot.vpn);
    }
    return {ok: false, error: error.message, persisted: snapshot};
  }
}

function close() {
  if (!surface.open || surface.dataset.closing) return;
  session = undefined;
  clearTimeout(revealTimer);
  const finish = () => {
    if (!surface.dataset.closing) return;
    delete surface.dataset.closing;
    stopMotion();
    surface.close();
    surface.classList.remove('aruni-pending');
    previousFocus?.focus({preventScroll: true});
  };
  surface.dataset.closing = 'true';
  // A hidden (occluded/minimised) window pauses animations, so the WAAPI
  // finished promise would not settle until it is shown again; close now.
  if (reducedMotion.matches || surface.classList.contains('aruni-pending') ||
      document.visibilityState === 'hidden') {
    finish();
    return;
  }
  const finishIfHidden = () => {
    if (document.visibilityState === 'hidden') done();
  };
  document.addEventListener('visibilitychange', finishIfHidden);
  const fallback = setTimeout(() => done(), 600);
  const done = () => {
    clearTimeout(fallback);
    document.removeEventListener('visibilitychange', finishIfHidden);
    finish();
  };
  animateSurface([{opacity: 1, transform: 'none'}, {opacity: 0, transform: 'translateY(-6px)'}],
                 [{opacity: 1}, {opacity: 0}],
                 {duration: 140, easing: 'cubic-bezier(.4,0,.6,1)', fill: 'forwards'})
      .finished.then(done, () => {});
}

window.aruniSettingsRequestFor = source => {
  if (!(surface.open || prewarming) || source !== frame.contentWindow) return null;
  // The Settings document outlives one open/close cycle; bind each request to
  // the session that is live when it is made.
  return ({request, persistent, onSuccess, onFailure}) => {
    const current = session;
    if (!current || !(surface.open || prewarming) || source !== frame.contentWindow ||
        source.location.href !== frame.src) return;
    const {action, payload} = JSON.parse(request);
    const done = value => onSuccess?.(JSON.stringify(value));
    if (current.prewarm && action !== 'settings.begin' && action !== 'settings.ready' &&
        action !== 'settings.resize') {
      done(null);
    } else if (action === 'settings.close') {
      done(null);
      close();
    } else if (action === 'settings.resize' || action === 'settings.ready') {
      if (Number.isFinite(payload?.height)) {
        surface.style.height = `${Math.max(160, Math.min(payload.height, 800))}px`;
      }
      if (action === 'settings.ready' && current.prewarm) {
        finishPrewarm();
      } else if (action === 'settings.ready') {
        frame.focus();
        requestAnimationFrame(reveal);
      }
      done(null);
    } else if (action === 'settings.begin' || action === 'settings.save') {
      (action === 'settings.begin' ? begin(current) : save(current, payload)).then(done, error => {
        onFailure?.(400, error.message);
      });
    } else if (action === 'settings.openPasswordManager' || action === 'settings.openImportDialog') {
      const page = action === 'settings.openPasswordManager' ? 'passwords' : 'import';
      nativeRequest('browser.settings.openWindow', page).then(() => {
        done(null);
        if (current === session) close();
      }, error => onFailure?.(400, error.message));
    } else if (action === 'settings.extensions') {
      const page = payload?.page;
      if (page !== 'installed' && page !== 'store') {
        done(null);
        return;
      }
      const open = page === 'installed' ? nativeRequest('browser.settings.openWindow', 'extensions') :
          nativeRequest('browser.openTab', {url: 'https://chromewebstore.google.com/'});
      open.then(() => {
        done(null);
        if (current === session) source.aruniSettingsRequestClose?.();
      }, error => onFailure?.(400, error.message));
    } else {
      window.aruniQuery({request, persistent, onSuccess, onFailure});
    }
  };
};

surface.addEventListener('cancel', event => {
  event.preventDefault();
  frame.contentWindow?.aruniSettingsRequestClose?.();
});

function loadSettingsDocument() {
  surface.style.removeProperty('height');
  frame.src = '/aruni/settings.html?host=overlay';
}

window.aruniOpenSettingsSurface = (requested, requestedAction) => {
  const section = typeof requested === 'string' ? requested : '';
  // Import 3.0: an optional action, such as 'importHtml', runs once Settings is ready.
  const action = typeof requestedAction === 'string' ? requestedAction : '';
  const wasPrewarming = prewarming;
  if (prewarming) endPrewarm();
  if (surface.open && !surface.dataset.closing) {
    if (section) frame.contentWindow?.aruniSettings?.openSection(section);
    if (action) frame.contentWindow?.aruniSettings?.runAction?.(action);
    return;
  }
  if (surface.dataset.closing) {
    delete surface.dataset.closing;
    stopMotion();
  } else {
    previousFocus = document.activeElement;
    surface.classList.add('aruni-pending');
    surface.showModal();
  }
  const current = session = {section, action};
  const settings = frame.getAttribute('src') ? frame.contentWindow?.aruniSettings : null;
  clearTimeout(revealTimer);
  revealTimer = setTimeout(reveal, 900);
  if (!settings) {
    if (!wasPrewarming) loadSettingsDocument();
    return;
  }
  settings.reload().then(() => {
    if (current !== session) return;
    settings.openSection(section);
    if (action) settings.runAction?.(action);
    frame.contentWindow?.aruniMotion?.cancel();
    frame.focus();
    requestAnimationFrame(() => requestAnimationFrame(reveal));
  }, () => {
    if (current === session) loadSettingsDocument();
  });
};

// Aruni: warm the first open. On a fresh profile the first Settings/overview
// open stalled 100-330 ms compiling GPU pipelines and loading the document.
// After startup, while idle and visible, load Settings into the closed (inert,
// ~transparent) surface, draw the frosted backdrop and the tab overview once at
// opacity 0.002 for a few frames, then hide everything again.
let prewarming = false;
let prewarmTimer = 0;
let prewarmBackdrop = null;
function endPrewarm() {
  clearTimeout(prewarmTimer);
  prewarming = false;
  surface.classList.remove('aruni-prewarm');
  surface.inert = false;
  prewarmBackdrop?.remove();
  prewarmBackdrop = null;
  if (session?.prewarm) session = undefined;
}
function afterFrames(count, callback) {
  const step = () => (--count <= 0 ? callback() : requestAnimationFrame(step));
  requestAnimationFrame(step);
}
function finishPrewarm() {
  try { frame.contentDocument?.documentElement.getBoundingClientRect(); } catch (_) {}
  afterFrames(4, () => { if (prewarming) { endPrewarm(); setTimeout(prewarmRest, 250); } });
}
// Aruni: overview/bookmarks prewarm runs after the settings prewarm, never concurrently.
function prewarmRest() {
  if (surface.open || document.visibilityState === 'hidden') return;
  window.aruniNavigation?.prewarmOverview?.().catch(() => {});
}
function prewarm() {
  if (document.visibilityState === 'hidden') {
    document.addEventListener('visibilitychange', schedulePrewarm, {once: true});
    return;
  }
  if (surface.open || frame.getAttribute('src')) { prewarmRest(); return; }
  prewarming = true;
  session = {section: '', prewarm: true};
  surface.inert = true;
  surface.classList.add('aruni-prewarm');
  prewarmBackdrop = document.createElement('div');
  prewarmBackdrop.className = 'aruni-prewarm-backdrop';
  prewarmBackdrop.setAttribute('aria-hidden', 'true');
  document.body.append(prewarmBackdrop);
  loadSettingsDocument();
  prewarmTimer = setTimeout(() => { if (prewarming) { endPrewarm(); prewarmRest(); } }, 5000);
}
function schedulePrewarm() {
  setTimeout(() => {
    if (window.requestIdleCallback) requestIdleCallback(prewarm, {timeout: 3000});
    else prewarm();
  }, 2500);
}
schedulePrewarm();
