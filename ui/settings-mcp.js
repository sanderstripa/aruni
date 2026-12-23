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
  window.aruniMcpSettings = {render, snippets};
})();
