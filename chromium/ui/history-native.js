import '/strings.m.js';
import {PageCallbackRouter, PageHandler} from 'chrome://resources/cr_components/history/history.mojom-webui.js';
import {sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

const handler = PageHandler.getRemote();
const callbacks = new PageCallbackRouter();
handler.setPage(callbacks.$.bindNewPipeAndPassRemote());

const pageSize = 80;
let activeQuery;
let queryQueue = Promise.resolve();

function state() {
  const theme = loadTimeData.getString('aruniHistoryTheme');
  const dark = theme === 'dark' ||
      (theme === 'system' && matchMedia('(prefers-color-scheme: dark)').matches);
  return {
    language: loadTimeData.getString('aruniHistoryLanguage'),
    resolvedTheme: dark ? 'dark' : 'light',
    profileName: loadTimeData.getString('aruniHistoryProfileName'),
    incognito: loadTimeData.getBoolean('aruniHistoryIncognito'),
    groupDays: loadTimeData.getBoolean('aruniHistoryGroupDays'),
    saveHistory: loadTimeData.getBoolean('aruniHistorySaveHistory'),
    openClear: new URLSearchParams(location.search).has('clear'),
    filter: loadTimeData.getString('aruniHistoryDefaultFilter'),
  };
}

function appendResult(query, result) {
  query.finished = result.info?.finished ?? true;
  const rows = [];
  for (const entry of result.value) {
    const sources = Object.entries(entry.allTimestamps);
    for (const [url, timestamps] of sources.length ? sources : [[entry.url, [entry.time]]]) {
      for (const visited of timestamps) {
        const id = JSON.stringify([url, visited]);
        if (visited >= query.begin && visited < query.end && !query.entries.has(id)) {
          const row = {id, url, title: entry.title, visited};
          query.entries.set(id, row);
          rows.push(row);
        }
      }
    }
  }
  rows.sort((a, b) => b.visited - a.visited);
  query.rows.push(...rows);
}

async function queryHistory({search, begin, end, offset}) {
  const key = JSON.stringify([search, begin, end]);
  if (!offset || activeQuery?.key !== key) {
    activeQuery = {key, begin, end, rows: [], entries: new Map(), finished: false};
    const mojoTime = ms => ({internalValue: BigInt(ms) * 1000n + 11644473600000000n});
    const {results} = await handler.queryHistory(
        search, pageSize, begin ? mojoTime(begin) : null,
        end < 864e13 ? mojoTime(end) : null, true, true, [], '');
    appendResult(activeQuery, results);
  }
  while (activeQuery.rows.length <= offset + pageSize && !activeQuery.finished) {
    const {results} = await handler.queryHistoryContinuation();
    appendResult(activeQuery, results);
  }
  const rows = activeQuery.rows.slice(offset, offset + pageSize);
  return {rows, more: !activeQuery.finished || offset + rows.length < activeQuery.rows.length};
}

async function dispatch(action, payload) {
  if (action === 'history.state') return state();
  if (state().incognito) throw new Error('История недоступна в инкогнито');
  if (action === 'history.query') {
    const response = queryQueue.then(() => queryHistory(payload));
    queryQueue = response.catch(() => {});
    return response;
  }
  if (action === 'history.remove') {
    const row = activeQuery?.entries.get(payload.id);
    if (!row) throw new Error('Запись истории уже отсутствует');
    await handler.removeVisits([{url: row.url, timestamps: [row.visited]}]);
    return true;
  }
  if (action === 'history.open') {
    const url = new URL(payload.url);
    if (!['http:', 'https:'].includes(url.protocol)) throw new Error('Недопустимый адрес');
    chrome.send('navigateToUrl', [url.href, payload.newTab ? '_blank' : '_self', 0,
      false, false, false, false]);
    return true;
  }
  if (action === 'history.clear') return sendWithPromise('aruniClearBrowsingData', payload);
  throw new Error('Неизвестная команда истории');
}

window.aruniHistoryRequest = ({request, onSuccess, onFailure}) => {
  Promise.resolve().then(() => {
    const {action, payload} = JSON.parse(request);
    return dispatch(action, payload);
  }).then(value => onSuccess(JSON.stringify(value)), error => onFailure(400, error.message));
};

await import('./history.js');
callbacks.onHistoryDeleted.addListener(() => window.dispatchEvent(new Event('aruni-history-deleted')));
