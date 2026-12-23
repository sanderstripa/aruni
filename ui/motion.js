(() => {
  'use strict';
  // A hidden (occluded/minimised) document pauses animations, so code awaiting
  // Animation.finished would stall until the window is shown again. Jump any
  // finite animation to its end while hidden so state transitions complete.
  if (!Element.prototype.animate.aruniHiddenGuard) {
    const finishNow = animation => {
      try { animation.finish(); } catch (_) { /* infinite animations stay as they are */ }
    };
    const animate = Element.prototype.animate;
    const guarded = function(...args) {
      const animation = animate.apply(this, args);
      if (document.visibilityState === 'hidden') finishNow(animation);
      return animation;
    };
    guarded.aruniHiddenGuard = true;
    Element.prototype.animate = guarded;
    document.addEventListener('visibilitychange', () => {
      if (document.visibilityState === 'hidden') document.getAnimations().forEach(finishNow);
    });
  }
})();
(() => {
  'use strict';
  const preference = matchMedia('(prefers-reduced-motion: reduce)');
  const style = getComputedStyle(document.documentElement);
  const ms = name => parseFloat(style.getPropertyValue('--motion-'+name));
  const tokens = Object.freeze({micro: ms('micro'), surface: ms('surface'), structural: ms('structural'),
    sidebarOpen: ms('sidebar-open'), sidebarClose: ms('sidebar-close'), reduced: ms('reduced'),
    enter: style.getPropertyValue('--motion-enter').trim(), exit: style.getPropertyValue('--motion-exit').trim()});
  const active = new Set();
  function cancel() { for (const finish of [...active]) finish(); }
  function transaction() {
    const animations = [], cleanups = [];
    let done = false;
    const finish = () => {
      if (done) return;
      done = true;
      for (const a of animations) a.cancel();
      for (const cleanup of cleanups) cleanup();
      active.delete(finish);
    };
    active.add(finish);
    return {
      cleanup(fn) { cleanups.push(fn); },
      animate(node, frames, duration = tokens.structural, options = {}) {
        const a = node.animate(frames, {duration: preference.matches ? tokens.reduced : duration,
          easing: tokens.enter, fill: 'both', ...options});
        animations.push(a);
        return a;
      },
      play() { Promise.all(animations.map(a => a.finished.catch(() => {}))).then(finish); },
      finish
    };
  }
  preference.addEventListener('change', cancel);
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', cancel);
  addEventListener('resize', cancel);
  addEventListener('pagehide', cancel);
  window.aruniMotion = Object.freeze({tokens, transaction, cancel,
    get reduced() { return preference.matches; }, get activeCount() { return active.size; }});
})();
