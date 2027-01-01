"""Apply the Aruni source overlay to the exact pinned Chromium revision."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def digest(data):
    return hashlib.sha256(data).hexdigest()


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError(f"Expected exactly one upstream anchor: {before[:100]!r}")
    return text.replace(before, after, 1)


def component_versions():
    """Generate component versions from the actual source pins at build time."""
    def read(path):
        return (ROOT / path).read_text(encoding="utf-8-sig")

    def get(pattern, source):
        match = re.search(pattern, source, re.MULTILINE)
        if not match:
            raise ValueError(f"Missing component version: {pattern}")
        return match.group(1)

    cargo = read("adblock/Cargo.toml")
    notices = read("ui/third_party/notices/THIRD-PARTY.md")
    speech = read("ui/speech/README.md")
    translation = read("scripts/build-translation-runtime.py")
    vot = json.loads(read("ui/third_party/vot/UPSTREAM.json"))
    installer = json.loads(read("installer-core.json"))
    return [
        ["Aruni Adblock", get(r'^version\s*=\s*"([^"]+)"', cargo)],
        ["Adblock Engine", get(r'adblock\s*=\s*\{\s*version\s*=\s*"=([^"]+)"', cargo)],
        ["Whisper.cpp", get(r'Whisper\.cpp v([\d.]+)', speech)],
        ["Whisper Tiny", get(r'whisper\.cpp revision ([0-9a-f]{7})', speech)],
        ["Bergamot Translator", get(r'bergamot-translator-([\d.]+)\.tgz', translation)],
        ["Bergamot WASM", get(r'Embedded binary identifies itself as v([^\s;]+)', notices)],
        ["tinyld", get(r'tinyld-([\d.]+)\.tgz', translation)],
        ["qrcode-generator", get(r'QR generation: qrcode-generator ([\d.]+)', notices)],
        ["ZXing-WASM", get(r'\| zxing-wasm-([\d.]+)\.tgz', notices)],
        ["Tesseract.js", get(r'\| tesseract\.js-([\d.]+)\.tgz', notices)],
        ["Tesseract.js Core", get(r'\| tesseract\.js-core-([\d.]+)\.tgz', notices)],
        ["Tesseract data (EN)", get(r'\| tesseract\.js-data-eng-([\d.]+)\.tgz', notices)],
        ["Tesseract data (RU)", get(r'\| tesseract\.js-data-rus-([\d.]+)\.tgz', notices)],
        ["Voice Over Translation", vot["tag"]],
        ["Readability", "SHA-256 " + digest((ROOT / "ui/third_party/Readability.js").read_bytes())[:12]],
        ["Connect Installer Core", installer["commit"][:12]],
    ]


def plan(source):
    expected = json.loads((HERE / "upstream-files.json").read_text(encoding="utf-8"))
    previous = {}
    marker = source / "ARUNI-SOURCE.json"
    if marker.exists():
        previous = json.loads(marker.read_text(encoding="utf-8"))["files"]
        for name, sha in previous.items():
            if Path(name).is_absolute() or ".." in Path(name).parts:
                raise ValueError("Unsafe path in prior overlay manifest")
            if digest((source / name).read_bytes()) != sha:
                raise ValueError(f"Previously prepared source was edited: {name}")
    originals = {}
    for name, sha in expected.items():
        data = (source / name).read_bytes()
        # Git for Windows can materialize pristine text files with CRLF.
        # Accept the converted bytes only if they match the pinned digest.
        normalized = data.replace(b"\r\n", b"\n")
        if digest(data) != sha and digest(normalized) == sha:
            data = normalized
        if digest(data) != sha:
            if name not in previous:
                raise ValueError(f"Upstream file differs from lock: {name}")
            revision = json.loads((HERE / "source-lock.json").read_text(encoding="utf-8"))["chromium"]["revision"]
            data = subprocess.check_output(["git", "show", f"{revision}:{name}"], cwd=source)
            if digest(data) != sha:
                raise ValueError(f"Pristine git source differs from lock: {name}")
        if not name.endswith((".ico", ".png")):
            originals[name] = data.decode()
    writes = {}
    assets = {p.relative_to(ROOT / "ui").as_posix(): p.read_bytes()
              for p in sorted((ROOT / "ui").rglob("*")) if p.is_file()}
    # The downloaded Whisper model is installed as ui/speech/ggml-tiny.bin next to
    # Aruni.exe; it is not a WebUI resource and must not be packed into resources.pak.
    assets.pop("speech/ggml-tiny.bin", None)
    if "third_party/bergamot-runtime.js" not in assets:
        raise ValueError("Build the pinned Bergamot runtime before preparing Chromium sources")
    for p in (HERE / "ui").iterdir():
        if p.is_file():
            assets[p.name] = p.read_bytes()
    index = assets["index.html"].decode()
    index = replace_once(index, '<head>', '<head>\n  <base href="chrome://webui-browser/aruni/">\n'
        '  <script src="native-bridge.js"></script>\n'
        '  <link rel="stylesheet" href="host.css">')
    index = replace_once(index, '</body>',
        '  <script type="module" src="content-host.js"></script>\n'
        '  <script type="module" src="tab-drag.js"></script>\n'
        '  <script type="module" src="settings-surface.js"></script>\n'
        '  <script type="module" src="onboarding-surface.js"></script>\n</body>')
    index = replace_once(index, "script-src 'self' 'wasm-unsafe-eval'",
        "script-src 'self' chrome://resources 'wasm-unsafe-eval'")
    assets["index.html"] = index.encode()
    settings = assets["settings.js"].decode()
    settings = replace_once(settings, "const bundledComponentVersions = [];",
        "const bundledComponentVersions = " + json.dumps(component_versions(), ensure_ascii=True) + ";")
    settings = replace_once(settings, "{id:'updates',ru:'Обновления',en:'Updates'",
        "{id:'updates',ru:'О Aruni',en:'About Aruni'")
    settings = replace_once(settings, "tags:'chromium версия version'", "tags:'chromium версия version'")
    settings = replace_once(settings, "const host=el('div',undefined,'extensions-surface');host.id='extensionsSurface';n.append(host);",
        "const host=el('div',undefined,'extensions-surface');host.id='extensionsSurface';host.hidden=true;n.append(host);")
    settings = replace_once(settings, 'Режим разработчика» ниже', 'Режим разработчика» на странице установленных расширений')
    settings = replace_once(settings, 'enable Developer mode below', 'enable Developer mode on the installed extensions page')
    settings = replace_once(settings, '  function placeExtensions(page){',
        "  function placeExtensions(page){if(page)return invoke('extensions',{page}).catch(report);")
    settings = replace_once(settings,
        "editDomain(u.hostname.toLowerCase().replace(/\\.$/,''),blocking)",
        "editDomain(blocking?u.hostname.toLowerCase().replace(/\\.$/,''):u.origin,blocking)")
    assets["settings.js"] = settings.encode()
    settings_html = replace_once(assets["settings.html"].decode(),
        '<script src="aruni-bridge.js"></script>',
        '<script src="settings-host.js"></script><script src="aruni-bridge.js"></script>')
    assets["settings.html"] = settings_html.encode()
    settings_data = assets["settings-data.js"].decode()
    settings_data = replace_once(settings_data,
        'async function importData(){await window.aruniBrowserImport.open();}',
        "async function importData(){await ui.flush();await window.aruniBrowserImport.open();}")
    settings_data = replace_once(settings_data, '  async function passwords(){',
        '''  async function refreshPasswords(ready){
    for(let attempt=0;attempt<30;attempt++){
      const entries=await api.getPasswords();
      if(ready(entries))return entries;
      await new Promise(resolve=>setTimeout(resolve,100));
    }
    throw Error(t('Список паролей ещё обновляется. Откройте менеджер заново.',
      'The password list is still updating. Reopen the manager.'));
  }
  async function passwords(){await ui.flush();''')
    settings_data = replace_once(settings_data,
        'rows=await api.removePassword(item.id);draw();',
        'await api.removePassword(item.id);'
        'rows=await refreshPasswords(list=>!list.some(row=>row.id===item.id));draw();')
    settings_data = replace_once(settings_data,
        '''if(rows.some(p=>p.origin===site.origin&&p.username===username.n.value)&&!confirm(t('Обновить пароль существующей записи?','Update the existing password?')))return;rows=await api.addPassword({origin:site.origin,username:username.n.value,password:secret.n.value});secret.n.value='';draw();''',
        '''const login=username.n.value,existing=rows.find(p=>p.origin===site.origin&&p.username===login);
      if(existing&&!confirm(t('Обновить пароль существующей записи?','Update the existing password?')))return;
      try{await api.addPassword({origin:site.origin,username:login,password:secret.n.value,expectedId:existing?.id});}
      finally{secret.n.value='';}
      rows=await refreshPasswords(list=>list.some(row=>row.origin===site.origin&&row.username===login));draw();''')
    settings_data = replace_once(settings_data,
        "value.value=await api.revealPassword(item.id);value.type='text';",
        "const text=await api.revealPassword(item.id);"
        "if(!value.isConnected||!document.getElementById('actionDialog').open)return;"
        "value.value=text;value.type='text';")
    assets["settings-data.js"] = settings_data.encode()
    assets["onboarding.html"] = replace_once(assets["onboarding.html"].decode(),
        '<script defer src="onboarding.js"></script>',
        '<script defer src="onboarding-host.js"></script><script defer src="onboarding.js"></script>').encode()
    onboarding = replace_once(assets["onboarding.js"].decode(),
        "let flow={},sources=[],busy=false",
        "let flow={},sources=[],sourceCatalog=null,busy=false")
    onboarding = replace_once(onboarding,
        "flow=state.flow;sources=state.sources;activeProfileId=state.activeProfileId;",
        "flow=state.flow;activeProfileId=state.activeProfileId;"
        "sourceCatalog=await request('browser.import.catalog');"
        "sources=sourceCatalog.flatMap(browser=>browser.profiles.map(profile=>({...profile,browser:browser.browser})));")
    onboarding = replace_once(onboarding,
        "browserImport:(action,payload)=>request('browser.import.'+action,payload)",
        """browserImport:(action,payload)=>{
          if(action==='catalog'&&sourceCatalog){
            const catalog=sourceCatalog;
            sourceCatalog=null;
            return Promise.resolve(catalog);
          }
          return request('browser.import.'+action,payload);
        }""")
    assets["onboarding.js"] = onboarding.encode()
    history = replace_once(assets["history.html"].decode(), "script-src 'self';",
                           "script-src 'self' chrome://resources;")
    history = replace_once(history, '<script src="history.js"></script>',
                           '<script type="module" src="history-native.js"></script>')
    assets["history.html"] = history.encode()
    assets["history.js"] = replace_once(assets["history.js"].decode(), "window.aruniQuery(",
                                        "window.aruniHistoryRequest(").encode()
    history_script = replace_once(assets["history.js"].decode(),
        "Aruni пока не сохраняет автозаполнение форм. Сохранённые пароли не удаляются.",
        "Сохранённые пароли и данные автозаполнения не удаляются.")
    assets["history.js"] = replace_once(history_script,
        "Aruni does not yet store form autofill data. Saved passwords are preserved.",
        "Saved passwords and autofill data are preserved.").encode()
    home = replace_once(assets["home.html"].decode(), "script-src 'self';",
                        "script-src 'self' chrome://resources;")
    home = replace_once(home, '<script defer src="home-i18n.js"></script>'
                             '<script defer src="home.js"></script>',
                             '<script type="module" src="home-native.js"></script>')
    home = re.sub(r'(src|href)="([A-Za-z0-9][A-Za-z0-9_./-]*)"', r'\1="/aruni/\2"', home)
    assets["home.html"] = home.encode()
    home_script = replace_once(assets["home.js"].decode(), "window.aruniQuery(",
                               "window.aruniHomeRequest(")
    home_script = replace_once(home_script, "const source='providers/", "const source='/aruni/providers/")
    assets["home.js"] = home_script.encode()
    bridge = assets["aruni-bridge.js"].decode()
    start = bridge.index("    changeBookmark: async data => {")
    end = bridge.index("    toggleSidebar:", start)
    bridge = bridge[:start] + (
        '    changeBookmark: data => invoke("browser.bookmarks.change", data),\n'
    ) + bridge[end:]
    bridge = replace_once(bridge,
        'setRightPanel: width => invoke("browser.setRightPanel", width),',
        'setRightPanel: () => Promise.resolve(), // Webium follows panel geometry in host.css.')
    bridge = replace_once(bridge.replace("\r\n", "\n"),
        '        await invoke("browser.shell.motion",300);\n'
        '        if(epoch!==overviewEpoch)return;\n', '')
    bridge = replace_once(bridge, 'setBookmarksAuto: value => invoke("browser.bookmarks.auto", value),',
        'setBookmarksAuto: value => invoke("browser.bookmarks.auto", value),\n'
        '    prewarmOverviewThumbnails: () => invoke("browser.overview.prewarm"),')
    bridge = replace_once(bridge, '      return invoke("browser.popover", popovers.size > 0);',
                          '      return Promise.resolve();')
    bridge = replace_once(bridge,
        'openSettingsWindow: section => invoke("browser.settings.openWindow",section||null),',
        'openSettingsWindow: section => {\n'
        '      const open = window.aruniOpenSettingsSurface ?? window.parent.aruniOpenSettingsSurface;\n'
        '      return open ? Promise.resolve(open(section)) : invoke("browser.settings.openWindow",section||null);\n'
        '    },')
    bridge = replace_once(bridge,
        '    translationCache: (operation,sha256) => invoke("browser.translate.cache."+operation,{sha256}),\n', '')
    bridge = replace_once(bridge, '    getBookmarks: () => invoke("browser.bookmarks.get"),',
        '    getBookmarks: () => invoke("browser.bookmarks.get"),\n'
        '    importBookmarks: (rows, profile) => invoke("browser.bookmarks.import", {rows, profile}),')
    bridge = replace_once(bridge, '    toolbarMenu: () => invoke("window.toolbarMenu"),',
        '''    toolbarMenu: async (x,y) => {
      const shell = window.browserShell;
      const settings = await shell.getSettings();
      const en = settings.language === "en";
      const command = await shell.showMenu([
        {command:1,label:en?"Settings":"Настройки"},
        {command:2,label:en?"Downloads":"Загрузки"},
        {command:5,label:en?"History":"История",accelerator:"Ctrl+H"},
        {command:6,label:en?"Clear browsing data…":"Очистить данные браузера…",accelerator:"Ctrl+Shift+Delete"},
        {command:9,label:en?"Recognize text in a region…":"Распознать текст в области…"},
        {type:"separator"},
        {command:3,label:en?"New tab":"Новая вкладка"},
        {command:7,label:en?"New window":"Новое окно",accelerator:"Ctrl+N"},
        {command:4,label:en?"New incognito tab":"Новая вкладка инкогнито"},
      ],x,y);
      if(command===1)return shell.openSettingsWindow();
      if(command===2)return emit("openDownloads");
      if(command===3)return shell.newTab();
      if(command===7)return invoke("browser.newWindow");
      if(command===9)return invoke("browser.vision.capture");
      if(command===4)return shell.newIncognito();
      if(command===5||command===6)return shell.openHistory(command===6);
    },''')
    bridge = replace_once(bridge,
        '    updateTabDropLayout: layout => invoke("browser.tabDrag.layout",layout),\n'
        '    startWindowTabDrag: (id,layout) => invoke("browser.tabDrag.begin",{id,layout}),\n'
        '    onTabDragMoved: callback => subscribe("tabDragMoved",callback),',
        '    detachTab: id => invoke("browser.detachTab", id),')
    assets["aruni-bridge.js"] = bridge.encode()
    renderer = replace_once(assets["renderer.js"].decode(),
        'window.browserShell.toolbarMenu();',
        'window.browserShell.toolbarMenu(event.clientX,event.clientY);')
    # The Webium drag service owns capture and cross-window migration.
    renderer = replace_once(renderer,
        "for(const strip of [tabStrip,classicPinnedTabs,$('#compactTabFlow')])enableTabReordering(strip);",
        "")
    assets["renderer.js"] = renderer.encode()
    assets["translation-service.js"] = replace_once(assets["translation-service.js"].decode(),
        "bytes=response instanceof ArrayBuffer?response:response.buffer;",
        "bytes=Uint8Array.fromBase64(response).buffer;").encode()
    assets["reader-safe.js"] = replace_once(assets["reader-safe.js"].decode(),
        'template.innerHTML = String(html).slice(0, 1000000);',
        'template.setHTML(String(html).slice(0, 1000000), {sanitizer: {}});').encode()
    site_reader = assets["site-reader.js"].decode().replace("\r\n", "\n")
    site_reader = replace_once(site_reader, '        const blocking = site.rules.blocking,',
        '        if (site.rules.blocking) {\n        const blocking = site.rules.blocking,')
    site_reader = replace_once(site_reader,
        '      }\n    }\n    if (focusedLabel)', '        }\n      }\n    }\n    if (focusedLabel)')
    assets["site-reader.js"] = site_reader.encode()
    renderer = replace_once(assets["renderer.js"].decode(),
        'data-url="${esc(x.url)}">${fav(x)}<span>',
        'data-url="${esc(x.url)}"${x.source==="tab"?` data-tab-id="${Number(x.tabId)}"`:""}>${fav(x)||(/^https?:/.test(x.url||"")?`<img class="favicon" src="chrome://favicon2/?size=16&amp;scaleFactor=2x&amp;allowGoogleServerFallback=0&amp;pageUrl=${encodeURIComponent(x.url)}" alt="">`:"")}<span>')
    renderer = replace_once(renderer, 'window.browserShell.navigate(b.dataset.url);hideSuggestions(box);',
        'if(b.dataset.tabId)window.browserShell.switchTab(Number(b.dataset.tabId));'
        'else window.browserShell.navigate(b.dataset.url);hideSuggestions(box);')
    renderer, home_checks = re.subn(r"(?:state\.page\?\.url|x\.url)==='aruni://home'",
        lambda match: "state.page?.aruniHome" if match.group().startswith("state") else "x.aruniHome",
        renderer)
    if home_checks != 7:
        raise ValueError("Unexpected Home address tests in renderer.js")
    assets["renderer.js"] = renderer.encode()
    navigation = assets["navigation.js"].decode().replace("\r\n", "\n")
    for before, after in (
        ("if(nativeBookmarks){sort='manual';await change({kind:'move',id,parentId:folder});return;}\n"
         "    await persist(rows.map(r=>r.id===id?{...r,parentId:folder,order:rows.length}:r));",
         "sort='manual';await change({kind:'move',id,parentId:folder});"),
        ("if(nativeBookmarks){\n      if(descendants(id)", "if(descendants(id)"),
        ("return nativeBookmarks?change({kind:'remove',id:row.id}):persist(rows.filter(r=>!ids.has(r.id)));",
         "return change({kind:'remove',id:row.id});"),
        ("if(nativeBookmarks){\n          if(Number(select.value)", "{\n          if(Number(select.value)"),
        ("}else await persist(mark?rows.map(r=>r.id===mark.id?next:r):[...rows,next],profile);", "}"),
    ):
        navigation = replace_once(navigation, before, after)
    start = navigation.index("      return;\n    }const moving=rows.find")
    end = navigation.index("\n  async function context(", start)
    navigation = navigation[:start] + "  }" + navigation[end:]
    assets["navigation.js"] = navigation.encode()
    # These pinned templates use semicolon-delimited assignments. Use Blink's
    # safe HTML setter in the privileged shell, retaining markup and attributes
    # that its sanitizer permits. Do not install a permissive Trusted Types policy.
    for name, count in {"renderer.js": 8, "navigation.js": 6, "home.js": 1,
                        "settings-icons.js": 1, "translation-ui.js": 1}.items():
        script, replaced = re.subn(
            r"([\w$]+)\.innerHTML\s*=\s*([^;]+);",
            r"\1.setHTML(\2, {sanitizer: {}});", assets[name].decode())
        if replaced != count or re.search(r"\.innerHTML\s*=", script):
            raise ValueError(f"Unexpected HTML assignments in {name}")
        assets[name] = script.encode()
    # Tesseract loads only the packaged worker and core in the trusted shell.
    vision = "third_party/vision/"
    browser_runtime = vision + "tesseract.min.js"
    assets[browser_runtime] = replace_once(
        assets[browser_runtime].decode(), "new Worker(e);return r",
        "new Worker(globalThis.aruniVisionScriptPolicy?.createScriptURL(e)??e);return r").encode()
    worker_runtime = vision + "tesseract-worker.min.js"
    assets[worker_runtime] = replace_once(
        assets[worker_runtime].decode(), "r.g.importScripts(l),void 0",
        "r.g.importScripts((globalThis.aruniVisionCorePolicy??=globalThis.trustedTypes?.createPolicy("
        "'aruni-vision-core',{createScriptURL:u=>{if(u!==new URL('tesseract-core-lstm.wasm.js',"
        "location.href).href)throw new TypeError('Blocked OCR core URL');return u;}}))"
        "?.createScriptURL(l)??l),void 0").encode()
    # Tesseract reads in-memory language bytes from .data but its initializer
    # must pass the corresponding .code to the native engine, not the bytes.
    assets[worker_runtime] = replace_once(
        assets[worker_runtime].decode(), 'return"string"==typeof t?t:t.data})).join("+")',
        'return"string"==typeof t?t:t.code})).join("+")').encode()
    resource_dir = "chrome/browser/resources/webui_browser/"
    for name, data in assets.items():
        if not re.fullmatch(r"[A-Za-z0-9_./-]+", name):
            raise ValueError(f"Unsafe resource path: {name}")
        destination = resource_dir + "aruni/" + name
        if (source / destination).exists() and destination not in previous:
            raise ValueError(f"Refusing to replace untracked resource: {destination}")
        writes[destination] = data
    name = resource_dir + "BUILD.gn"
    text = replace_once(originals[name], 'import("//ui/webui/resources/tools/build_webui.gni")',
        'import("//ui/webui/resources/tools/build_webui.gni")\n'
        'import("//ui/webui/resources/tools/generate_grd.gni")')
    text = replace_once(text, 'build_webui("build") {',
        'generate_grd("aruni_resources") {\n'
        '  grd_prefix = "webui_browser"\n'
        '  out_grd = "$target_gen_dir/aruni_resources.grdp"\n'
        '  input_files_base_dir = rebase_path(".", "//")\n'
        '  input_files = [\n' +
        ''.join(f'    "aruni/{path}",\n' for path in sorted(assets)) +
        '  ]\n}\n\n'
        'build_webui("build") {\n'
        '  extra_grdp_deps = [ ":aruni_resources" ]\n'
        '  extra_grdp_files = [ "$target_gen_dir/aruni_resources.grdp" ]')
    writes[name] = text.encode()
    # The Aruni shell adds ~200 files to the webui_browser resources .grd;
    # upstream allocates only 80 include IDs for it (GRIT IdRangeOverflow).
    name = "tools/gritsettings/resource_ids.spec"
    writes[name] = replace_once(originals[name],
        '  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/webui_browser/resources.grd": {\n'
        '    "META": {"sizes": {"includes": [80]}},',
        '  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/webui_browser/resources.grd": {\n'
        '    "META": {"sizes": {"includes": [400]}},').encode()
    native_dir = "chrome/browser/ui/webui_browser/"
    history_dir = "chrome/browser/ui/webui/history/"
    home_dir = "chrome/browser/ui/webui/new_tab_page/"
    for path in (HERE / "native").iterdir():
        if path.suffix not in (".cc", ".h"):
            continue
        directory = native_dir
        if path.name.startswith("aruni_adblock_"):
            directory = "chrome/browser/net/"
        if path.name.startswith("aruni_history_"):
            directory = history_dir
        if path.name.startswith("aruni_home_"):
            directory = home_dir
        writes[directory + path.name] = path.read_bytes()
    menu_path = "chrome/browser/renderer_context_menu/render_view_context_menu.cc"
    text = originals[menu_path]
    menu_header = '#include "chrome/browser/renderer_context_menu/render_view_context_menu.h"'
    text = replace_once(text, menu_header, menu_header +
        '\n#if defined(_WIN32)\n#include "chrome/browser/ui/webui_browser/aruni_vision_context.h"\n#endif')
    anchor = '  MaybeAppendGlicSmartSuggestionItem();'
    text = replace_once(text, anchor, anchor + '''
#if BUILDFLAG(IS_WIN)
  if (auto* vision = aruni::VisionContext::Get(embedder_web_contents_)) {
    using Cmd = aruni::VisionCommand;
    const auto item = [&](Cmd id, const char16_t* ru, const char16_t* en) {
      menu_model_.AddItem(static_cast<int>(id), vision->english ? en : ru);
    };
    if (params_.link_url.SchemeIsHTTPOrHTTPS() && !params_.link_url.has_username() &&
        !params_.link_url.has_password()) {
      item(Cmd::kLinkQR, u"Создать QR-код ссылки", u"Create link QR code");
    }
    if (!params_.is_editable && !params_.selection_text.empty()) {
      item(Cmd::kSelectionQR, u"Создать QR-код из текста", u"Create text QR code");
    }
    if (params_.media_type == ContextMenuDataMediaType::kImage &&
        params_.has_image_contents && params_.src_url.is_valid()) {
      item(Cmd::kReadQR, u"Распознать QR-коды", u"Read QR codes");
      item(Cmd::kReadText, u"Распознать текст на изображении", u"Recognize text in image");
    }
    if (!params_.is_editable) {
      item(Cmd::kReadRegion, u"Распознать текст в области…", u"Recognize text in region…");
    }
    menu_model_.AddSeparator(ui::NORMAL_SEPARATOR);
  }
#endif''')
    anchor = 'bool RenderViewContextMenu::IsCommandIdEnabled(int id) const {'
    text = replace_once(text, anchor, anchor + '''
#if BUILDFLAG(IS_WIN)
  if (id >= static_cast<int>(aruni::VisionCommand::kLinkQR) &&
      id <= static_cast<int>(aruni::VisionCommand::kReadRegion)) {
    return aruni::VisionContext::Get(embedder_web_contents_) != nullptr;
  }
#endif''')
    anchor = '  command_executed_ = true;\n\n  // Process extension menu items.'
    text = replace_once(text, anchor, '''  command_executed_ = true;
#if BUILDFLAG(IS_WIN)
  if (id >= static_cast<int>(aruni::VisionCommand::kLinkQR) &&
      id <= static_cast<int>(aruni::VisionCommand::kReadRegion)) {
    if (auto* vision = aruni::VisionContext::Get(embedder_web_contents_)) {
      if (auto* frame = GetRenderFrameHost()) {
        vision->action.Run(static_cast<aruni::VisionCommand>(id),
                           frame->GetWeakDocumentPtr(), params_.selection_text,
                           id == static_cast<int>(aruni::VisionCommand::kLinkQR)
                               ? params_.link_url : params_.src_url);
      }
    }
    return;
  }
#endif

  // Process extension menu items.''')
    for signature in ('void RenderViewContextMenu::RecordUsedItem(int id) {',
                      'void RenderViewContextMenu::RecordShownItem(int id, bool is_submenu) {'):
        text = replace_once(text, signature, signature + '''
#if BUILDFLAG(IS_WIN)
  if (id >= static_cast<int>(aruni::VisionCommand::kLinkQR) &&
      id <= static_cast<int>(aruni::VisionCommand::kReadRegion)) return;
#endif''')
    writes[menu_path] = text.encode()
    version = (HERE / "VERSION").read_text(encoding="utf-8").strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError(f"Invalid Aruni version: {version!r}")
    writes[native_dir + "aruni_version.h"] = (
        '#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VERSION_H_\n'
        '#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VERSION_H_\n\n'
        f'inline constexpr char kAruniVersion[] = "{version}";\n\n'
        '#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VERSION_H_\n'
    ).encode()
    name = "chrome/browser/profiles/profile_impl.cc"
    writes[name] = replace_once(originals[name],
        "  if (GetPrefs()->GetBoolean(prefs::kHomePageIsNewTabPage))",
        """#if BUILDFLAG(IS_WIN)
  // Both the native Home command and the Aruni toolbar use the saved mode.
  const auto* profile_prefs = GetPrefs();
  if (!profile_prefs->IsManagedPreference(prefs::kHomePage) &&
      !profile_prefs->IsManagedPreference(prefs::kHomePageIsNewTabPage)) {
    const auto& settings = profile_prefs->GetDict("aruni.settings").empty()
        ? profile_prefs->GetDict("soulu.settings")
        : profile_prefs->GetDict("aruni.settings");
    const auto* mode = settings.FindString("homeMode");
    if (mode && *mode == "blank") {
      return GURL("about:blank");
    }
    if (mode && *mode == "custom") {
      if (const auto* address = settings.FindString("homeUrl")) {
        const GURL custom_url(*address);
        if (custom_url.is_valid() && custom_url.SchemeIsHTTPOrHTTPS() && !custom_url.has_username() &&
            !custom_url.has_password()) {
          return custom_url;
        }
      }
    }
    if (mode) {
      return chrome::ChromeUINewTabURLAsGURL();
    }
  }
#endif
  if (GetPrefs()->GetBoolean(prefs::kHomePageIsNewTabPage))""").encode()
    name = native_dir + "BUILD.gn"
    text = replace_once(originals[name], 'source_set("impl") {\n  sources = [',
        'source_set("aruni_hooks") {\n'
        '  public = [\n'
        '    "aruni_mcp_host.h",\n'
        '    "aruni_mcp_policy.h",\n'
        '    "aruni_mcp_throttle.h",\n'
        '    "aruni_permission_prompt.h",\n'
        '  ]\n'
        '  public_deps = [\n'
        '    "//base",\n'
        '    "//components/permissions",\n'
        '  ]\n'
        '}\n\n'
        'source_set("impl") {\n  sources = [\n    "aruni_permission_prompt.cc",\n    "aruni_permission_prompt.h",\n'
        '    "aruni_version.h",\n    "aruni_message_handler.cc",\n    "aruni_message_handler.h",\n'
        '    "aruni_mcp_policy.cc",\n    "aruni_mcp_policy.h",\n'
        '    "aruni_mcp_host.cc",\n    "aruni_mcp_host.h",\n'
        '    "aruni_mcp_server.cc",\n    "aruni_mcp_server.h",\n'
        '    "aruni_mcp_audit.cc",\n    "aruni_mcp_audit.h",\n'
        '    "aruni_mcp_throttle.cc",\n    "aruni_mcp_throttle.h",')
    text = replace_once(text, '  if (is_mac) {\n    sources += [ "webui_browser_window_mac.mm" ]\n  }',
        '  if (is_win) {\n'
        '    sources += [\n'
        '      "aruni_menu_win.cc",\n      "aruni_menu_win.h",\n'
        '      "aruni_video_network.cc",\n      "aruni_video_network.h",\n'
        '      "aruni_vpn_controls_win.cc",\n      "aruni_vpn_controls_win.h",\n'
        '      "aruni_vpn_host_win.cc",\n      "aruni_vpn_host_win.h",\n'
        '    ]\n    libs = [ "dwmapi.lib", "oleacc.lib", "shcore.lib" ]\n  }\n\n'
        '  if (is_mac) {\n    sources += [ "webui_browser_window_mac.mm" ]\n  }')
    text = replace_once(text, '    "//chrome/browser/app_mode",',
        '    ":aruni_hooks",\n'
        '    "//base/version_info",\n    "//base:i18n",\n    "//chrome/app:command_ids",\n'
        '    "//chrome/browser:browser_process",\n'
        '    "//chrome/browser/app_mode",\n'
        '    "//chrome/browser/lifetime",\n'
        '    "//chrome/browser/profiles:profile_util",\n'
        '    "//chrome/browser/ui/navigator",')
    text = replace_once(text, '    "//chrome/browser/ui/navigator",',
        '    "//chrome/browser/ui/navigator",\n    "//chrome/browser/ui/thumbnails",')
    text = replace_once(text, '    "//components/omnibox/browser:vector_icons",',
        '    "//components/omnibox/browser:vector_icons",\n'
        '    "//chrome/browser/net",\n    "//chrome/browser/net:impl",\n    "//chrome/browser/download",\n'
        '    "//components/bookmarks/browser",\n    "//components/download/content/public",\n'
        '    "//components/favicon/content",\n'
        '    "//components/find_in_page",\n'
        '    "//components/permissions",\n'
        '    "//chrome/browser/content_settings:content_settings_factory",\n'
        '    "//components/content_settings/core/browser",\n'
        '    "//chrome/browser/autocomplete",\n    "//components/omnibox/browser",\n'
        '    "//chrome/browser/search_engines",\n    "//components/search_engines",\n'
        '    "//chrome/browser/ssl",\n'
        '    "//chrome/common:constants",\n'
        '    "//chrome/browser:primitives",\n'
        '    "//chrome/browser/prefs:util",\n'
        '    "//chrome/browser/reading_list",\n    "//components/reading_list/core",\n'
        '    "//chrome/browser/ui/select_file_policy",\n    "//ui/shell_dialogs",\n'
        '    "//ui/base/clipboard",\n'
        '    "//components/performance_manager",\n'
        '    "//extensions/browser",\n    "//extensions/common",\n'
        '    "//chrome/browser/extensions/api/passwords_private",\n'
        '    "//chrome/browser/importer",\n'
        '    "//chrome/browser/profiles/keep_alive",\n'
        '    "//components/password_manager/core/browser/import:importer",\n'
        '    "//components/password_manager/core/browser/ui:credential_ui_entry",\n'
        '    "//components/user_data_importer/common",\n'
        '    "//components/user_data_importer/content",\n'
        '    "//components/user_data_importer/utility:bookmarks",\n'
        '    "//components/sessions",\n'
        '    "//sql",\n'
        '    "//crypto",\n'
        '    "//components/autofill/core/browser",\n'
        '    "//components/autofill/core/common",\n'
        '    "//chrome/browser/history",\n    "//components/history/core/browser",\n'
        '    "//components/history/core/common",\n'
        '    "//components/os_crypt/async/browser",\n    "//components/os_crypt/async/common",\n'
        '    "//components/prefs",\n    "//components/proxy_config",\n'
        '    "//components/url_formatter",\n    "//components/zoom",\n    "//net",\n'
        '    "//components/viz/common",\n    "//components/browser_apis/tab_strip/types",\n'
        '    "//services/network/public/cpp",\n    "//skia",\n    "//ui/gfx",\n    "//ui/gfx/codec",\n    "//ui/native_theme",\n'
        '    "//third_party/blink/public/mojom:mojom_platform",')
    writes[name] = text.encode()
    name = native_dir + "webui_browser_ui.cc"
    text = replace_once(originals[name], '#include <array>',
        '#include <array>\n#include "chrome/browser/ui/webui_browser/aruni_message_handler.h"')
    text = replace_once(text, '  browser_ = webui_browser_window->browser();',
        '  browser_ = webui_browser_window->browser();\n'
        '  web_ui->AddMessageHandler(std::make_unique<AruniMessageHandler>(browser_));')
    text = replace_once(text, '                              IDR_WEBUI_BROWSER_WEBUI_BROWSER_HTML);',
        '                              IDR_WEBUI_BROWSER_ARUNI_INDEX_HTML);')
    text = replace_once(text, '  source->AddResourcePaths(kTabStripApiResources);',
        '  source->AddFrameAncestor(GURL("chrome://webui-browser/"));\n'
        '  source->AddResourcePaths(kTabStripApiResources);')
    writes[name] = text.encode()
    # Scope docking to compatible, visible browser windows. Chromium's
    # Webium drag session is shared by regular and off-the-record windows.
    name = "components/browser_apis/tab_drag/adapters/tab_drag_window_adapter.h"
    writes[name] = replace_once(originals[name], "  virtual void Activate() = 0;",
        "  virtual void Activate() = 0;\n\n"
        "  virtual bool CanAttachTo(const TabDragWindowAdapter& target) const = 0;").encode()
    toy_adapter = "components/browser_apis/tab_drag/testing/toy_tab_drag_window_adapter"
    name = toy_adapter + ".h"
    writes[name] = replace_once(originals[name], "  bool activated() const",
        "  bool CanAttachTo(const TabDragWindowAdapter& target) const override;\n"
        "  bool activated() const").encode()
    name = toy_adapter + ".cc"
    writes[name] = replace_once(originals[name], "gfx::Rect ToyTabDragWindowAdapter::GetBoundsInScreen() const {",
        "bool ToyTabDragWindowAdapter::CanAttachTo(const TabDragWindowAdapter&) const {\n"
        "  return true;\n}\n\n"
        "gfx::Rect ToyTabDragWindowAdapter::GetBoundsInScreen() const {").encode()
    adapter = "chrome/browser/ui/tabs/tab_drag_api/desktop_tab_drag_impl/tab_drag_window_adapter_impl"
    name = adapter + ".h"
    writes[name] = replace_once(originals[name], "  void Activate() override;",
        "  void Activate() override;\n"
        "  bool CanAttachTo(const tabs_api::TabDragWindowAdapter& target) const override;").encode()
    name = adapter + ".cc"
    text = replace_once(originals[name], "void TabDragWindowAdapterImpl::Activate() {",
        """bool TabDragWindowAdapterImpl::CanAttachTo(
            const tabs_api::TabDragWindowAdapter& target) const {
          auto* browser = GlobalBrowserCollection::GetInstance()->FindBrowserWithWindow(
              target.GetNativeWindow());
          return browser && browser->GetProfile() == browser_window_->GetProfile() &&
                 browser->GetType() == BrowserWindowInterface::TYPE_NORMAL &&
                 browser->GetWindow()->IsVisible() && !browser->GetWindow()->IsMinimized();
        }

        void TabDragWindowAdapterImpl::Activate() {""".replace("\n        ", "\n"))
    text = replace_once(text, "views::Widget::MoveLoopEscapeBehavior::kHide",
        "views::Widget::MoveLoopEscapeBehavior::kDontHide")
    text = replace_once(text, "    std::unique_ptr<tabs::TabModel> detached_tab =",
        "    const bool pinned = source_model->IsTabPinned(index);\n"
        "    std::unique_ptr<tabs::TabModel> detached_tab =")
    writes[name] = replace_once(text, "    int add_types = AddTabTypes::ADD_NONE;",
        "    int add_types = pinned ? AddTabTypes::ADD_PINNED : AddTabTypes::ADD_NONE;").encode()
    name = "components/browser_apis/tab_drag/sessions/tab_drag_session.cc"
    text = replace_once(originals[name], "  if (!window) {\n    return false;\n  }",
        "  auto* source = registry()->Get(dragged_window_);\n"
        "  if (!window || !source || !source->CanAttachTo(*window)) {\n"
        "    return false;\n  }")
    text = replace_once(text, '  CHECK(target_id) << "Source window must have a registered drop target";',
        "  if (!target_id) {\n    return false;\n  }")
    text = replace_once(text, '  CHECK(bounds_opt) << "Active drop target must have cached bounds";',
        "  if (!bounds_opt || bounds_opt->IsEmpty()) {\n    return false;\n  }")
    text = replace_once(text, """  if (ShouldDragWholeWindow()) {
    StartWindowDrag(dragged_window_, params_.start_point);
  }""", """  if (ShouldDragWholeWindow()) {
    // The first event delivered by the toolbar can already be over another
    // window. Check it before starting a move loop that needs a later event.
    if (ShouldTearOff(params_.start_point)) {
      if (auto* target = FindReattachmentTargetAtPoint(params_.start_point)) {
        pending_reattachment_ = PendingReattachment{
            .window_id = target->window_id(),
            .target_id = target->id(),
            .screen_point = params_.start_point,
        };
        CompleteReattachment();
        return base::ok();
      }
    }
    StartWindowDrag(dragged_window_, params_.start_point);
  }""")
    writes[name] = text.encode()
    name = "chrome/common/chrome_features.cc"
    net_build = "chrome/browser/net/BUILD.gn"
    net_sources = replace_once(originals[net_build], '    "proxy_config_monitor.h",',
        '    "proxy_config_monitor.h",\n    "aruni_adblock_win.h",')
    net_sources = replace_once(net_sources, 'source_set("impl") {\n  sources = [',
        'source_set("impl") {\n  sources = []\n  if (is_win) {\n    sources += [ "aruni_adblock_win.cc" ]\n  }\n  sources += [')
    writes[net_build] = net_sources.encode()
    client = "chrome/browser/chrome_content_browser_client.cc"
    client_text = replace_once(originals[client], '#include "chrome/browser/net/profile_network_context_service.h"',
        '#if defined(_WIN32)\n#include "chrome/browser/net/aruni_adblock_win.h"\n#endif\n'
        '#include "chrome/browser/net/profile_network_context_service.h"')
    client_text = replace_once(client_text, '    bool is_for_network_service) {\n#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)',
        '    bool is_for_network_service) {\n#if BUILDFLAG(IS_WIN)\n'
        '  if (type == URLLoaderFactoryType::kDocumentSubResource && browser_context &&\n'
        '      isolation_info.top_frame_origin()) {\n'
        '    aruni::AddAdblockFactory(*Profile::FromBrowserContext(browser_context),\n'
        '                              *isolation_info.top_frame_origin(), factory_builder);\n'
        '  }\n#endif\n#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)')
    client_text = replace_once(client_text, '#include "chrome/browser/net/profile_network_context_service.h"',
        '#include "components/viz/common/switches.h"\n#include "chrome/browser/net/profile_network_context_service.h"')
    client_text = replace_once(client_text,
        '#include "chrome/browser/net/profile_network_context_service.h"',
        '#include "chrome/browser/ui/webui_browser/aruni_mcp_throttle.h"\n'
        '#include "chrome/browser/net/profile_network_context_service.h"')
    client_text = replace_once(client_text,
        'void ChromeContentBrowserClient::CreateThrottlesForNavigation(\n'
        '    content::NavigationThrottleRegistry& registry) {\n'
        '  CreateAndAddChromeThrottlesForNavigation(registry);\n'
        '}',
        'void ChromeContentBrowserClient::CreateThrottlesForNavigation(\n'
        '    content::NavigationThrottleRegistry& registry) {\n'
        '  CreateAndAddChromeThrottlesForNavigation(registry);\n'
        '  aruni::MaybeAddMcpNavigationThrottle(registry);\n'
        '}')
    name = "chrome/browser/file_select_helper.cc"
    chooser = replace_once(originals[name],
        '#include "chrome/browser/actor/tools/file_picker_interceptor.h"\n',
        '#include "chrome/browser/actor/tools/file_picker_interceptor.h"\n'
        '#include "chrome/browser/ui/webui_browser/aruni_mcp_host.h"\n')
    writes[name] = replace_once(chooser,
        '  if (actor::MaybeInterceptFileChooser(*render_frame_host, listener, params)) {\n'
        '    return;\n'
        '  }\n',
        '  if (actor::MaybeInterceptFileChooser(*render_frame_host, listener, params)) {\n'
        '    return;\n'
        '  }\n'
        '  if (aruni::MaybeInterceptAiFileChooser(render_frame_host, listener.get())) {\n'
        '    return;\n'
        '  }\n').encode()
    client_text = replace_once(client_text,
        'ChromeContentBrowserClient::CreateBrowserMainParts(bool is_integration_test) {\n',
        'ChromeContentBrowserClient::CreateBrowserMainParts(bool is_integration_test) {\n'
        '  // Aruni: the WebUI browser frame embeds the tab surface. With the default\n'
        '  // 4-frame surface sync deadline every tab-area resize (sidebar, panels,\n'
        '  // adaptive tab row) stalls the whole window for ~67 ms. One frame is enough.\n'
        '  base::CommandLine* aruni_command_line = base::CommandLine::ForCurrentProcess();\n'
        '  if (!aruni_command_line->HasSwitch(::switches::kDeadlineToSynchronizeSurfaces)) {\n'
        '    aruni_command_line->AppendSwitchASCII(::switches::kDeadlineToSynchronizeSurfaces, "1");\n'
        '  }\n')
    writes[client] = client_text.encode()
    name = "chrome/browser/BUILD.gn"
    writes[name] = replace_once(originals[name],
        '      "//chrome/browser/ui/webui_browser",\n'
        '      "//chrome/browser/web_applications",\n',
        '      "//chrome/browser/ui/webui_browser",\n'
        '      "//chrome/browser/ui/webui_browser:aruni_hooks",\n'
        '      "//components/viz/common",\n'
        '      "//chrome/browser/web_applications",\n').encode()
    name = "chrome/common/chrome_features.cc"
    writes[name] = replace_once(originals[name],
        'BASE_FEATURE(kWebium, base::FEATURE_DISABLED_BY_DEFAULT);',
        'BASE_FEATURE(kWebium, base::FEATURE_ENABLED_BY_DEFAULT);').encode()
    name = "chrome/common/chrome_paths_win.cc"
    old = '*result = result->Append(install_static::GetChromeInstallSubDirectory());'
    if originals[name].count(old) != 2:
        raise ValueError("Expected both local and roaming product roots")
    writes[name] = originals[name].replace(old, '*result = result->Append(L"Aruni");').encode()
    name = "chrome/browser/prefs/browser_prefs.cc"
    text = replace_once(originals[name],
        '  TRACE_EVENT0("browser", "chrome::RegisterProfilePrefs");',
        '  TRACE_EVENT0("browser", "chrome::RegisterProfilePrefs");\n'
        '  registry->RegisterDictionaryPref("aruni.settings");\n'
        '  registry->RegisterDictionaryPref("soulu.settings");\n'
        '  registry->RegisterStringPref("aruni.vpn.settings", "");\n'
        '  registry->RegisterStringPref("sonect.vpn.settings", "");\n'
        '  registry->RegisterStringPref("aruni.video.settings", "");\n'
        '  registry->RegisterStringPref("sonect.video.settings", "");\n'
        '  registry->RegisterBooleanPref("aruni.ai_profile", false);\n'
        '  registry->RegisterBooleanPref("aruni.mcp.login_required", false);')
    writes[name] = text.encode()
    name = "chrome/browser/prefs/browser_prefs.cc"
    local_anchor = (
        'RegisterLocalState(PrefRegistrySimple* registry) {\n'
        '  // Call outs to individual subsystems that register Local State (browser-wide)\n'
        '  // prefs en masse. See RegisterProfilePrefs for per-profile prefs. Please\n'
        '  // keep this list alphabetized.\n'
    )
    writes[name] = replace_once(writes[name].decode(), local_anchor, local_anchor +
        '  registry->RegisterBooleanPref("aruni.mcp.enabled", false);\n'
        '  registry->RegisterIntegerPref("aruni.mcp.port", 17321);\n'
        '  registry->RegisterStringPref("aruni.mcp.key_hash", "");\n'
        '  registry->RegisterStringPref("aruni.mcp.ai_profile_path", "");\n'
        '  registry->RegisterBooleanPref("aruni.mcp.allowlist_enabled", true);\n'
        '  registry->RegisterListPref("aruni.mcp.allowlist");\n'
        '  registry->RegisterDictionaryPref("aruni.mcp.tools");\n').encode()
    name = "chrome/app/theme/chromium/BRANDING"
    branding = originals[name]
    for key in ("PRODUCT_FULLNAME", "PRODUCT_SHORTNAME", "PRODUCT_INSTALLER_FULLNAME",
                "PRODUCT_INSTALLER_SHORTNAME"):
        old = "Chromium Installer" if "INSTALLER" in key else "Chromium"
        new = "Aruni Installer" if "INSTALLER" in key else "Aruni"
        branding = replace_once(branding, f"{key}={old}\n", f"{key}={new}\n")
    writes[name] = branding.encode()
    name = "chrome/app/chrome_version.rc.version"
    metadata = replace_once(originals[name], ' PRODUCTVERSION @MAJOR@,@MINOR@,@BUILD@,@PATCH@',
        f' PRODUCTVERSION {version.replace(".", ",")},0')
    metadata = replace_once(metadata, 'VALUE "ProductVersion", "@MAJOR@.@MINOR@.@BUILD@.@PATCH@"',
        f'VALUE "ProductVersion", "{version} Developer Preview"')
    writes[name] = metadata.encode()
    writes["chrome/app/theme/chromium/win/chromium.ico"] = (ROOT / "ui/aruni-app-icon.ico").read_bytes()
    name = history_dir + "BUILD.gn"
    android_history = '  if (is_android) {\n    sources += [ "history_ui_platform_handlers_android.cc" ]'
    text = replace_once(originals[name], android_history,
        '  if (is_win) {\n'
        '    sources += [ "aruni_history_handler.cc", "aruni_history_handler.h" ]\n'
        '    deps += [\n'
        '      "//chrome/browser/browsing_data:constants",\n'
        '      "//chrome/browser/resources/webui_browser:resources",\n'
        '      "//components/history/core/common",\n'
        '    ]\n  }\n\n'
        + android_history)
    writes[name] = text.encode()
    name = history_dir + "history_ui.cc"
    text = replace_once(originals[name], '#include "chrome/grit/history_resources_map.h"',
        '#include "chrome/grit/history_resources_map.h"\n\n'
        '#if BUILDFLAG(IS_WIN)\n'
        '#include "chrome/browser/ui/webui/history/aruni_history_handler.h"\n'
        '#include "chrome/common/pref_names.h"\n'
        '#include "chrome/grit/webui_browser_resources.h"\n'
        '#include "components/history/core/common/pref_names.h"\n'
        '#include "components/prefs/pref_service.h"\n'
        '#endif')
    history_assets = (
        "history-icon.svg", "history-native.js", "history-site.svg", "history.css", "history.html",
        "history.js", "typography.css", "typography.js", "select-control.css", "select-control.js",
    )
    history_resources = "".join(
        f'  data_source->AddResourcePath("aruni/{path}",\n'
        f'      IDR_WEBUI_BROWSER_ARUNI_{re.sub(r"[^A-Z0-9]", "_", path.upper())});\n'
        for path in history_assets
    )
    text = replace_once(text, '  history::InitializePlatformHandlers(web_ui, data_source);',
        '  history::InitializePlatformHandlers(web_ui, data_source);\n'
        '#if BUILDFLAG(IS_WIN)\n' + history_resources +
        '  data_source->UseStringsJs();\n'
        '  const auto* profile_prefs = profile->GetPrefs();\n'
        '  const auto& aruni = profile_prefs->GetDict("aruni.settings").empty()\n'
        '      ? profile_prefs->GetDict("soulu.settings")\n'
        '      : profile_prefs->GetDict("aruni.settings");\n'
        '  const auto* language = aruni.FindString("language");\n'
        '  const auto* theme = aruni.FindString("theme");\n'
        '  data_source->AddString("aruniHistoryLanguage", language ? *language : "ru");\n'
        '  data_source->AddString("aruniHistoryTheme", theme ? *theme : "system");\n'
        '  data_source->AddString("aruniHistoryProfileName", profile_prefs->GetString(prefs::kProfileName));\n'
        '  data_source->AddBoolean("aruniHistoryIncognito", profile->IsOffTheRecord());\n'
        '  data_source->AddBoolean("aruniHistoryGroupDays", aruni.FindBool("historyGroupDays").value_or(true));\n'
        '  const auto* filter = aruni.FindString("historyDefaultFilter");\n'
        '  data_source->AddString("aruniHistoryDefaultFilter", filter ? *filter : "all");\n'
        '  data_source->AddBoolean("aruniHistorySaveHistory",\n'
        '                         !profile_prefs->GetBoolean(prefs::kSavingBrowserHistoryDisabled));\n'
        '  web_ui->AddMessageHandler(CreateAruniHistoryHandler());\n'
        '#endif')
    writes[name] = text.encode()
    name = "chrome/browser/net/proxy_config_monitor.h"
    text = originals[name]
    if '#include <optional>' not in text:
        text = replace_once(text, "#include <memory>", "#include <memory>\n#include <optional>")
    text = replace_once(text, '#include "net/proxy_resolution/proxy_config_service.h"',
        '#include "net/proxy_resolution/proxy_config_service.h"\n'
        '#include "net/proxy_resolution/proxy_config_with_annotation.h"')
    text = replace_once(text, "  void FlushForTesting();", """  void FlushForTesting();

  // Session-only proxy override for Aruni browser profiles. Local-state
  // network contexts and profiles with managed proxy preferences are unaffected.
  static void SetAruniProxyConfig(std::optional<net::ProxyConfigWithAnnotation> config);""")
    text = replace_once(text, " private:\n  // net::ProxyConfigService::Observer implementation:",
        " private:\n  const net::ProxyConfigWithAnnotation* GetAruniProxyConfig() const;\n"
        "  raw_ptr<PrefService> aruni_profile_prefs_ = nullptr;\n\n"
        "  // net::ProxyConfigService::Observer implementation:")
    writes[name] = text.encode()
    name = "chrome/browser/net/proxy_config_monitor.cc"
    text = replace_once(originals[name], "#include <utility>",
        '#include <set>\n#include <utility>\n\n#include "base/memory/raw_ptr.h"\n#include "base/no_destructor.h"\n'
        '#include "components/prefs/pref_service.h"\n'
        '#include "components/proxy_config/proxy_config_pref_names.h"')
    text = replace_once(text, "using content::BrowserThread;", """using content::BrowserThread;

namespace {
struct AruniProxyState {
  std::optional<net::ProxyConfigWithAnnotation> config;
  std::set<raw_ptr<ProxyConfigMonitor>> profile_monitors;
};

AruniProxyState& GetAruniProxyState() {
  static base::NoDestructor<AruniProxyState> state;
  return *state;
}
}  // namespace

const net::ProxyConfigWithAnnotation* ProxyConfigMonitor::GetAruniProxyConfig() const {
  if (!aruni_profile_prefs_ ||
      aruni_profile_prefs_->IsManagedPreference(proxy_config::prefs::kProxy) ||
      aruni_profile_prefs_->IsManagedPreference(proxy_config::prefs::kProxyOverrideRules)) {
    return nullptr;
  }
  const auto& config = GetAruniProxyState().config;
  return config ? &*config : nullptr;
}

void ProxyConfigMonitor::SetAruniProxyConfig(
    std::optional<net::ProxyConfigWithAnnotation> config) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
  auto& state = GetAruniProxyState();
  state.config = std::move(config);
  for (const auto& monitor : state.profile_monitors) {
    net::ProxyConfigWithAnnotation native_config;
    auto availability = monitor->proxy_config_service_->GetLatestProxyConfig(&native_config);
    if (availability != net::ProxyConfigService::CONFIG_PENDING || monitor->GetAruniProxyConfig()) {
      monitor->OnProxyConfigChanged(native_config, availability);
    }
  }
}""")
    profile_check = "  CHECK(profile, base::NotFatalUntil::M161);"
    text = replace_once(text, profile_check, profile_check + "\n"
        "  aruni_profile_prefs_ = profile->GetPrefs();\n"
        "  GetAruniProxyState().profile_monitors.insert(this);")
    text = replace_once(text, "  proxy_config_service_->RemoveObserver(this);",
        "  if (aruni_profile_prefs_) GetAruniProxyState().profile_monitors.erase(this);\n"
        "  proxy_config_service_->RemoveObserver(this);")
    proxy_config = ("#endif  // BUILDFLAG(ENABLE_EXTENSIONS_CORE)\n\n"
                    "  net::ProxyConfigWithAnnotation proxy_config;")
    text = replace_once(text, proxy_config,
        "#endif  // BUILDFLAG(ENABLE_EXTENSIONS_CORE)\n\n"
        "  if (const auto* override_config = GetAruniProxyConfig()) {\n"
        "    network_context_params->initial_proxy_config = *override_config;\n    return;\n  }\n\n"
        "  net::ProxyConfigWithAnnotation proxy_config;")
    text = replace_once(text, "  for (const auto& proxy_config_client : proxy_config_client_set_) {",
        "  const auto* override_config = GetAruniProxyConfig();\n"
        "  for (const auto& proxy_config_client : proxy_config_client_set_) {\n"
        "    if (override_config) {\n"
        "      proxy_config_client->OnProxyConfigUpdated(*override_config);\n"
        "      continue;\n    }")
    writes[name] = text.encode()
    name = home_dir + "BUILD.gn"
    home_impl = 'source_set("impl") {\n  sources = [ "new_tab_page_ui.cc" ]'
    text = replace_once(originals[name], home_impl, home_impl +
        '\n  if (is_win) {\n'
        '    sources += [ "aruni_home_handler.cc", "aruni_home_handler.h" ]\n'
        '    libs = [ "windowsapp.lib" ]\n'
        '  }')
    home_deps = '    "//chrome/browser/resources/new_tab_shared:resources",'
    text = replace_once(text, home_deps, home_deps +
        '\n    "//chrome/browser/bookmarks",\n'
        '    "//chrome/browser/content_settings:content_settings_factory",\n'
        '    "//chrome/browser/resources/webui_browser:resources",\n'
        '    "//components/sessions",\n'
        '    "//components/bookmarks/browser",\n'
        '    "//components/content_settings/core/browser",\n'
        '    "//components/url_formatter",\n'
        '    "//net/traffic_annotation",\n'
        '    "//services/network/public/cpp",')
    writes[name] = text.encode()
    name = home_dir + "new_tab_page_ui.cc"
    text = replace_once(originals[name], '#include "chrome/browser/ui/webui/new_tab_page/new_tab_page_ui.h"',
        '#include "chrome/browser/ui/webui/new_tab_page/new_tab_page_ui.h"\n\n'
        '#if defined(_WIN32)\n'
        '#include "chrome/browser/ui/webui/new_tab_page/aruni_home_handler.h"\n'
        '#include "chrome/grit/webui_browser_resources.h"\n'
        '#include "content/public/browser/web_ui_message_handler.h"\n'
        '#endif')
    home_assets = (
        "geometry.css", "home-i18n.js", "home-native.js", "home.css", "home.html", "home.js",
        "providers/google.png", "providers/perplexity.ico", "select-control.css", "select-control.js", "aruni-home.png",
        "typography.css", "typography.js",
        "features.html", "features-page.js", "features-gallery.js", "features-gallery.css",
        "settings.css", "settings-icons.js", "branding/aruni-128.png",
    )
    home_resources = "".join(
        f'  source->AddResourcePath("aruni/{path}",\n'
        f'      IDR_WEBUI_BROWSER_ARUNI_{re.sub(r"[^A-Z0-9]", "_", path.upper())});\n'
        for path in home_assets
    )
    ntp_source = ('  CreateAndAddNewTabPageUiHtmlSource(profile_,\n'
                  '                                     handlers_->session_allows_drag_and_drop());')
    text = replace_once(text, ntp_source,
        '#if BUILDFLAG(IS_WIN)\n'
        '  auto* source = CreateAndAddNewTabPageUiHtmlSource(\n'
        '      profile_, handlers_->session_allows_drag_and_drop());\n'
        + home_resources +
        '  source->SetDefaultResource(IDR_WEBUI_BROWSER_ARUNI_HOME_HTML);\n'
        '  web_ui->AddMessageHandler(CreateAruniHomeHandler());\n'
        '#else\n' + ntp_source + '\n#endif')
    writes[name] = text.encode()
    # --- Oki 2026-12-05: launch fixes for the first native run ---
    # Privileged shell keeps Trusted Types: tab templates go through the HTML
    # sanitizer, and only select-control.js may be loaded by script URL.
    renderer = assets["renderer.js"].decode()
    renderer = replace_once(renderer, "document.createRange().createContextualFragment(", "aruniFragment(")
    renderer = ("const aruniFragment=html=>{const box=document.createElement('div');"
                "box.setHTML(html,{sanitizer:{}});const fragment=document.createDocumentFragment();"
                "fragment.append(...box.childNodes);return fragment;};\n" + renderer)
    typography = replace_once(assets["typography.js"].decode(),
        "script.src=new URL('select-control.js',document.currentScript.src).href;",
        "script.src=(window.aruniScriptPolicy??=trustedTypes.createPolicy('aruni-script',{createScriptURL:u=>{"
        "const x=new URL(u);if(x.origin!==location.origin||!x.pathname.endsWith('/select-control.js'))"
        "throw new TypeError('Blocked script URL');return x.href;}}))"
        ".createScriptURL(new URL('select-control.js',document.currentScript.src).href);")
    for written in list(writes):
        if written.endswith("/aruni/renderer.js"):
            writes[written] = renderer.encode()
        if written.endswith("/aruni/typography.js"):
            writes[written] = typography.encode()
    name = native_dir + "webui_browser_ui.cc"
    text = replace_once(writes[name].decode(), '#include <array>',
        '#include <array>\n#include "base/strings/strcat.h"')
    text = replace_once(text, '  source->AddLocalizedStrings(kStrings);\n',
        '  source->AddLocalizedStrings(kStrings);\n'
        '  // Aruni onboarding/settings surfaces are same-origin frames.\n'
        '  source->OverrideContentSecurityPolicy(\n'
        '      network::mojom::CSPDirectiveName::ChildSrc, "child-src \'self\';");\n'
        '  source->OverrideContentSecurityPolicy(\n'
        '      network::mojom::CSPDirectiveName::TrustedTypes,\n'
        '      base::StrCat({webui::kDefaultTrustedTypesPolicies, " aruni-script;"}));\n')
    # Oki 2026-12-06 (crash dump 8608ec95, 02:30:45): chrome://webui-browser
    # loaded outside the shell WebContents (a shell reload routed through
    # OpenURLFromTab into a tab, or an extension opening the URL) dereferenced
    # a null WebUIBrowserWindow. Keep such a copy inert, with no bindings.
    text = replace_once(text,
        '      WebUIBrowserWindow::FromWebShellWebContents(web_ui->GetWebContents());\n',
        '      WebUIBrowserWindow::FromWebShellWebContents(web_ui->GetWebContents());\n'
        '  if (!webui_browser_window) {\n'
        '    web_ui->SetBindings(content::BindingsPolicySet());\n'
        '    return;\n'
        '  }\n')
    writes[name] = text.encode()
    name = home_dir + "new_tab_page_ui.cc"
    writes[name] = replace_once(writes[name].decode(), '" composebox-input;"',
        '" composebox-input aruni-script;"').encode()
    # Aruni draws its own caption: frameless window on Windows,
    # resize edges handled by the client view.
    name = native_dir + "webui_browser_window.cc"
    writes[name] = replace_once(originals[name],
        '#if BUILDFLAG(IS_CHROMEOS)\n  params.remove_standard_frame = true;',
        '#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_WIN)\n  params.remove_standard_frame = true;').encode()
    # Oki 2026-12-06: caption/edge presses must not descend into the WebUI
    # contents (the renderer consumes them and DefWindowProc never starts the
    # move/size loop). Mirror the ChromeOS branch for any non-client component.
    writes[name] = replace_once(writes[name].decode(),
        '#else\n'
        '  // Other platforms such as Windows do hit testing (WM_NCHITTEST) before\n',
        '#elif BUILDFLAG(IS_WIN)\n'
        '  if (GetWidget()) {\n'
        '    const int component = GetWidget()->GetNonClientComponent(location);\n'
        '    if (component != HTCLIENT && component != HTNOWHERE) {\n'
        '      return false;\n'
        '    }\n'
        '  }\n'
        '  return true;\n'
        '#else\n'
        '  // Other platforms such as Windows do hit testing (WM_NCHITTEST) before\n').encode()
    close_path = "chrome/browser/ui/unload_controller.cc"
    text = originals[close_path]
    close_header = '#include "chrome/browser/ui/unload_controller.h"'
    text = replace_once(text, close_header, close_header +
        '\n#if defined(_WIN32)\n#include "chrome/browser/ui/webui_browser/aruni_browser_cleanup.h"\n#endif')
    close_anchor = "  // Don't use GetForProfileIfExisting here, we want to force creation of the"
    text = replace_once(text, close_anchor, '''#if BUILDFLAG(IS_WIN)
  if (aruni::DeferCloseForHistoryCleanup(
          browser_, base::BindOnce(&UnloadController::OnWindowClosing, GetWeakPtr()))) {
    return;
  }
#endif

''' + close_anchor)
    writes[close_path] = text.encode()
    # Site permission requests (camera, microphone, location, notifications)
    # use the Aruni shell prompt in Webium windows:
    # Webium has no location bar, so Chromium's bubble/chip never appears.
    name = "chrome/browser/ui/views/permissions/permission_prompt_factory.cc"
    text = replace_once(originals[name],
        '#include "chrome/browser/ui/webui/webui_embedding_context.h"\n',
        '#include "chrome/browser/ui/webui/webui_embedding_context.h"\n'
        '#include "chrome/browser/ui/webui_browser/aruni_permission_prompt.h"\n')
    text = replace_once(text,
        'std::unique_ptr<permissions::PermissionPrompt> CreatePermissionPrompt(\n'
        '    content::WebContents* web_contents,\n'
        '    permissions::PermissionPrompt::Delegate* delegate) {\n',
        'std::unique_ptr<permissions::PermissionPrompt> CreatePermissionPrompt(\n'
        '    content::WebContents* web_contents,\n'
        '    permissions::PermissionPrompt::Delegate* delegate) {\n'
        '  if (auto prompt = aruni::MaybeCreatePermissionPrompt(\n'
        '          GetBrowser(web_contents), web_contents, delegate)) {\n'
        '    return prompt;\n'
        '  }\n')
    writes[name] = text.encode()
    name = "chrome/browser/ui/views/permissions/BUILD.gn"
    writes[name] = replace_once(originals[name],
        '      "//chrome/browser/ui/webui:webui_util",\n',
        '      "//chrome/browser/ui/webui:webui_util",\n'
        '      "//chrome/browser/ui/webui_browser:aruni_hooks",\n').encode()
    name = native_dir + "webui_browser_client_view.cc"
    writes[name] = replace_once(originals[name],
        'int WebUIBrowserClientView::NonClientHitTest(const gfx::Point& point) {\n',
        'int WebUIBrowserClientView::NonClientHitTest(const gfx::Point& point) {\n'
        '#if BUILDFLAG(IS_WIN)\n'
        '  if (GetWidget() && !GetWidget()->IsMaximized() &&\n'
        '      !GetWidget()->IsFullscreen()) {\n'
        '    constexpr int kEdge = 6;\n'
        '    const bool left = point.x() < kEdge;\n'
        '    const bool right = point.x() >= width() - kEdge;\n'
        '    const bool top = point.y() < kEdge;\n'
        '    const bool bottom = point.y() >= height() - kEdge;\n'
        '    if (top && left) return HTTOPLEFT;\n'
        '    if (top && right) return HTTOPRIGHT;\n'
        '    if (bottom && left) return HTBOTTOMLEFT;\n'
        '    if (bottom && right) return HTBOTTOMRIGHT;\n'
        '    if (left) return HTLEFT;\n'
        '    if (right) return HTRIGHT;\n'
        '    if (top) return HTTOP;\n'
        '    if (bottom) return HTBOTTOM;\n'
        '  }\n'
        '#endif\n').replace('#include "ui/base/hit_test.h"',
        '#include "build/build_config.h"\n#include "ui/base/hit_test.h"', 1).encode()
    # --- Oki 2026-12-05 r3: branding polish ---
    # OS window title is just "Aruni".
    name = native_dir + "webui_browser_window.cc"
    writes[name] = replace_once(writes[name].decode(),
        '  return WindowMetadataController::From(browser_window_->browser())\n'
        '      ->GetWindowTitleForCurrentTab(true /* include_app_name */);\n',
        '  // Aruni: the OS window title is only the product name.\n'
        '  return u"Aruni";\n').encode()
    # Aruni has its own onboarding; never show Chromium's sign-in intro.
    name = "chrome/browser/ui/startup/first_run_service.cc"
    text = originals[name]
    if '#include "build/build_config.h"' not in text:
        text = replace_once(text, '#include "base/no_destructor.h"\n',
            '#include "base/no_destructor.h"\n#include "build/build_config.h"\n')
    text = replace_once(text, 'bool IsFirstRunEligibleProcess() {\n',
        'bool IsFirstRunEligibleProcess() {\n'
        '#if BUILDFLAG(IS_WIN)\n'
        '  // Aruni ships its own onboarding instead of the Chromium sign-in intro.\n'
        '  return false;\n'
        '#else\n')
    writes[name] = replace_once(text, '      switches::kNoFirstRun);\n}\n',
        '      switches::kNoFirstRun);\n#endif\n}\n').encode()
    # Product logo (tab icon of internal pages, About, dialogs) is the Aruni icon.
    icon = lambda size: (ROOT / f"ui/branding/aruni-{size}.png").read_bytes()
    theme = "chrome/app/theme/"
    for target, size in (
        ("default_100_percent/chromium/product_logo_16.png", 16),
        ("default_100_percent/chromium/product_logo_32.png", 32),
        ("default_200_percent/chromium/product_logo_16.png", 32),
        ("default_200_percent/chromium/product_logo_32.png", 64),
        ("chromium/product_logo_16.png", 16), ("chromium/product_logo_24.png", 24),
        ("chromium/product_logo_48.png", 48), ("chromium/product_logo_64.png", 64),
        ("chromium/product_logo_128.png", 128), ("chromium/product_logo_256.png", 256),
    ):
        writes[theme + target] = icon(size)
    import base64
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256">'
           '<image width="256" height="256" href="data:image/png;base64,'
           + base64.b64encode(icon(256)).decode() + '"/></svg>\n').encode()
    writes[theme + "chromium/product_logo.svg"] = svg
    writes[theme + "chromium/product_logo_animation.svg"] = svg
    _aruni_fixes_1089(writes, originals)
    _aruni_branding(source, originals, writes)
    return writes


def _aruni_fixes_1089(writes, originals):
    """Oki 2026-12-09, fixes-1.0.89 (Sander's list items 1 and 6)."""
    native_dir = "chrome/browser/ui/webui_browser/"
    # 1. Window size/position: Webium never named its placement pref and the
    # widget had no profile, so ChromeViewsDelegate never wrote
    # browser.window_placement and WindowSizer had nothing to restore.
    name = native_dir + "webui_browser_window.cc"
    text = writes[name].decode()
    text = replace_once(text,
        '  std::u16string GetWindowTitle() const override;\n',
        '  std::u16string GetWindowTitle() const override;\n'
        '  std::string GetWindowName() const override;\n')
    text = replace_once(text,
        'std::u16string WebUIBrowserWindow::WidgetDelegate::GetWindowTitle() const {\n',
        'std::string WebUIBrowserWindow::WidgetDelegate::GetWindowName() const {\n'
        '  return chrome::GetWindowName(browser_window_->browser());\n'
        '}\n\n'
        'std::u16string WebUIBrowserWindow::WidgetDelegate::GetWindowTitle() const {\n')
    text = replace_once(text,
        '  widget_->SetNativeWindowProperty(kWebUIBrowserWindowKey, this);\n',
        '  widget_->SetNativeWindowProperty(kWebUIBrowserWindowKey, this);\n'
        '  // Aruni: placement prefs live in the profile, as for BrowserView.\n'
        '  widget_->SetNativeWindowProperty(Profile::kProfileKey,\n'
        '                                   browser_->GetProfile());\n')
    writes[name] = text.encode()
    # 10. Chromium's "Omnibox Everywhere" (tray icon "Search with Aruni",
    # global hotkey, Start-menu shortcut and Run-at-startup entry) is enabled
    # in non-official builds only by the field-trial testing config. Drop that
    # one study so the feature keeps its upstream DISABLED default.
    name = "testing/variations/fieldtrial_testing_config.json"
    text = originals[name]
    start = text.index('    "OmniboxEverywhere": [\n')
    end = text.index('    "OmniboxFuseboxPopupVariations": [\n', start)
    study = text[start:end]
    if text.count('"OmniboxEverywhere"') != 2 or study.count('"OmniboxEverywhere"') != 2:
        raise ValueError("Unexpected OmniboxEverywhere field trial layout")
    writes[name] = (text[:start] + text[end:]).encode()
    # Chromium's own startup prompts (default-browser modal, then the pin and
    # PDF infobars chained after it) are not Aruni UI. Settings keeps the
    # explicit "Default browser" action.
    name = "chrome/browser/ui/views/session_crashed_bubble_view.cc"
    text = replace_once(originals[name], '#include "ui/base/buildflags.h"',
        '#include "ui/base/base_window.h"\n#include "ui/base/buildflags.h"')
    text = replace_once(text,
        '  // TODO(webium): WebUI browser does not use BrowserView. Make an WebUI anchor\n'
        '  // for the bubble.\n'
        '  if (!browser_view) {\n    return nullptr;\n  }\n\n'
        '  auto* control = browser_view->toolbar_button_provider()->GetAppMenuControl();',
        '  ui::BaseWindow* webui_window = browser_view ? nullptr : browser->GetWindow();\n'
        '  if (!browser_view && (!webui_window || !webui_window->GetNativeWindow())) {\n'
        '    return nullptr;\n  }\n\n'
        '  auto* control = browser_view\n'
        '      ? browser_view->toolbar_button_provider()->GetAppMenuControl()\n'
        '      : nullptr;')
    writes[name] = replace_once(text,
        '  views::BubbleDialogDelegate* bubble_ptr = bubble.get();',
        '  if (webui_window) {\n'
        '    // The WebUI toolbar has no Views app-menu button to anchor to.\n'
        '    const auto bounds = webui_window->GetBounds();\n'
        '    bubble->set_parent_window(webui_window->GetNativeWindow());\n'
        '    bubble->SetAnchorRect(gfx::Rect(bounds.right() - 24, bounds.y() + 40, 1, 1));\n'
        '  }\n'
        '  views::BubbleDialogDelegate* bubble_ptr = bubble.get();').encode()

    name = "chrome/browser/ui/startup/infobar_utils.cc"
    writes[name] = replace_once(originals[name],
        '  if (is_first_run == chrome::startup::IsFirstRun::kNo) {\n',
        '  // Aruni: no Chromium default-browser/pin/PDF prompts at startup.\n'
        '  if (is_first_run == chrome::startup::IsFirstRun::kNo &&\n'
        '      startup_command_line.HasSwitch("aruni-chromium-startup-prompts")) {\n').encode()
    # 6. Local translation: the Bergamot worker is a blob: URL (Trusted Types
    # and worker-src) and compiles WebAssembly (script-src), all blocked by the
    # WebUI header CSP. Allow exactly that worker URL and wasm, nothing else.
    name = native_dir + "webui_browser_ui.cc"
    text = replace_once(writes[name].decode(), '" aruni-script;"}));\n',
        '" aruni-script aruni-worker aruni-vision aruni-vision-core;"}));\n'
        '  source->OverrideContentSecurityPolicy(\n'
        '      network::mojom::CSPDirectiveName::ScriptSrc,\n'
        '      "script-src chrome://resources chrome://webui-test \'self\' \'wasm-unsafe-eval\';");\n'
        '  source->OverrideContentSecurityPolicy(\n'
        '      network::mojom::CSPDirectiveName::WorkerSrc, "worker-src \'self\' blob:;");\n')
    writes[name] = text.encode()
    runtime = [n for n in writes if n.endswith("/aruni/third_party/bergamot-runtime.js")]
    if len(runtime) != 1:
        raise ValueError("Bergamot runtime asset not found")
    writes[runtime[0]] = replace_once(writes[runtime[0]].decode(),
        'const worker = new Worker(workerURL);',
        "const worker = new Worker((self.aruniWorkerPolicy??=trustedTypes.createPolicy('aruni-worker',"
        "{createScriptURL:u=>{if(u!==workerURL)throw new TypeError('Blocked worker URL');return u;}}))"
        ".createScriptURL(workerURL));").encode()


def _aruni_branding(source, originals, writes):
    """Rebrand Chromium's product strings to Aruni, replace "Chrome Web Store"
    with a neutral "Web Store", and carry every translation over to the new
    message fingerprints (grit ids are hashes of the English text)."""
    import sys, tempfile
    grit_dir = str(source / "tools" / "grit")
    if grit_dir not in sys.path:
        sys.path.insert(0, grit_dir)
    from grit import grd_reader
    from grit.node import message as message_node
    message = re.compile(r'(<message\b[^>]*>)(.*?)(</message>)', re.S)
    translation = re.compile(r'<translation id="(\d+)">(.*?)</translation>', re.S)
    ru_store = re.compile('(\u043c\u0430\u0433\u0430\u0437\u0438\u043d\\w*) Chrome')
    app = source / "chrome/app"

    def tree_ids(grd, texts):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            exprs = []
            for path in app.rglob("*"):
                if path.suffix not in (".grd", ".grdp") or not path.is_file():
                    continue
                rel = path.relative_to(source).as_posix()
                data = texts.get(rel)
                if data is None:
                    data = path.read_text(encoding="utf-8")
                out = tmp / path.relative_to(app)
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_text(data, encoding="utf-8")
                if rel in texts:
                    exprs.append(data)
            names = set(re.findall(r"\b([A-Za-z_]\w*)\b",
                                   " ".join(re.findall(r'expr="([^"]*)"', " ".join(exprs)))))
            defs = {n: False for n in names}
            for n in ("is_win", "is_linux", "is_macosx", "is_android", "is_ios", "is_chromeos",
                      "is_posix", "is_fuchsia", "is_bsd", "not", "and", "or", "pp_ifdef", "lang",
                      "True", "False", "in"):
                defs.pop(n, None)
            defs.update({"toolkit_views": True, "use_aura": True})
            res = grd_reader.Parse(str(tmp / Path(grd).relative_to("chrome/app")),
                                   defines=defs, target_platform="win32")
            found = {}
            for node in res.Preorder():
                if isinstance(node, message_node.MessageNode):
                    found.setdefault(node.attrs["name"], []).extend(c.GetId() for c in node.GetCliques())
            return found

    def bundle(grd, parts, product, xtb_prefix):
        files = [grd] + parts
        old = {f: writes[f].decode() if f in writes else originals[f] for f in files}
        def rebrand(m):
            body = m.group(2)
            if "Chromium Authors" in body:
                return m.group(0)  # Keep the upstream copyright attribution.
            if product:
                body = body.replace("Chromium", "Aruni")
            return m.group(1) + body.replace("Chrome Web Store", "Web Store") + m.group(3)
        new = {f: message.sub(rebrand, text) for f, text in old.items()}
        old_ids, new_ids = tree_ids(grd, old), tree_ids(grd, new)
        remap = {}
        for name, values in old_ids.items():
            for before, after in zip(values, new_ids.get(name, [])):
                if before != after:
                    remap[before] = after
        for f, text in new.items():
            writes[f] = text.encode()
        prefix = f"chrome/app/resources/{xtb_prefix}_"
        for name in originals:
            if not (name.startswith(prefix) and name.endswith(".xtb")):
                continue
            lang = name[len(prefix):-len(".xtb")]
            base = writes[name].decode() if name in writes else originals[name]
            # A new fingerprint may equal an existing message's id; grit refuses
            # duplicate translations, so keep the first one only.
            seen = {i for i in re.findall(r'<translation id="(\d+)"', base) if i not in remap}
            def move(m):
                if m.group(1) not in remap:
                    return m.group(0)
                if remap[m.group(1)] in seen:
                    return ""
                seen.add(remap[m.group(1)])
                text = m.group(2)
                if product:
                    text = text.replace("Chromium", "Aruni")
                text = text.replace("Chrome Web Store", "Web Store")
                if lang == "ru":
                    text = ru_store.sub(r"\1", text)
                return f'<translation id="{remap[m.group(1)]}">{text}</translation>'
            writes[name] = translation.sub(move, base).encode()

    bundle("chrome/app/chromium_strings.grd", ["chrome/app/settings_chromium_strings.grdp"],
           True, "chromium_strings")
    bundle("chrome/app/generated_resources.grd",
           ["chrome/app/extensions_strings.grdp", "chrome/app/settings_strings.grdp"],
           False, "generated_resources")


def prepare(source, check=False):
    writes = plan(source)  # Verify every anchor before changing any source.
    report = {
        "stage": "source-overlay-only",
        "chromium": json.loads((HERE / "source-lock.json").read_text(encoding="utf-8"))["chromium"],
        "files": {name: digest(data) for name, data in sorted(writes.items())},
        "reference_ui": {p.relative_to(ROOT / "ui").as_posix(): digest(p.read_bytes())
                         for p in sorted((ROOT / "ui").rglob("*")) if p.is_file()},
        "native_runtime_tested": False,
    }
    if not check:
        for name, data in writes.items():
            destination = source / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            # Keep mtimes of unchanged files so incremental builds stay incremental.
            if destination.is_file() and destination.read_bytes() == data:
                continue
            destination.write_bytes(data)
        (source / "ARUNI-SOURCE.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chromium-src", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        report = prepare(args.chromium_src.resolve(), args.check)
    except (ValueError, OSError) as error:
        parser.exit(1, f"Source overlay refused: {error}\n")
    print(f"{'Checked' if args.check else 'Prepared'} {len(report['files'])} source/resource files; runtime NOT TESTED.")
