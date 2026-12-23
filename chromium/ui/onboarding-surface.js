const onboardingUrl = new URL('onboarding.html', document.baseURI).href;
let frame = null;
let wanted = false;

const update = state => {
  const active = Boolean(state.onboardingActive);
  if (active === wanted) return;
  wanted = active;
  document.body.dataset.onboarding = String(active);
  if (active) {
    frame = document.createElement('iframe');
    frame.id = 'aruniOnboardingSurface';
    frame.title = 'Первичная настройка Aruni';
    frame.src = onboardingUrl;
    document.body.append(frame);
  } else {
    frame?.remove();
    frame = null;
  }
};

window.aruniOnboardingRequestFor = source => {
  if (!wanted || source !== frame?.contentWindow) return null;
  return ({request, persistent, onSuccess, onFailure}) => {
    if (!wanted || source !== frame?.contentWindow) return;
    try {
      if (source.location.href !== onboardingUrl) return;
      const {action} = JSON.parse(request);
      if (typeof action !== 'string' ||
          (!action.startsWith('onboarding.') && !action.startsWith('browser.import.'))) {
        onFailure?.(403, 'Action unavailable in first-run setup');
        return;
      }
      window.aruniQuery({request, persistent, onSuccess, onFailure});
    } catch (error) {
      onFailure?.(400, error.message);
    }
  };
};

window.aruniChromiumOnState(update);
window.browserShell.getState().then(update).catch(console.error);
