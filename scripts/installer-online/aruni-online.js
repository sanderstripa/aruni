(() => {
  const config = window.setupConfig;
  const ru = config.systemLanguage === 'ru';
  const theme = config.systemTheme === 'dark' ? 'dark' : 'light';
  const t = (r, e) => ru ? r : e;
  const byId = id => document.getElementById(id);
  document.documentElement.lang = ru ? 'ru' : 'en';
  document.documentElement.dataset.theme = theme;
  const install = byId('install'), close = byId('close'), done = byId('done');
  const phase = byId('phase'), status = byId('statusText'), percent = byId('percent');
  const progress = byId('progressBar'), message = byId('onlineStatus');
  const labels = {
    check: t('Проверяем последнюю версию…', 'Checking for the latest version…'),
    download: t('Скачиваем Aruni…', 'Downloading Aruni…'),
    install: t('Устанавливаем Aruni…', 'Installing Aruni…')
  };
  const errors = {
    check: t('Не удалось проверить версию. Проверьте подключение.', 'Could not check the version. Check your connection.'),
    download: t('Не удалось скачать или проверить установщик.', 'Could not download or verify the installer.'),
    install: t('Не удалось установить Aruni. Если браузер открыт, закройте его и повторите.', 'Could not install Aruni. Close the browser if it is open and try again.')
  };
  const call = (action, data) => fetch('/api/' + action, {
    method: data ? 'POST' : 'GET',
    headers: {'Content-Type': 'application/json', 'X-Setup-Token': window.setupToken},
    body: data ? JSON.stringify(data) : undefined
  });
  const quit = () => call('close', {}).catch(() => {});
  function show(stage, value = 0) {
    status.textContent = labels[stage] || labels.check;
    percent.textContent = stage === 'download' ? value + '%' : '';
    if (stage === 'download') progress.value = value;
    else progress.removeAttribute('value');
  }
  install.textContent = t('Установить', 'Install');
  done.textContent = t('Готово', 'Done');
  close.setAttribute('aria-label', t('Закрыть', 'Close'));
  byId('minimize').setAttribute('aria-label', t('Свернуть', 'Minimize'));
  byId('minimize').onclick = () => window.wails?.Window?.Minimise();
  close.onclick = done.onclick = quit;
  install.onclick = async () => {
    close.disabled = true;
    install.hidden = true;
    message.hidden = true;
    phase.hidden = false;
    show('check');
    let active = true;
    async function poll() {
      if (!active) return;
      try {
        const response = await call('progress');
        if (response.ok) {
          const value = await response.json();
          if (active) show(value.stage, value.progress);
        }
      } catch {}
      if (active) setTimeout(poll, 180);
    }
    const timer = setTimeout(poll, 180);
    let error = 'check';
    try {
      const response = await call('install', {language: document.documentElement.lang, theme});
      if (!response.ok) {
        const result = await response.json();
        error = result.error?.split(':', 1)[0] || error;
        throw new Error();
      }
      done.hidden = false;
      done.focus();
      message.textContent = t('Aruni установлен', 'Aruni is installed');
    } catch {
      install.textContent = t('Повторить', 'Retry');
      install.hidden = false;
      install.focus();
      message.textContent = errors[error] || errors.check;
    } finally {
      active = false;
      clearTimeout(timer);
      phase.hidden = true;
      message.hidden = false;
      close.disabled = false;
    }
  };
})();
