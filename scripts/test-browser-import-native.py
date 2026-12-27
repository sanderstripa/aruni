"""Aruni import integration test (Chromium port, Import 3.0).

Builds a synthetic Chrome-like profile plus bookmark/tab HTML and password CSV
files in a temporary folder, starts a freshly built Aruni with an isolated
--user-data-dir and ARUNI_IMPORT_TEST_ROOT pointing at that folder, and drives
the native import API over the DevTools protocol. Nothing is read from the
real browsers on the machine: with ARUNI_IMPORT_TEST_ROOT set, discovery scans
only the fixture and the Firefox/ImporterList entries are skipped.

Usage:
  python scripts/test-browser-import-native.py <path-to-chrome.exe> [--port 9347] [--keep]
"""
import argparse, base64, json, os, socket, sqlite3, struct, subprocess, sys, tempfile, time, shutil
import urllib.request
from pathlib import Path

CHROME_EPOCH_OFFSET_US = 11644473600 * 1000000


def chrome_time(seconds_ago):
    return int((time.time() - seconds_ago) * 1000000) + CHROME_EPOCH_OFFSET_US


def make_fixture(root: Path):
    user_data = root / 'Google' / 'Chrome' / 'User Data'
    profile = user_data / 'Default'
    profile.mkdir(parents=True)
    (user_data / 'Local State').write_text(json.dumps(
        {'profile': {'info_cache': {'Default': {'name': 'Тестовый профиль'}}}}), encoding='utf-8')
    def url(i, name, address):
        return {'type': 'url', 'id': str(i), 'name': name, 'url': address,
                'date_added': str(chrome_time(3600))}
    bookmarks = {'version': 1, 'roots': {
        'bookmark_bar': {'type': 'folder', 'id': '1', 'name': 'Панель закладок', 'children': [
            url(10, 'Пример', 'https://example.com/'),
            url(11, 'Википедия', 'https://ru.wikipedia.org/'),
            {'type': 'folder', 'id': '12', 'name': 'Работа', 'children': [
                url(13, 'Документация', 'https://developer.mozilla.org/'),
                url(14, 'Хромиум', 'https://www.chromium.org/')]}]},
        'other': {'type': 'folder', 'id': '2', 'name': 'Другие закладки', 'children': [
            url(20, 'Новости', 'https://news.example.org/')]},
        'synced': {'type': 'folder', 'id': '3', 'name': 'Мобильные', 'children': []}}}
    (profile / 'Bookmarks').write_text(json.dumps(bookmarks, ensure_ascii=False), encoding='utf-8')
    with sqlite3.connect(profile / 'History') as db:
        db.execute('CREATE TABLE urls(id INTEGER PRIMARY KEY, url LONGVARCHAR, title LONGVARCHAR,'
                   ' visit_count INTEGER DEFAULT 0, typed_count INTEGER DEFAULT 0,'
                   ' last_visit_time INTEGER NOT NULL, hidden INTEGER DEFAULT 0)')
        db.execute('CREATE TABLE visits(id INTEGER PRIMARY KEY, url INTEGER, visit_time INTEGER)')
        for i in range(12):
            db.execute('INSERT INTO urls(url,title,visit_count,typed_count,last_visit_time) VALUES(?,?,?,?,?)',
                       (f'https://history{i}.example.net/page', f'Страница {i}', 3, 1, chrome_time(600 + i * 60)))
    with sqlite3.connect(profile / 'Web Data') as db:
        db.execute('CREATE TABLE autofill(name VARCHAR, value VARCHAR, value_lower VARCHAR,'
                   ' date_created INTEGER DEFAULT 0, date_last_used INTEGER DEFAULT 0, count INTEGER DEFAULT 1)')
        now = int(time.time())
        for name, value in [('email', 'test@example.com'), ('city', 'Екатеринбург'),
                            ('name', 'Тест Тестов'), ('phone', '+70000000000')]:
            db.execute('INSERT INTO autofill VALUES(?,?,?,?,?,1)', (name, value, value.lower(), now - 100, now - 10))
    files = root / 'files'
    files.mkdir()
    (files / 'bookmarks.html').write_text('''<!DOCTYPE NETSCAPE-Bookmark-file-1>
<META HTTP-EQUIV="Content-Type" CONTENT="text/html; charset=UTF-8">
<TITLE>Bookmarks</TITLE><H1>Bookmarks</H1>
<DL><p>
<DT><H3 PERSONAL_TOOLBAR_FOLDER="true">Bookmarks bar</H3>
<DL><p>
<DT><A HREF="https://html-one.example.com/">HTML один</A>
<DT><A HREF="https://html-two.example.com/">HTML два</A>
<DT><H3>Из файла</H3>
<DL><p>
<DT><A HREF="https://html-three.example.com/">HTML три</A>
</DL><p>
</DL><p>
</DL><p>
''', encoding='utf-8')
    (files / 'tabs.html').write_text('''<!DOCTYPE NETSCAPE-Bookmark-file-1>
<META HTTP-EQUIV="Content-Type" CONTENT="text/html; charset=UTF-8">
<TITLE>Tabs</TITLE><H1>Tabs</H1><DL><p>
<DT><A HREF="https://tab-one.example.com/">Вкладка 1</A>
<DT><A HREF="https://tab-two.example.com/">Вкладка 2</A>
</DL><p>
''', encoding='utf-8')
    (files / 'passwords.csv').write_text(
        'name,url,username,password,note\n'
        'example,https://login.example.com/,tester,Synthetic-1,\n'
        'example2,https://accounts.example.org/,tester2,Synthetic-2,\n', encoding='utf-8')
    return files


class DevTools:
    """A minimal DevTools websocket client (text frames only)."""

    def __init__(self, ws_url):
        host_port, path = ws_url[len('ws://'):].split('/', 1)
        host, port = host_port.split(':')
        self.sock = socket.create_connection((host, int(port)), timeout=60)
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall((f'GET /{path} HTTP/1.1\r\nHost: {host_port}\r\nUpgrade: websocket\r\n'
                           f'Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\n'
                           'Sec-WebSocket-Version: 13\r\n\r\n').encode())
        response = b''
        while b'\r\n\r\n' not in response:
            response += self.sock.recv(4096)
        if b' 101 ' not in response.split(b'\r\n')[0]:
            raise RuntimeError('DevTools handshake failed')
        self.buffer = response.split(b'\r\n\r\n', 1)[1]
        self.next_id = 0

    def _read(self, size):
        while len(self.buffer) < size:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise RuntimeError('DevTools connection closed')
            self.buffer += chunk
        data, self.buffer = self.buffer[:size], self.buffer[size:]
        return data

    def _frame(self):
        message = b''
        while True:
            head = self._read(2)
            fin, opcode, length = head[0] & 0x80, head[0] & 0x0F, head[1] & 0x7F
            if length == 126:
                length = struct.unpack('>H', self._read(2))[0]
            elif length == 127:
                length = struct.unpack('>Q', self._read(8))[0]
            payload = self._read(length)
            if opcode == 8:
                raise RuntimeError('DevTools connection closed')
            if opcode in (0, 1):
                message += payload
                if fin:
                    return message.decode('utf-8')

    def call(self, method, **params):
        self.next_id += 1
        data = json.dumps({'id': self.next_id, 'method': method, 'params': params}).encode()
        mask = os.urandom(4)
        header = bytes([0x81])
        if len(data) < 126:
            header += bytes([0x80 | len(data)])
        elif len(data) < 65536:
            header += bytes([0x80 | 126]) + struct.pack('>H', len(data))
        else:
            header += bytes([0x80 | 127]) + struct.pack('>Q', len(data))
        self.sock.sendall(header + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))
        while True:
            reply = json.loads(self._frame())
            if reply.get('id') == self.next_id:
                if 'error' in reply:
                    raise RuntimeError(reply['error'])
                return reply['result']

    def evaluate(self, expression):
        result = self.call('Runtime.evaluate', expression=expression, awaitPromise=True,
                           returnByValue=True, timeout=120000)
        if 'exceptionDetails' in result:
            raise RuntimeError(result['exceptionDetails'].get('exception', {}).get('description')
                               or result['exceptionDetails'].get('text'))
        return result['result'].get('value')


REQUEST = '''(action,payload)=>new Promise((resolve,reject)=>window.aruniQuery({
  request:JSON.stringify({action,payload}),persistent:false,
  onSuccess:v=>resolve(v?JSON.parse(v):null),onFailure:(_,m)=>reject(new Error(m))}))'''


def native(dt, action, payload=None):
    return dt.evaluate(f'({REQUEST})({json.dumps(action)},{json.dumps(payload)})')


def fixture_source(dt):
    # Another page (onboarding, Settings) may refresh the catalog, which
    # invalidates earlier tokens, so take a fresh one for each request.
    catalog = native(dt, 'browser.import.catalog')
    return catalog, catalog[0]['profiles'][0]['id']


def run_with_progress(dt, payload):
    """Starts a run, polls progress while it works and returns (result, samples)."""
    dt.evaluate(f'''window.__importRun=({REQUEST})('browser.import.run',{json.dumps(payload)})
      .then(v=>window.__importResult=v,e=>window.__importResult={{status:'error',message:e.message}});
      window.__importResult=null;true''')
    samples = []
    for _ in range(600):
        samples.append(native(dt, 'browser.import.progress'))
        result = dt.evaluate('window.__importResult')
        if result:
            return result, samples
        time.sleep(0.1)
    raise RuntimeError('Import did not finish in 60 s')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('chrome')
    parser.add_argument('--port', type=int, default=9347)
    parser.add_argument('--keep', action='store_true', help='keep the browser and fixture for manual checks')
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix='aruni-import-test-'))
    fixture, profile_dir = root / 'fixture', root / 'profile'
    files = make_fixture(fixture)
    env = dict(os.environ, ARUNI_IMPORT_TEST_ROOT=str(fixture))
    browser = subprocess.Popen([args.chrome, f'--user-data-dir={profile_dir}',
                                f'--remote-debugging-port={args.port}', '--no-first-run',
                                '--window-position=-32000,-32000', '--window-size=1100,800',
                                '--disable-features=CalculateNativeWinOcclusion',
                                '--disable-backgrounding-occluded-windows'], env=env)
    checks, failures = [], []
    def check(name, condition, detail=''):
        checks.append(name)
        if not condition:
            failures.append(f'{name}: {detail}')
        print(('PASS ' if condition else 'FAIL ') + name + ('' if condition else f' — {detail!r}'))
    try:
        target = None
        for _ in range(100):
            try:
                targets = json.load(urllib.request.urlopen(f'http://127.0.0.1:{args.port}/json', timeout=2))
                target = next((t for t in targets if 'webui-browser' in t.get('url', '')), None)
                if target:
                    break
            except OSError:
                pass
            time.sleep(0.3)
        if not target:
            raise RuntimeError('The Aruni window did not appear')
        dt = DevTools(target['webSocketDebuggerUrl'])
        for _ in range(100):
            if dt.evaluate('typeof window.aruniQuery==="function"'):
                break
            time.sleep(0.2)
        state = native(dt, 'browser.state.get')
        target_id = state['activeProfileId']
        time.sleep(3)  # let onboarding finish its own catalog request
        catalog, source = fixture_source(dt)
        names = [(b['browser'], p['name']) for b in catalog for p in b['profiles']]
        check('catalog lists only the fixture', names == [('Chrome', 'Тестовый профиль')], names)
        caps = native(dt, 'browser.import.capabilities', {'source': source})
        check('bookmark count', caps['bookmarks'] == {'status': 'available', 'count': 5}
              or (caps['bookmarks'].get('count') == 5), caps['bookmarks'])
        check('history count', caps['history'].get('count') == 12, caps['history'])
        check('autofill count', caps['autofill'].get('count') == 4, caps['autofill'])
        check('tabs not found', caps['tabs'].get('status') == 'not_found', caps['tabs'])
        # A cleartext Chromium session with a normal window and no tabs.
        # Window creation during replay must run on Aruni's UI sequence.
        session = fixture / 'Google' / 'Chrome' / 'User Data' / 'Default' / 'Current Session'
        session.write_bytes(b'SNSS' + struct.pack('<IHBii', 1, 9, 9, 1, 0))
        caps = native(dt, 'browser.import.capabilities', {'source': source})
        check('session window replay', caps['tabs'] == {'status': 'not_found', 'count': 0},
              caps['tabs'])
        check('passwords need CSV', caps['passwords'].get('status') == 'csv', caps['passwords'])
        check('browser not running', caps.get('running') is False, caps.get('running'))
        csv = native(dt, 'browser.import.file', {'kind': 'passwords', 'path': str(files / 'passwords.csv')})
        source = fixture_source(dt)[1]
        payload = {'source': source, 'target': target_id, 'bookmarks': True, 'history': True,
                   'autofill': True, 'consent': True, 'passwordsFile': csv['id']}
        first, samples = run_with_progress(dt, payload)
        cats = first.get('categories', {})
        check('first run ok', first.get('status') == 'ok', first)
        check('first run bookmarks added', cats.get('bookmarks', {}).get('imported') == 5, cats.get('bookmarks'))
        check('first run history added', cats.get('history', {}).get('imported') == 12, cats.get('history'))
        check('first run autofill', cats.get('autofill', {}).get('imported') == 4, cats.get('autofill'))
        check('first run passwords from CSV', cats.get('passwords', {}).get('imported') == 2, cats.get('passwords'))
        check('progress was reported', any(s.get('categories') or s.get('running') for s in samples), samples[-3:])
        csv = native(dt, 'browser.import.file', {'kind': 'passwords', 'path': str(files / 'passwords.csv')})
        payload['passwordsFile'] = csv['id']
        payload['source'] = fixture_source(dt)[1]
        second, _ = run_with_progress(dt, payload)
        cats = second.get('categories', {})
        check('second run ok', second.get('status') == 'ok', second)
        check('second run bookmarks skipped', cats.get('bookmarks', {}).get('imported') == 0
              and cats.get('bookmarks', {}).get('skipped') == 5, cats.get('bookmarks'))
        check('second run history skipped', cats.get('history', {}).get('imported') == 0
              and cats.get('history', {}).get('skipped') == 12, cats.get('history'))
        check('second run passwords skipped', cats.get('passwords', {}).get('imported') == 0
              and cats.get('passwords', {}).get('skipped') == 2, cats.get('passwords'))
        html = native(dt, 'browser.import.file', {'kind': 'bookmarks', 'path': str(files / 'bookmarks.html')})
        result, _ = run_with_progress(dt, {'source': html['id'], 'target': target_id, 'bookmarks': True})
        check('HTML bookmarks added', result.get('categories', {}).get('bookmarks', {}).get('imported') == 3, result)
        html = native(dt, 'browser.import.file', {'kind': 'bookmarks', 'path': str(files / 'bookmarks.html')})
        result, _ = run_with_progress(dt, {'source': html['id'], 'target': target_id, 'bookmarks': True})
        check('HTML bookmarks skipped on repeat', result.get('categories', {}).get('bookmarks', {}).get('skipped') == 3, result)
        tabs = native(dt, 'browser.import.file', {'kind': 'tabs', 'path': str(files / 'tabs.html')})
        result, _ = run_with_progress(dt, {'source': tabs['id'], 'target': target_id, 'tabs': True})
        check('tabs opened', result.get('categories', {}).get('tabs', {}).get('imported') == 2, result)
        tabs = native(dt, 'browser.import.file', {'kind': 'tabs', 'path': str(files / 'tabs.html')})
        result, _ = run_with_progress(dt, {'source': tabs['id'], 'target': target_id, 'tabs': True})
        check('open tabs skipped on repeat', result.get('categories', {}).get('tabs', {}).get('skipped') == 2, result)
        (fixture / 'Google' / 'Chrome' / 'User Data' / 'lockfile').write_text('')
        source = fixture_source(dt)[1]
        caps = native(dt, 'browser.import.capabilities', {'source': source})
        check('lockfile reports a running browser', caps.get('running') is True, caps.get('running'))
        (fixture / 'Google' / 'Chrome' / 'User Data' / 'lockfile').unlink()
    finally:
        if not args.keep:
            browser.kill()
            browser.wait(timeout=30)
            # Child processes can hold the profile for a moment after the kill.
            for _ in range(20):
                time.sleep(0.5)
                shutil.rmtree(root, ignore_errors=True)
                if not root.exists():
                    break
        else:
            print('Kept:', root, 'pid', browser.pid)
    print(f'{len(checks) - len(failures)}/{len(checks)} checks passed')
    for failure in failures:
        print('  ', failure)
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
