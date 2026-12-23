(() => {
  if (window.parent === window || location.protocol !== 'chrome:' ||
      location.host !== 'webui-browser' || location.pathname !== '/aruni/settings.html') {
    return;
  }
  const shell = window.parent;
  const request = shell.aruniSettingsRequestFor?.(window);
  if (request) window.aruniQuery = request;
})();
