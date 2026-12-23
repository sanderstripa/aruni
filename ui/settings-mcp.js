(() => {
  'use strict';
  function snippets(endpoint, key, bridgePath) {
    const token = key || '<ключ>';
    const bridge = String(bridgePath || 'C:\\Users\\<user>\\AppData\\Local\\Programs\\Aruni\\aruni-mcp-bridge.exe')
      .replace(/\\/g, '\\\\');
    return {
      hermes: `mcp_servers:\n  aruni:\n    url: "${endpoint}"\n    protocol: stateless\n    headers:\n      Authorization: "Bearer ${token}"`,
      claude: `{\n  "mcpServers": {\n    "aruni": {\n      "command": "${bridge}",\n      "args": ["--url", "${endpoint}"],\n      "env": { "ARUNI_MCP_KEY": "${token}" }\n    }\n  }\n}`,
      cursor: `{\n  "mcpServers": {\n    "aruni": {\n      "url": "${endpoint}",\n      "headers": { "Authorization": "Bearer ${token}" }\n    }\n  }\n}`,
      vscode: `{\n  "servers": {\n    "aruni": {\n      "type": "http",\n      "url": "${endpoint}",\n      "headers": { "Authorization": "Bearer ${token}" }\n    }\n  }\n}`,
      inspector: `npx @modelcontextprotocol/inspector --server-url ${endpoint} --transport http --protocol-era modern --header "Authorization: Bearer ${token}"`,
    };
  }
  function download(filename, mime, body) {
    const blob = new Blob([body], {type: mime});
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = filename;
    link.click();
    URL.revokeObjectURL(url);
  }
  function render(host) {
    const ui = window.aruniSettings;
    const {el, t, button} = ui;
    host.replaceChildren();
    const status = el('p', '', 'note');
    const keyBox = el('p', '', 'mcp-key');
    const endpoint = el('code', '', 'mcp-endpoint');
    const list = el('div', undefined, 'mcp-snippets');
    const toggle = el('input');
    toggle.type = 'checkbox';
    toggle.setAttribute('aria-label', t('Включить MCP', 'Enable MCP'));
    const row = el('div', undefined, 'row');
    const copy = el('span');
    copy.append(el('b', t('MCP для внешнего агента', 'MCP for an external agent')),
      el('small', t('Выключено по умолчанию. Сервер слушает только 127.0.0.1 и только протокол 2026-07-28.',
        'Off by default. The server listens on 127.0.0.1 only and speaks protocol 2026-07-28 only.')));
    row.append(copy, toggle);
    const actions = el('div', undefined, 'mcp-actions');
    const issue = button(t('Выпустить ключ', 'Issue key'), async () => {
      const result = await ui.invoke('mcp.issueKey');
      if (result.ok === false) throw Error(result.error);
      keyBox.textContent = result.key
        ? t('Ключ показан один раз: ', 'Key shown once: ') + result.key
        : '';
      await refresh(result);
    });
    const revoke = button(t('Отозвать ключ', 'Revoke key'), async () => {
      const result = await ui.invoke('mcp.revokeKey');
      if (result.ok === false) throw Error(result.error);
      await refresh(result);
      keyBox.textContent = t('Ключ отозван. Клиенты отключены.', 'Key revoked. Clients were disconnected.');
    });
    const openAi = button(t('Открыть AI-профиль', 'Open AI profile'), async () => {
      await ui.invoke('mcp.openAiProfile');
    });
    actions.append(issue, revoke, openAi);
    host.append(row, status, endpoint, actions, keyBox, list);
    async function refresh(state) {
      state = state?.endpoint ? state : await ui.invoke('mcp.get');
      toggle.checked = Boolean(state.enabled);
      revoke.disabled = !state.hasKey;
      status.textContent = state.listening
        ? t('Сервер слушает ', 'Server listening on ') + state.endpoint
        : t('Сервер не запущен: MCP выключен или ключ не выпущен.',
            'The server is not running: MCP is off or no key has been issued.');
      endpoint.textContent = state.endpoint || '';
      list.replaceChildren();
      const labels = [
        ['hermes', 'Hermes'],
        ['claude', 'Claude Desktop'],
        ['cursor', 'Cursor'],
        ['vscode', 'VS Code (Copilot)'],
        ['inspector', 'MCP Inspector'],
      ];
      const texts = snippets(state.endpoint || 'http://127.0.0.1:17321/mcp', '', state.bridgePath);
      for (const [id, label] of labels) {
        const card = el('div', undefined, 'mcp-snippet');
        const head = el('div', undefined, 'mcp-snippet-head');
        head.append(el('b', label), button(t('Копировать', 'Copy'), async () => {
          await navigator.clipboard.writeText(texts[id]);
        }));
        const pre = el('pre', texts[id]);
        card.append(head, pre);
        list.append(card);
      }
    }
    toggle.onchange = async () => {
      try {
        const result = await ui.invoke('mcp.setEnabled', toggle.checked);
        if (result.ok === false) throw Error(result.error);
        await refresh(result);
      } catch (error) {
        toggle.checked = !toggle.checked;
        ui.report(error);
      }
    };
    refresh().catch(ui.report);
  }
  function renderAllowlist(host) {
    const ui = window.aruniSettings;
    const {el, t, button} = ui;
    host.replaceChildren();
    const note = el('p', '', 'note');
    const toggleRow = el('div', undefined, 'row');
    const copy = el('span');
    copy.append(el('b', t('Список разрешённых сайтов', 'Allowed sites')),
      el('small', t('По умолчанию список включён и пуст: агенту доступна только about:blank. Агент не может менять список.',
        'By default the list is on and empty: the agent can open only about:blank. The agent cannot change the list.')));
    const toggle = el('input');
    toggle.type = 'checkbox';
    toggle.setAttribute('aria-label', t('Включить список сайтов', 'Enable site allowlist'));
    toggleRow.append(copy, toggle);
    const form = el('div', undefined, 'mcp-allow-form');
    const input = el('input');
    input.type = 'text';
    input.placeholder = t('example.com или https://пример.рф', 'example.com or https://example.com');
    input.setAttribute('aria-label', t('Сайт', 'Site'));
    const sub = el('label', undefined, 'mcp-check');
    const subBox = el('input');
    subBox.type = 'checkbox';
    sub.append(subBox, el('span', t('Включая поддомены', 'Include subdomains')));
    const level = el('select');
    level.setAttribute('aria-label', t('Уровень', 'Level'));
    level.append(new Option(t('Только чтение', 'Read only'), 'read'),
      new Option(t('Чтение и действия', 'Read and act'), 'act'));
    const add = button(t('Добавить', 'Add'), async () => {
      const result = await ui.invoke('mcp.addAllowlistEntry', {
        input: input.value, includeSubdomains: subBox.checked, level: level.value,
      });
      if (result.ok === false) throw Error(result.error);
      input.value = '';
      paint(result);
    });
    form.append(input, sub, level, add);
    const list = el('div', undefined, 'mcp-allow-list');
    const tools = el('div', undefined, 'mcp-tools');
    const folder = el('div', undefined, 'mcp-files');
    host.append(toggleRow, note, form, list, tools, folder);
    const toolNames = [
      ['tabs_list', 'Список вкладок', 'List tabs'],
      ['tab_open', 'Открыть вкладку', 'Open tab'],
      ['tab_close', 'Закрыть вкладку', 'Close tab'],
      ['navigate', 'Перейти', 'Navigate'],
      ['page_read', 'Прочитать страницу', 'Read page'],
      ['screenshot', 'Снимок экрана', 'Screenshot'],
      ['click', 'Нажать', 'Click'],
      ['type', 'Ввести текст', 'Type'],
      ['download', 'Скачать', 'Download'],
      ['upload', 'Загрузить файл', 'Upload'],
    ];
    function paint(state) {
      toggle.checked = state.allowlistEnabled !== false;
      note.textContent = toggle.checked
        ? t('Запрещено всё, чего нет в списке. Перенаправления на чужой сайт тоже блокируются.',
            'Anything not on the list is blocked. Redirects to another site are blocked too.')
        : t('Список выключен: внутри AI-профиля разрешён любой http(s). Это явный выбор владельца.',
            'The list is off: any http(s) site is allowed inside the AI profile. This is an explicit owner choice.');
      list.replaceChildren();
      const entries = state.allowlist || [];
      if (!entries.length) {
        list.append(el('p', t('Список пуст.', 'The list is empty.'), 'note'));
      }
      for (const entry of entries) {
        const row = el('div', undefined, 'mcp-allow-row');
        const label = (entry.scheme ? entry.scheme + '://' : '') + entry.host +
          (entry.port ? ':' + entry.port : '') +
          (entry.includeSubdomains ? t(' · поддомены', ' · subdomains') : '');
        const text = el('span');
        text.append(el('b', label), el('small', entry.level === 'act'
          ? t('Чтение и действия', 'Read and act')
          : t('Только чтение', 'Read only')));
        const levelSelect = el('select');
        levelSelect.append(new Option(t('Только чтение', 'Read only'), 'read'),
          new Option(t('Чтение и действия', 'Read and act'), 'act'));
        levelSelect.value = entry.level === 'act' ? 'act' : 'read';
        levelSelect.onchange = async () => {
          const result = await ui.invoke('mcp.updateAllowlistEntry', {...entry, level: levelSelect.value});
          if (result.ok === false) throw Error(result.error);
          paint(result);
        };
        row.append(text, levelSelect, button(t('Удалить', 'Remove'), async () => {
          const result = await ui.invoke('mcp.removeAllowlistEntry', entry);
          if (result.ok === false) throw Error(result.error);
          paint(result);
        }));
        list.append(row);
      }
      tools.replaceChildren(el('b', t('Инструменты', 'Tools')));
      for (const [id, ru, en] of toolNames) {
        const row = el('div', undefined, 'row');
        const box = el('input');
        box.type = 'checkbox';
        box.checked = state.tools?.[id] !== false;
        box.setAttribute('aria-label', t(ru, en));
        box.onchange = async () => {
          const result = await ui.invoke('mcp.setToolEnabled', {tool: id, enabled: box.checked});
          if (result.ok === false) throw Error(result.error);
          paint(result);
        };
        row.append(el('span', t(ru, en)), box);
        tools.append(row);
      }
      tools.append(el('p', t('Клик, ввод, скачивание и загрузка включены по умолчанию, но работают только на сайтах с уровнем «чтение и действия». Опасные действия ждут подтверждения владельца в окне браузера.',
        'Click, type, download and upload are on by default, but work only on sites with the read-and-act level. Dangerous actions wait for the owner to confirm in the browser window.'), 'note'));
      folder.replaceChildren();
      folder.append(el('b', t('Папка файлов агента', 'Agent files folder')));
      folder.append(el('p', t('Скачивание и загрузка используют только эту папку. Агент не может выбрать другой путь.',
        'Download and upload use only this folder. The agent cannot choose another path.'), 'note'));
      const path = el('code', state.filesFolder || '', 'mcp-endpoint');
      const open = button(t('Открыть папку', 'Open folder'), async () => {
        const result = await ui.invoke('mcp.openFilesFolder');
        if (result.ok === false) throw Error(result.error);
      });
      const folderActions = el('div', undefined, 'mcp-actions');
      folderActions.append(open);
      folder.append(path, folderActions);
    }
    toggle.onchange = async () => {
      try {
        const result = await ui.invoke('mcp.setAllowlistEnabled', toggle.checked);
        if (result.ok === false) throw Error(result.error);
        paint(result);
      } catch (error) {
        toggle.checked = !toggle.checked;
        ui.report(error);
      }
    };
    ui.invoke('mcp.get').then(paint).catch(ui.report);
  }
  function renderAudit(host) {
    const ui = window.aruniSettings;
    const {el, t, button} = ui;
    host.replaceChildren();
    const filters = el('div', undefined, 'mcp-audit-filters');
    const day = el('input');
    day.type = 'date';
    day.setAttribute('aria-label', t('День', 'Day'));
    const site = el('input');
    site.type = 'text';
    site.placeholder = t('Сайт, например https://example.com', 'Site, for example https://example.com');
    site.setAttribute('aria-label', t('Сайт', 'Site'));
    const table = el('div', undefined, 'mcp-audit-table');
    const actions = el('div', undefined, 'mcp-actions');
    async function load() {
      const result = await ui.invoke('mcp.auditQuery', {day: day.value, site: site.value});
      if (result.ok === false) throw Error(result.error);
      table.replaceChildren();
      const head = el('div', undefined, 'mcp-audit-row mcp-audit-head');
      for (const label of [t('Время', 'Time'), t('Клиент', 'Client'), t('Инструмент', 'Tool'),
        t('Сайт', 'Site'), t('Результат', 'Result'), t('Решение', 'Decision')]) {
        head.append(el('span', label));
      }
      table.append(head);
      const rows = result.rows || [];
      if (!rows.length) {
        table.append(el('p', t('Записей нет.', 'No entries.'), 'note'));
      }
      for (const row of rows) {
        const line = el('div', undefined, 'mcp-audit-row');
        for (const value of [row.time, row.client, row.tool, row.site || '—', row.result, row.ownerDecision]) {
          line.append(el('span', value || '—'));
        }
        table.append(line);
      }
    }
    const apply = button(t('Показать', 'Show'), () => load().catch(ui.report));
    const csv = button(t('Экспорт CSV', 'Export CSV'), async () => {
      const result = await ui.invoke('mcp.auditExport', {format: 'csv', day: day.value, site: site.value});
      if (result.ok === false) throw Error(result.error);
      download(result.filename, result.mimeType, result.body);
    });
    const json = button(t('Экспорт JSON', 'Export JSON'), async () => {
      const result = await ui.invoke('mcp.auditExport', {format: 'json', day: day.value, site: site.value});
      if (result.ok === false) throw Error(result.error);
      download(result.filename, result.mimeType, result.body);
    });
    const clear = button(t('Очистить журнал', 'Clear log'), async () => {
      const result = await ui.invoke('mcp.auditClear');
      if (result.ok === false) throw Error(result.error);
      await load();
    });
    filters.append(day, site, apply);
    actions.append(csv, json, clear);
    host.append(el('p', t('Журнал хранится 30 дней. В нём нет ключей, путей URL и содержимого страниц. Агент не может его читать или очищать.',
      'The log is kept for 30 days. It stores no keys, URL paths or page content. The agent cannot read or clear it.'), 'note'),
      filters, actions, table);
    load().catch(ui.report);
  }
  window.aruniMcpSettings = {render, renderAllowlist, renderAudit, snippets};
})();
