(() => {
  if (window.parent === window || location.protocol !== 'chrome:' ||
      location.host !== 'webui-browser' || location.pathname !== '/aruni/settings.html') {
    return;
  }
  const shell = window.parent;
  const request = shell.aruniSettingsRequestFor?.(window);
  if (!request) return;
  window.aruniQuery = request;

  document.querySelector('.settings-header')?.addEventListener('mousedown', event => {
    if (event.button !== 0 || event.target.closest('.search-box, button, input, select, textarea, a, [contenteditable]')) {
      return;
    }
    event.preventDefault();
    window.browserShell.dragStart().catch(() => {});
  });
})();
