const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const source = fs.readFileSync(path.join(__dirname, '../ui/native-bridge.js'), 'utf8');

function host(overrides = {}) {
  const sent = [], timers = new Map();
  let timer = 0;
  const context = {
    location: {protocol: 'chrome:', host: 'webui-browser'},
    chrome: {send: (...args) => sent.push(args)},
    setTimeout: callback => { timers.set(++timer, callback); return timer; },
    clearTimeout: id => timers.delete(id),
    addEventListener: () => {},
    ...overrides,
  };
  context.window = context;
  context.top = overrides.top ?? context;
  vm.runInNewContext(source, context);
  return {context, sent, timers};
}

test('ordinary web pages receive no privileged bridge', () => {
  for (const location of [
    {protocol: 'https:', host: 'webui-browser'},
    {protocol: 'chrome:', host: 'settings'},
  ]) {
    const {context, sent} = host({location});
    assert.equal(context.aruniQuery, undefined);
    assert.equal(sent.length, 0);
  }
});
test('same-origin subframes receive no privileged bridge', () => {
  const {context, sent} = host({top: {}});
  assert.equal(context.aruniQuery, undefined);
  assert.equal(sent.length, 0);
});
test('responses match requests even when native replies arrive out of order', () => {
  const {context, sent, timers} = host();
  const values = [];
  for (const action of ['browser.state.get', 'browser.settings.get']) {
    context.aruniQuery({request: JSON.stringify({action}),
      onSuccess: value => values.push([action, JSON.parse(value)])});
  }
  context.aruniChromiumReply(sent[1][1][0], true, {theme: 'dark'});
  context.aruniChromiumReply(sent[0][1][0], true, {tabs: []});
  assert.deepEqual(values.map(v => v[0]), ['browser.settings.get', 'browser.state.get']);
  assert.equal(timers.size, 0);
});
test('native failures and timeouts never resolve as successful functionality', () => {
  const {context, sent, timers} = host();
  const failures = [];
  let successes = 0;
  const query = () => context.aruniQuery({request: '{"action":"vpn.send"}',
    onSuccess: () => successes++, onFailure: (code, message) => failures.push([code, message])});
  query();
  context.aruniChromiumReply(sent[0][1][0], false, 'Not implemented');
  query();
  [...timers.values()][0]();
  assert.equal(successes, 0);
  assert.deepEqual(failures.map(v => v[0]), [501, 408]);
});
test('Preview downloads remain pending after the standard bridge deadline', () => {
  const scheduled = [];
  const {context, sent} = host({
    setTimeout: (_, delay) => scheduled.push(delay),
  });
  let downloaded;
  for (const payload of ['download', 'progress']) {
    context.aruniQuery({
      request: JSON.stringify({action: 'browser.settings.service', payload}),
      onSuccess: value => { downloaded = JSON.parse(value); },
    });
  }
  assert.deepEqual(scheduled, [20 * 60 * 1000, 15000]);
  context.aruniChromiumReply(sent[0][1][0], true, {version: '1.0.95'});
  assert.deepEqual(downloaded, {version: '1.0.95'});
});
test('malformed and persistent requests never reach native handlers', () => {
  const {context, sent} = host();
  let errors = 0;
  for (const request of ['broken', 'null', '{}']) {
    context.aruniQuery({request, onFailure: () => errors++});
  }
  context.aruniQuery({request: '{}', persistent: true, onFailure: () => errors++});
  assert.equal(errors, 4);
  assert.equal(sent.length, 0);
});
test('state subscription can be removed', () => {
  const {context} = host();
  let count = 0;
  const remove = context.aruniChromiumOnState(() => count++);
  context.aruniChromiumState({});
  remove();
  context.aruniChromiumState({});
  assert.equal(count, 1);
});
test('native snapshots reach the Aruni renderer event bus', () => {
  const {context} = host();
  const state = {tabs: [{id: 42}]};
  const events = [];
  context.__aruniEmit = (name, value) => events.push([name, value]);
  context.aruniChromiumState(state);
  assert.deepEqual(events, [['state', state]]);
});
