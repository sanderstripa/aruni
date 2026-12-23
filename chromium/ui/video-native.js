// Executed in Chromium's isolated world before the bundled video runtime.
(() => {
  const allowedHosts = new Set([
    'youtube.com', 'www.youtube.com', 'm.youtube.com',
    'music.youtube.com', 'www.youtube-nocookie.com',
  ]);
  if (window !== window.top || location.protocol !== 'https:' ||
      location.port || !allowedHosts.has(location.hostname) ||
      globalThis.__aruniVideoTransport) return;

  const maxRequestSize = 4 * 1024 * 1024;
  const pending = new Map();
  const outbound = [];
  let sequence = 0;
  let closed = false;
  const fail = (callback, error) => callback(JSON.stringify({ok: false, error}));

  globalThis.__aruniVideoNative = (request, callback) => {
    if (typeof callback !== 'function') return;
    if (closed || typeof request !== 'string' || request.length > maxRequestSize ||
        pending.size >= 128) {
      fail(callback, 'Video request limit reached');
      return;
    }
    let data;
    try { data = JSON.parse(request); }
    catch { fail(callback, 'Invalid video request'); return; }
    if (!data || typeof data.op !== 'string') {
      fail(callback, 'Invalid video request');
      return;
    }
    const id = String(++sequence);
    pending.set(id, {callback, persistent: data.op === 'watch'});
    outbound.push({id, request});
    return id;
  };

  globalThis.__aruniVideoTransport = Object.freeze({
    take() {
      // Bound the maximum size of each transfer to the browser process.
      return outbound.shift() ?? null;
    },
    reply(id, response) {
      const request = pending.get(id);
      if (!request || typeof response !== 'string') return;
      if (!request.persistent) pending.delete(id);
      request.callback(response);
    },
    replyPart(id, part, last) {
      const request = pending.get(id);
      if (!request || typeof part !== 'string' || part.length > 262144) return;
      request.parts ??= [];
      request.size = (request.size ?? 0) + part.length;
      if (request.size > 90 * 1024 * 1024) {
        pending.delete(id);
        fail(request.callback, 'Video response exceeds its size limit');
        return;
      }
      request.parts.push(part);
      if (!last) return;
      const response = request.parts.join('');
      request.parts = undefined;
      request.size = 0;
      this.reply(id, response);
    },
    close() {
      if (closed) return;
      closed = true;
      outbound.length = 0;
      for (const [id, request] of pending) {
        pending.delete(id);
        fail(request.callback, 'Video document is unavailable');
      }
    },
  });
  window.addEventListener('pagehide', () => {
    globalThis.__aruniVideoTransport.close();
  }, {once: true});
})();
