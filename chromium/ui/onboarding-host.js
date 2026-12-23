(() => {
  if (window.parent === window || location.protocol !== 'chrome:' ||
      location.host !== 'webui-browser' || location.pathname !== '/aruni/onboarding.html') return;
  const request = window.parent.aruniOnboardingRequestFor?.(window);
  if (request) window.aruniQuery = request;
})();
