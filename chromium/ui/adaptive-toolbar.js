(() => {
  const body = document.body;
  const toolbar = document.querySelector('.classic-toolbar');
  const row = document.querySelector('.classic-toolbar .tabs-zone');
  const address = document.querySelector('#classicAddress');
  const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
  const rootStyle = getComputedStyle(document.documentElement);
  const singleHeight = parseFloat(rootStyle.getPropertyValue('--geometry-adaptive-single-toolbar'));
  const expandedHeight = parseFloat(rootStyle.getPropertyValue('--geometry-adaptive-expanded-toolbar'));
  const scoped = ['--adaptive-progress', '--adaptive-toolbar-height', '--chrome-height'];
  const height = value => singleHeight + (expandedHeight - singleHeight) * value;
  let target;
  let progress = 0;
  let frame = 0;
  let region = null;

  function controls(value) {
    row.style.visibility = value > 0 ? '' : 'hidden';
    row.inert = target === 0 || value === 0;
    const suggestions = address.closest('form')?.addressSuggestions;
    if (suggestions?.classList.contains('visible')) suggestions.positionForAddress?.();
  }

  // Settled geometry lives on <body>, where the rest of the shell reads it.
  function settle(value) {
    progress = value;
    body.style.setProperty('--adaptive-progress', String(value));
    body.style.setProperty('--adaptive-toolbar-height', `${height(value)}px`);
    for (const name of scoped) toolbar.style.removeProperty(name);
    region?.node.style.removeProperty('top');
    region = null;
    controls(value);
  }

  // Aruni: per-frame values are scoped to the toolbar subtree and the content
  // region. Writing them on <body> restyled and re-laid out the entire shell on
  // every animation frame (measured 45-60ms frames in the second-row motion).
  function step(value) {
    progress = value;
    const px = `${height(value)}px`;
    toolbar.style.setProperty('--adaptive-progress', String(value));
    toolbar.style.setProperty('--adaptive-toolbar-height', px);
    toolbar.style.setProperty('--chrome-height', px);
    if (region) region.node.style.top = `${region.top - (region.height - height(value))}px`;
    controls(value);
  }

  function sync(state) {
    if (state.settings?.layout !== 'adaptive') {
      if (target === undefined) return;
      cancelAnimationFrame(frame);
      target = undefined;
      for (const name of scoped) toolbar.style.removeProperty(name);
      region?.node.style.removeProperty('top');
      region = null;
      row.inert = false;
      row.style.visibility = '';
      row.removeAttribute('aria-hidden');
      body.style.removeProperty('--adaptive-progress');
      body.style.removeProperty('--adaptive-toolbar-height');
      delete body.dataset.adaptiveExpanded;
      return;
    }

    const next = state.tabs.length > 1 ? 1 : 0;
    if (next === target && !state.fullscreen) return;
    cancelAnimationFrame(frame);
    const immediate = target === undefined || state.fullscreen;
    const from = progress;
    target = next;
    body.dataset.adaptiveExpanded = String(next === 1);
    row.setAttribute('aria-hidden', String(next === 0));
    // Keep keyboard focus out of the collapsing row, but a mouse click (e.g. closing
    // a background tab) must not select the address and open suggestions.
    if (!next && row.contains(document.activeElement)) {
      if (document.activeElement.matches(':focus-visible')) address.focus({preventScroll: true});
      else document.activeElement.blur();
    }
    if (immediate) {
      settle(next);
      return;
    }

    // Commit the end state once, then interpolate only the scoped copies.
    const node = document.querySelector('#aruniChromiumContent');
    for (const name of scoped) toolbar.style.removeProperty(name);
    node?.style.removeProperty('top');
    body.style.setProperty('--adaptive-progress', String(next));
    body.style.setProperty('--adaptive-toolbar-height', `${height(next)}px`);
    region = node ? {node, top: parseFloat(getComputedStyle(node).top) || 0, height: height(next)} : null;
    step(from);
    const duration = reducedMotion.matches ? 90 : 200;
    let start;
    if (!next) row.inert = true;
    function tick(now) {
      start ??= now;
      const time = Math.min(1, (now - start) / duration);
      const eased = time * time * (3 - 2 * time);
      if (time < 1) {
        step(from + (next - from) * eased);
        frame = requestAnimationFrame(tick);
      } else {
        settle(next);
      }
    }
    frame = requestAnimationFrame(tick);
  }

  window.aruniAdaptiveToolbar = {sync};
})();