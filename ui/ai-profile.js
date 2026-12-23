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
      const pending = document.querySelector('.aruni-ai-confirm');
      if (pending) pending.hidden = true;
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
    renderConfirm(state, en);
  };
  const confirmBox = () => {
    let node = document.querySelector('.aruni-ai-confirm');
    if (node) return node;
    node = document.createElement('div');
    node.className = 'aruni-ai-confirm';
    node.setAttribute('role', 'dialog');
    node.setAttribute('aria-modal', 'true');
    node.hidden = true;
    const title = document.createElement('strong');
    const site = document.createElement('p');
    site.className = 'aruni-ai-confirm-site';
    const action = document.createElement('p');
    action.className = 'aruni-ai-confirm-action';
    const element = document.createElement('p');
    element.className = 'aruni-ai-confirm-element';
    const client = document.createElement('p');
    client.className = 'aruni-ai-confirm-client';
    const actions = document.createElement('div');
    actions.className = 'aruni-ai-confirm-actions';
    const deny = document.createElement('button');
    deny.type = 'button';
    deny.className = 'aruni-ai-confirm-deny';
    const allow = document.createElement('button');
    allow.type = 'button';
    allow.className = 'aruni-ai-confirm-allow';
    actions.append(deny, allow);
    node.append(title, site, action, element, client, actions);
    document.body.append(node);
    return node;
  };
  const answer = (id, decision) => {
    window.aruniQuery?.({
      request: JSON.stringify({action: 'browser.mcp.confirm', payload: {id, decision}}),
      persistent: false,
      onSuccess() {},
      onFailure() {},
    });
  };
  const actionLabel = (tool, en) => {
    const labels = {
      click: ['Нажатие', 'Click'],
      type: ['Ввод текста', 'Type text'],
      download: ['Скачивание', 'Download'],
      upload: ['Загрузка файла', 'Upload file'],
      navigate: ['Переход', 'Navigate'],
      tab_open: ['Открыть вкладку', 'Open tab'],
      tab_close: ['Закрыть вкладку', 'Close tab'],
      tabs_list: ['Список вкладок', 'List tabs'],
      page_read: ['Прочитать страницу', 'Read page'],
      screenshot: ['Снимок экрана', 'Screenshot'],
    };
    const pair = labels[tool];
    if (!pair) return tool || '—';
    return en ? pair[1] : pair[0];
  };
  const renderConfirm = (state, en) => {
    const node = confirmBox();
    const prompt = state?.mcpConfirmPrompt;
    if (!prompt) {
      node.hidden = true;
      return;
    }
    node.hidden = false;
    node.querySelector('strong').textContent = en ? 'Confirm agent action' : 'Подтвердите действие агента';
    node.querySelector('.aruni-ai-confirm-site').textContent =
      (en ? 'Site: ' : 'Сайт: ') + (prompt.site || '—');
    node.querySelector('.aruni-ai-confirm-action').textContent =
      (en ? 'Action: ' : 'Действие: ') + actionLabel(prompt.tool || prompt.action, en);
    node.querySelector('.aruni-ai-confirm-element').textContent =
      (en ? 'Element: ' : 'Элемент: ') + (prompt.element || '—');
    node.querySelector('.aruni-ai-confirm-client').textContent =
      (en ? 'Client: ' : 'Клиент: ') + (prompt.client || '—');
    const deny = node.querySelector('.aruni-ai-confirm-deny');
    const allow = node.querySelector('.aruni-ai-confirm-allow');
    deny.textContent = en ? 'Deny' : 'Запретить';
    allow.textContent = en ? 'Allow' : 'Разрешить';
    deny.onclick = () => answer(prompt.id, 'deny');
    allow.onclick = () => answer(prompt.id, 'allow');
  };
  window.aruniChromiumOnState?.(apply);
  window.browserShell?.getState?.().then(apply).catch(() => {});
})();
