(() => {
  'use strict';
  const badge = (parent) => {
    if (!parent || parent.querySelector('.aruni-ai-badge')) return;
    const mark = document.createElement('span');
    mark.className = 'aruni-ai-badge';
    mark.textContent = document.documentElement.lang === 'en' ? 'AI profile' : 'AI-профиль';
    parent.prepend(mark);
    const stop = document.createElement('button');
    stop.type = 'button';
    stop.className = 'aruni-ai-stop';
    stop.textContent = document.documentElement.lang === 'en' ? 'Stop' : 'Стоп';
    stop.title = stop.textContent;
    stop.setAttribute('aria-label', stop.textContent);
    stop.addEventListener('click', () => {
      window.aruniQuery?.({
        request: JSON.stringify({action: 'browser.mcp.stop', payload: null}),
        persistent: false,
        onSuccess() {},
        onFailure() {},
      });
    });
    parent.append(stop);
  };
  const banner = () => {
    let node = document.querySelector('.aruni-ai-banner');
    if (node) return node;
    node = document.createElement('div');
    node.className = 'aruni-ai-banner';
    node.setAttribute('role', 'status');
    const title = document.createElement('strong');
    const detail = document.createElement('span');
    const action = document.createElement('button');
    action.type = 'button';
    node.append(title, detail, action);
    document.body.append(node);
    return node;
  };
  const apply = (state) => {
    const ai = Boolean(state?.aiProfile);
    document.body.dataset.aiProfile = String(ai);
    if (!ai) {
      document.querySelector('.aruni-ai-banner')?.setAttribute('data-visible', 'false');
      return;
    }
    const en = state.settings?.language === 'en';
    document.documentElement.lang = en ? 'en' : 'ru';
    badge(document.querySelector('.compact-toolbar-surface'));
    badge(document.querySelector('.classic-navigation-right') || document.querySelector('.classic-main-row'));
    for (const stop of document.querySelectorAll('.aruni-ai-stop')) {
      stop.textContent = en ? 'Stop' : 'Стоп';
      stop.title = stop.textContent;
      stop.setAttribute('aria-label', stop.textContent);
    }
    for (const mark of document.querySelectorAll('.aruni-ai-badge')) {
      mark.textContent = en ? 'AI profile' : 'AI-профиль';
    }
    const node = banner();
    const login = Boolean(state.mcpLoginRequired);
    node.dataset.visible = String(login);
    node.querySelector('strong').textContent = en ? 'Sign in' : 'Войдите';
    node.querySelector('span').textContent = en
      ? 'This page needs you to sign in. The agent cannot read passwords.'
      : 'На этой странице нужно войти. Агент не может читать пароли.';
    node.querySelector('button').textContent = en ? 'Sign in' : 'Войдите';
    node.querySelector('button').onclick = () => {
      node.dataset.visible = 'false';
    };
  };
  window.aruniChromiumOnState?.(apply);
  window.browserShell?.getState?.().then(apply).catch(() => {});
})();
