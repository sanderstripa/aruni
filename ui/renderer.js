const $=(s)=>document.querySelector(s),$$=(s)=>[...document.querySelectorAll(s)],tabStrip=$("#tabStrip"),classicPinnedTabs=$("#classicPinnedTabs"),compactToolbar=$(".compact-toolbar"),compactTabsAnchor=$("#compactTabsAnchor"),sidebar=$("#sidebar"),sidebarButton=$("#sidebarButton"),backButton=$("#backButton"),favoritesPanel=$("#favoritesPanel"),downloadsButton=$("#downloadsButton"),downloadsPanel=$("#downloadsPanel"),downloadsBadge=$("#downloadsBadge"),sidebarButtons=[sidebarButton,$("#compactSidebarButton")],backButtons=[backButton,$("#compactBackButton")],favoritesButtons=[$("#favoritesButton")],downloadsButtons=[downloadsButton,$("#compactDownloadsButton")],downloadsBadges=[downloadsBadge,$("#compactDownloadsBadge")],vpnButtons=[$("#vpnButton"),$("#compactVpnButton")].filter(Boolean),settingsButtons=[];
let state={tabs:[],page:null,settings:{layout:"compact",theme:"system",language:"ru",mattePanel:true,addressOpenMode:"current",addressPosition:"center",extensionsPosition:"left",vpnToolbarVisible:false,showHome:false,downloadsMode:"dynamic"}},rightPanel="",editing=false,token=0,lastDownloads=[],downloadHideTimer=0,vpnState="disconnected",vpnBusy=false;
const downloadLabels={
  ru:{closeDownloads:"Закрыть загрузки",pauseDownload:"Приостановить",resumeDownload:"Продолжить",cancelDownload:"Отменить",showDownload:"Показать в папке",pausedDownload:"Приостановлено",reviewDownload:"Требуется проверка",activeDownload:"Загрузка",downloadActionError:"Действие недоступно. Проверьте состояние загрузки."},
  en:{closeDownloads:"Close downloads",pauseDownload:"Pause",resumeDownload:"Resume",cancelDownload:"Cancel",showDownload:"Show in folder",pausedDownload:"Paused",reviewDownload:"Review required",activeDownload:"Downloading",downloadActionError:"Action unavailable. Check the download status."}
};
const I={
ru:{tabs:"Вкладки",back:"Назад",favorites:"Избранное",downloads:"Загрузки",share:"Поделиться",newTab:"Новая вкладка",settings:"Настройки",minimize:"Свернуть",maximize:"Развернуть",restore:"Восстановить",close:"Закрыть",reload:"Обновить",stop:"Остановить",addressPlaceholder:"Поиск или адрес",savedPages:"Сохранённые страницы",recentDownloads:"Текущие и недавние",appearance:"Оформление",classic:"Классический",classicHint:"Адрес сверху, вкладки ниже",compact:"Основная",compactHint:"Основная компактная панель",theme:"Тема",system:"Системная",light:"Светлая",dark:"Тёмная",mattePanel:"Матовая панель",mattePanelHint:"Полупрозрачность с размытием фона",language:"Язык",search:"Поиск",defaultSearch:"Поисковая система",searchHint:"Используется для запросов из адресной строки",addressBehavior:"Переход из адресной строки",addressBehaviorHint:"Куда открывать введённый адрес",openCurrentTab:"В текущей вкладке",openNewIfOccupied:"В новой, если текущая занята",startup:"Стартовая страница",blankPage:"Пустая страница",customPage:"Свой адрес",askDownload:"Всегда спрашивать место сохранения",choose:"Выбрать…",vpnSettings:"Настройки VPN",vpnHint:"Профили, подключение и защита WebRTC",open:"Открыть",googleAccounts:"Учётные записи Google",googleHint:"Можно добавить несколько аккаунтов. Они работают в общей сессии браузера; синхронизация Chrome не включается.",addAccount:"Добавить аккаунт",manageAccounts:"Управление",passwords:"Пароли",passwordHint:"Пароли шифруются средствами Windows и хранятся рядом с данными браузера. Автозаполнение пока не выполняется.",site:"Сайт",login:"Логин",password:"Пароль",save:"Сохранить",opened:"открыто",emptyDownloads:"Загрузок пока нет",downloadHint:"Текущие и недавние файлы появятся здесь",done:"Готово",cancelled:"Отменено",error:"Ошибка",emptyFavorites:"Избранное пусто",favoriteHint:"Нажмите звезду, чтобы сохранить текущую страницу",find:"Найти на странице:",searchFor:"Искать",openTab:"Открытая вкладка",bookmark:"Избранное",history:"История",copyLogin:"Копировать логин",copyPassword:"Копировать пароль",remove:"Удалить",noPasswords:"Сохранённых паролей пока нет",fillPassword:"Заполните сайт, логин и пароль.",folderNone:"Папка не выбрана"},
en:{tabs:"Tabs",back:"Back",favorites:"Favorites",downloads:"Downloads",share:"Share",newTab:"New Tab",settings:"Settings",minimize:"Minimize",maximize:"Maximize",restore:"Restore",close:"Close",reload:"Reload",stop:"Stop",addressPlaceholder:"Search or enter address",savedPages:"Saved pages",recentDownloads:"Current and recent",appearance:"Appearance",classic:"Classic",classicHint:"Address bar above tabs",compact:"Main",compactHint:"Main compact toolbar",theme:"Theme",system:"System",light:"Light",dark:"Dark",mattePanel:"Matte toolbar",mattePanelHint:"Translucency with background blur",language:"Language",search:"Search",defaultSearch:"Search engine",searchHint:"Used for address bar queries",addressBehavior:"Address bar navigation",addressBehaviorHint:"Where entered addresses should open",openCurrentTab:"In the current tab",openNewIfOccupied:"New tab if current is occupied",startup:"Start page",blankPage:"Blank page",customPage:"Custom address",askDownload:"Always ask where to save files",choose:"Choose…",vpnSettings:"VPN Settings",vpnHint:"Profiles, connection and WebRTC protection",open:"Open",googleAccounts:"Google Accounts",googleHint:"You can add multiple accounts. They share this browser session; Chrome Sync is not enabled.",addAccount:"Add account",manageAccounts:"Manage",passwords:"Passwords",passwordHint:"Passwords are encrypted by Windows and stored with browser data. Autofill is not available yet.",site:"Website",login:"Username",password:"Password",save:"Save",opened:"open",emptyDownloads:"No downloads yet",downloadHint:"Current and recent files will appear here",done:"Done",cancelled:"Cancelled",error:"Error",emptyFavorites:"Favorites are empty",favoriteHint:"Use the star to save the current page",find:"Find on page:",searchFor:"Search for",openTab:"Open tab",bookmark:"Favorite",history:"History",copyLogin:"Copy username",copyPassword:"Copy password",remove:"Remove",noPasswords:"No saved passwords yet",fillPassword:"Enter a website, username and password.",folderNone:"Folder not selected"}};
Object.assign(I.ru,{pageMenu:"Действия страницы",toolbar:"Верхняя панель",addressPosition:"Положение адресной строки",addressPositionHint:"По центру или слева",extensionsPosition:"Закреплённые расширения",extensionsPositionHint:"Относительно адресной строки",vpnOnToolbar:"VPN на панели",vpnOnToolbarHint:"Показывать закреплённую кнопку VPN",downloadsVisibility:"Иконка загрузок",downloadsVisibilityHint:"Автоскрытие или постоянное отображение",center:"По центру",left:"Слева",leftOfAddress:"Слева",rightOfAddress:"Справа",dynamic:"Динамически",always:"Всегда",vpnOn:"VPN включён",vpnOff:"VPN выключен",vpnBusy:"VPN переключается"});
Object.assign(I.en,{pageMenu:"Page actions",toolbar:"Toolbar",addressPosition:"Address bar position",addressPositionHint:"Centered or left aligned",extensionsPosition:"Pinned extensions",extensionsPositionHint:"Relative to the address bar",vpnOnToolbar:"VPN in toolbar",vpnOnToolbarHint:"Show the pinned VPN button",downloadsVisibility:"Downloads icon",downloadsVisibilityHint:"Auto-hide or always visible",center:"Centered",left:"Left",leftOfAddress:"Left",rightOfAddress:"Right",dynamic:"Dynamic",always:"Always",vpnOn:"VPN on",vpnOff:"VPN off",vpnBusy:"VPN is switching"});
const tr=(k)=>I[state.settings?.language||"ru"]?.[k]||downloadLabels[state.settings?.language==="en"?"en":"ru"][k]||k;
function esc(v){const e=document.createElement("span");e.textContent=v??"";return e.innerHTML.replaceAll('"',"&quot;").replaceAll("'","&#39;");}
function fav(x,c="favicon"){return x?.favicon?`<img class="${c}" src="${esc(x.favicon)}" alt="">`:"";}
function fallbacks(root){root.querySelectorAll("img.favicon,img.sidebar-favicon,img.list-favicon").forEach((i)=>i.addEventListener("error",()=>i.remove(),{once:true}));}
function translate(){/* Aruni: write only changed strings; unconditional textContent writes re-laid out the whole shell on every state push. */if(document.documentElement.lang!==state.settings.language)document.documentElement.lang=state.settings.language;document.querySelectorAll("[data-i18n]").forEach((e)=>{const v=tr(e.dataset.i18n);if(e.textContent!==v)e.textContent=v;});document.querySelectorAll("[data-i18n-title]").forEach((e)=>{const v=tr(e.dataset.i18nTitle);if(e.title!==v)e.title=v;if(e.getAttribute("aria-label")!==v)e.setAttribute("aria-label",v);});document.querySelectorAll("[data-i18n-placeholder]").forEach((e)=>{const v=e.id==='classicAddress'&&state.page?.url==='aruni://home'?'':tr(e.dataset.i18nPlaceholder);if(e.placeholder!==v)e.placeholder=v;});}
function setVisible(selector,visible){document.querySelectorAll(selector).forEach(el=>{if(el.hidden!==!visible)el.hidden=!visible;const d=visible?"":"none";if(el.style.display!==d)el.style.display=d;});}
function appearance(){document.body.dataset.pageGlassReady=String(!!state.pageGlassReady);document.body.dataset.fullscreen=String(!!state.fullscreen);const s=state.settings;document.body.dataset.layout=["classic","compact","adaptive"].includes(s.layout)?s.layout:"compact";document.body.dataset.theme=s.theme||"system";document.body.dataset.matte=s.mattePanel?"true":"false";document.body.dataset.addressPosition=s.addressPosition||"center";document.body.dataset.extensionsPosition=s.extensionsPosition||"left";document.body.dataset.vpnToolbar=s.vpnToolbarVisible===false?"false":"true";document.body.dataset.showSidebar=String(s.showSidebar!==false);document.body.dataset.showBack=String(s.showBack!==false);document.body.dataset.showFavorites=String(s.showFavorites!==false);document.body.dataset.showNewTab=String(s.showNewTab!==false);document.body.dataset.showDownloads=String(s.showDownloads!==false);document.body.dataset.showVpn=String(s.vpnToolbarVisible!==false);setVisible("#sidebarButton,#compactSidebarButton",s.showSidebar!==false);setVisible("#backButton,#compactBackButton",s.showBack!==false);setVisible("[data-home]",s.showHome!==false);setVisible("#favoritesButton,[data-favorites]",s.showFavorites!==false);setVisible("#newTabButton,#compactNewTabButton",s.showNewTab!==false);setVisible(".vpn-button",s.vpnToolbarVisible!==false);setVisible("#downloadsButton,#compactDownloadsButton",s.showDownloads!==false);window.aruniAdaptiveToolbar?.sync(state);translate();syncDownloadVisibility();}
function sourceLabel(s){return s==="tab"?tr("openTab"):s==="bookmark"?tr("bookmark"):s==="history"?tr("history"):s==="website"?"Сайт":tr("search");}
function hideSuggestions(box){++token;box.classList.remove("visible");window.browserShell.setSuggestionsHeight(0);}
function drawSuggestions(box,items,q){q=String(q||"").trim();if(!q){hideSuggestions(box);return;}const rows=items.map((x)=>x.source==="search"?`<button type="button" class="suggestion-row" data-search="${esc(x.query)}"><b class="search-mark">⌕</b><span><strong>${esc(x.title)}</strong><small>${tr("searchFor")}</small></span><em>${tr("search")}</em></button>`:`<button type="button" class="suggestion-row" data-url="${esc(x.url)}">${fav(x)}<span><strong>${esc(x.title)}</strong><small>${esc(x.url)}</small></span><em>${sourceLabel(x.source)}</em></button>`).join("");box.innerHTML=rows+`<button type="button" class="suggestion-row" data-search="${esc(q)}"><b class="search-mark">⌕</b><span><strong>${tr("searchFor")} «${esc(q)}»</strong></span><em>${tr("search")}</em></button>`;box.classList.add("visible");box.positionForAddress?.();window.browserShell.setSuggestionsHeight(Math.min(430,box.getBoundingClientRect().top+box.querySelectorAll(".suggestion-row").length*44+18));fallbacks(box);box.querySelectorAll("[data-url]").forEach((b)=>b.onmousedown=(e)=>{e.preventDefault();window.browserShell.navigate(b.dataset.url);hideSuggestions(box);});box.querySelectorAll("[data-search]").forEach((b)=>b.onmousedown=(e)=>{e.preventDefault();window.browserShell.navigate(e.currentTarget.dataset.search);hideSuggestions(box);});}
function bindAddress(form,input,box){
  // Keep popups outside the scrolling/transformed tab capsule so they are not clipped.
  form.addressSuggestions=box;
  document.body.append(box);
  box.positionForAddress=()=>{const r=form.getBoundingClientRect(),width=box.getBoundingClientRect().width;box.style.transform='none';box.style.top=(r.bottom+8)+'px';box.style.left=Math.max(8,Math.min(innerWidth-width-8,r.left+(r.width-width)/2))+'px';};
  let selected=-1,blurTimer=0,queryTimer=0;
  const binding=new AbortController();
  form.disposeAddress=()=>{binding.abort();clearTimeout(queryTimer);clearTimeout(blurTimer);};
  const dismiss=()=>{if(!box.classList.contains('visible')&&document.activeElement!==input)return;clearTimeout(queryTimer);clearTimeout(blurTimer);editing=false;hideSuggestions(box);if(document.activeElement===input)input.blur();input.value=addressDisplay(state.page);};
  document.addEventListener('pointerdown',e=>{if(!form.contains(e.target)&&!box.contains(e.target))dismiss();},{capture:true,signal:binding.signal});
  window.addEventListener('blur',dismiss,{signal:binding.signal});
  window.addEventListener('aruni-dismiss-address',dismiss,{signal:binding.signal});

  const refresh=()=>{clearTimeout(queryTimer);const n=++token;queryTimer=setTimeout(async()=>{
    const q=input.value;
    if(!q.trim()){hideSuggestions(box);return;}
    try{const items=await Promise.race([window.browserShell.suggestions(q),new Promise(resolve=>setTimeout(()=>resolve([]),1800))]);
      if(n===token&&input.isConnected&&document.hasFocus()&&document.activeElement===input&&input.value===q){drawSuggestions(box,items||[],q);selected=-1;}
    }catch(error){if(n===token&&document.hasFocus()&&document.activeElement===input)drawSuggestions(box,[],q);}
  },140);};
  form.onsubmit=e=>{e.preventDefault();const value=input.value.trim();if(!value)return;editing=false;hideSuggestions(box);input.blur();window.browserShell.navigate(value);};
  input.onfocus=()=>{clearTimeout(blurTimer);input.value=state.page?.url==='aruni://home'?'':state.page?.url||'';editing=true;input.select();refresh();};
  input.oninput=refresh;
  input.onblur=()=>{blurTimer=setTimeout(()=>{if(!input.isConnected||document.activeElement===input)return;editing=false;input.value=addressDisplay(state.page);hideSuggestions(box);},140);};
  input.onkeydown=e=>{const rows=[...box.querySelectorAll('.suggestion-row')];
    if((e.key==='ArrowDown'||e.key==='ArrowUp')&&rows.length){e.preventDefault();selected=Math.max(0,Math.min(rows.length-1,selected+(e.key==='ArrowDown'?1:-1)));rows.forEach((r,i)=>r.classList.toggle('selected',i===selected));rows[selected].scrollIntoView({block:'nearest'});}
    else if(e.key==='Enter'&&selected>=0){e.preventDefault();rows[selected].dispatchEvent(new MouseEvent('mousedown',{bubbles:true}));input.blur();}
    else if(e.key==='Escape'){hideSuggestions(box);input.blur();}
  };
}

function addressDisplay(x){
  if(!x?.url||x.url==='aruni://home'||x.url==='about:blank')return '';
  try{const u=new URL(x.url);if(['http:','https:'].includes(u.protocol))return u.hostname;}catch{}
  return x.label||x.url;
}
function activeTab(x){const hasFavicon=Boolean(x.favicon),display=addressDisplay(x);return`<form class="compact-active-tab${hasFavicon?"":" no-favicon"}" data-compact-rendered data-active-tab="${x.id}"><button class="tab-action page-action" type="button" data-page-menu title="${tr("pageMenu")}"><svg viewBox="0 0 20 20"><path d="M4 5.5h12M4 10h12M4 14.5h7"/></svg></button>${fav(x)}<input id="compactAddress" class="active-address" value="${esc(display)}" placeholder="${x.url==='aruni://home'?'':tr("addressPlaceholder")}" autocomplete="off" spellcheck="false"><button class="tab-action address-favorite" type="button" data-favorites title="${tr("favorites")}"><svg viewBox="0 0 24 24"><path d="m12 4 2.47 5.27L20 10.12l-4 4.1.94 5.78L12 17.27 7.06 20 8 14.22 4 10.12l5.53-.85L12 4Z"/></svg></button><button class="tab-action reload-action${x.loading?" loading":""}" type="button" data-reload title="${x.loading?tr("stop"):tr("reload")}"><svg class="reload-svg" viewBox="0 0 24 24"><path d="M19 8.13A8 8 0 1 0 20 12M19 4v4h-4"/></svg><svg class="stop-svg" viewBox="0 0 20 20"><rect x="4.5" y="4.5" width="11" height="11" rx="2"/></svg></button><button class="tab-action close-action" type="button" data-close-active title="${tr("close")}"><svg viewBox="0 0 24 24"><path d="M4 4l16 16m0-16L4 20"/></svg></button><div class="suggestions active-suggestions" id="compactSuggestions"></div></form>`;}
let classicVisibleTabId=null,classicTabsSignature="",sidebarSignature="";
function sizeClassicTabs(){
  if(!["classic","adaptive"].includes(document.body.dataset.layout))return;
  const ordinary=[...tabStrip.querySelectorAll(".classic-tab")];
  const adaptive=document.body.dataset.layout==="adaptive";
  const activeNormal=ordinary.some(t=>t.classList.contains("active"));
  const needed=adaptive?(activeNormal?160:0)+(ordinary.length-(activeNormal?1:0))*72:
    ordinary.length*112+Math.max(0,ordinary.length-1)*4;
  const zone=tabStrip.closest(".tabs-zone");
  const expandedPin=zone?.classList.contains("is-compressed")&&classicPinnedTabs.querySelector(".pinned.active");
  const available=tabStrip.clientWidth+(expandedPin?130:0);
  const pinWidth=classicPinnedTabs.scrollWidth-(expandedPin?130:0);
  const pinCapacity=zone?.classList.contains("no-ordinary")?zone.clientWidth-28:(zone?.clientWidth||0)*.4;
  const compressed=needed>available||pinWidth>pinCapacity+1;
  tabStrip.classList.toggle("icons-only",compressed);
  zone?.classList.toggle("is-compressed",compressed);
}
function revealClassicTab(){
  if(!["classic","adaptive"].includes(document.body.dataset.layout))return;
  const container=classicPinnedTabs.querySelector(".active")?classicPinnedTabs:tabStrip;
  const active=container.querySelector(".active");if(!active)return;
  const a=active.getBoundingClientRect(),r=container.getBoundingClientRect();
  if(a.left<r.left)container.scrollLeft+=a.left-r.left;
  else if(a.right>r.right)container.scrollLeft+=a.right-r.right;
}
function mediaMarkup(x){
 const en=state.settings?.language==='en';let html='';
 if(x.audible||x.muted)html+=`<button type="button" class="tab-media" data-mute-tab="${x.id}" aria-pressed="${!!x.muted}" title="${en?(x.muted?'Unmute tab':'Mute tab'):(x.muted?'Включить звук вкладки':'Выключить звук вкладки')}"><svg viewBox="0 0 24 24"><path d="M4 9v6h4l5 4V5L8 9Z"/>${x.muted?'<path d="m17 9 5 6m0-6-5 6"/>':'<path d="M17 8q5 4 0 8"/>'}</svg></button>`;
 for(const [on,label,path] of [[x.microphoneActive,en?'Microphone in use':'Используется микрофон','M9 5a3 3 0 0 1 6 0v7a3 3 0 0 1-6 0ZM6 11v1a6 6 0 0 0 12 0v-1M12 18v4m-4 0h8'],[x.cameraActive,en?'Camera in use':'Используется камера','M3 6h12v12H3ZM15 10l6-4v12l-6-4']])if(on)html+=`<span class="tab-capture" title="${label}" aria-label="${label}"><svg viewBox="0 0 24 24"><path d="${path}"/></svg></span>`;
 return html;
}
function bindMedia(root){root.querySelectorAll('[data-mute-tab]').forEach(b=>b.onclick=e=>{e.stopPropagation();e.preventDefault();window.browserShell.toggleTabAudio(+b.dataset.muteTab);});}
function classicTabMarkup(x,pinned){
  const title=x.title||x.label||tr("newTab"), symbol=title.trim().charAt(0).toUpperCase()||"•";
  const attributeTitle=esc(title).replace(/"/g,"&quot;");
  const image=fav(x)||`<span class="favicon favicon-fallback classic-fallback" aria-hidden="true">${esc(symbol)}</span>`;
  const close=`<button class="tab-action" title="${tr("close")}" aria-label="${tr("close")}" data-close-tab="${x.id}"><svg viewBox="0 0 24 24"><path d="M4 4l16 16m0-16L4 20"/></svg></button>`;
  return `<div class="classic-tab${pinned?" pinned":""}${x.active?" active":""}" role="tab" aria-selected="${!!x.active}" aria-label="${attributeTitle}" tabindex="0" data-tooltip="${attributeTitle}" data-tab-id="${x.id}">${image}<strong>${esc(title)}</strong><span class="tab-activity">${mediaMarkup(x)}</span>${close}</div>`;
}
function reconcileClassicTabs(container,items,pinned){
  const existing=new Map([...container.children].map(n=>[Number(n.dataset.tabId),n]));
  const wanted=new Set(items.map(x=>x.id));
  for(const [id,node] of existing)if(!wanted.has(id))node.remove();
  items.forEach((tab,index)=>{const markup=classicTabMarkup(tab,pinned);let node=existing.get(tab.id);
    if(!node||node.tabMarkup!==markup){
      const template=document.createElement('template');template.innerHTML=markup;const next=template.content.firstElementChild;
      if(!node)node=next;
      else {
        node.className=next.className;
        for(const name of ['aria-selected','aria-label','data-tooltip'])node.setAttribute(name,next.getAttribute(name));
        const iconSource=String(tab.favicon||'');
        if(node.iconSource!==iconSource)node.firstElementChild.replaceWith(next.firstElementChild);
        const title=tab.title||tab.label||tr('newTab');node.querySelector('strong').textContent=title;if(!tab.favicon)node.firstElementChild.textContent=title.trim().charAt(0).toUpperCase()||'•';
        const activity=node.querySelector('.tab-activity'),media=mediaMarkup(tab);if(activity.innerHTML!==media)activity.innerHTML=media;
        const close=node.querySelector('[data-close-tab]');close.setAttribute('aria-label',tr('close'));close.dataset.tooltip=tr('close');
      }
      node.iconSource=String(tab.favicon||'');node.tabMarkup=markup;
    }
    if(container.children[index]!==node)container.insertBefore(node,container.children[index]||null);
  });
}
function renderClassicTabs(){
  const input=$("#classicAddress");if(document.activeElement!==input)input.value=addressDisplay(state.page);input.placeholder=state.page?.url==='aruni://home'?'':tr("addressPlaceholder");
  $(".classic-reload").classList.toggle("loading",!!state.page?.loading);
  const frame = state.adaptiveToolbar;
  if (document.body.dataset.layout === 'adaptive' && frame?.running && !frame.expanded &&
      state.tabs.length === 1 && [tabStrip,classicPinnedTabs].some(strip =>
        strip.querySelector(`[data-tab-id="${state.tabs[0].id}"]`))) {
    // Keep both tab slots in the fading row. The address already belongs to
    // the surviving page, and the next settled state reconciles the row.
    return;
  }
  const previousScroll=tabStrip.scrollLeft,previousPinnedScroll=classicPinnedTabs.scrollLeft;
  const pinned=state.tabs.filter(x=>x.pinned),normal=state.tabs.filter(x=>!x.pinned);
  const signature=JSON.stringify([state.settings?.language,state.tabs.map(x=>[x.id,x.title,x.label,x.favicon,x.active,x.pinned,x.audible,x.muted,x.microphoneActive,x.cameraActive])]);
  if(signature!==classicTabsSignature){
  classicTabsSignature=signature;
  reconcileClassicTabs(classicPinnedTabs,pinned,true);
  classicPinnedTabs.hidden=!pinned.length;
  classicPinnedTabs.setAttribute("aria-label",state.settings?.language==="en"?"Pinned tabs":"Закреплённые вкладки");
  tabStrip.closest(".tabs-zone")?.classList.toggle("no-ordinary",!normal.length);
  reconcileClassicTabs(tabStrip,normal,false);
  for(const container of [classicPinnedTabs,tabStrip]){
    bindMedia(container);
    container.querySelectorAll("img.favicon").forEach(img=>{if(img.fallbackBound)return;img.fallbackBound=true;img.addEventListener("error",()=>{
      const fallback=document.createElement("span");fallback.className="favicon favicon-fallback classic-fallback";
      fallback.setAttribute("aria-hidden","true");fallback.textContent=(img.closest("[data-tab-id]")?.getAttribute("aria-label")||"•").trim().charAt(0).toUpperCase()||"•";img.replaceWith(fallback);
    },{once:true});});
    container.querySelectorAll("[data-tab-id]").forEach((e)=>{
      e.onclick=(v)=>{if(!v.target.closest("[data-close-tab],[data-mute-tab]"))window.browserShell.switchTab(+e.dataset.tabId);};
      e.onkeydown=(v)=>{if(v.target===e&&(v.key==="Enter"||v.key===" ")){v.preventDefault();window.browserShell.switchTab(+e.dataset.tabId);}};
      e.oncontextmenu=async(v)=>{v.preventDefault();v.stopPropagation();const id=+e.dataset.tabId,tab=state.tabs.find(t=>t.id===id);if(!tab)return;
        const en=state.settings?.language==="en";
        const choice=await window.browserShell.showMenu([{command:1,label:tab.pinned?(en?"Unpin tab":"Открепить вкладку"):(en?"Pin tab":"Закрепить вкладку")},{command:2,label:en?"Close tab":"Закрыть вкладку"}],v.clientX,v.clientY);
        if(choice===1)await window.browserShell.pinTab(id);else if(choice===2)await window.browserShell.closeTab(id);
      };
    });
    container.querySelectorAll("[data-close-tab]").forEach((b)=>b.onclick=(e)=>{e.stopPropagation();window.browserShell.closeTab(+b.dataset.closeTab);});
  }
  }
  {sizeClassicTabs();const selected=state.tabs.find(x=>x.active);
    const signature=selected?`${selected.id}:${!!selected.pinned}`:null;
    if(signature!==classicVisibleTabId){classicVisibleTabId=signature;revealClassicTab();}
    else {tabStrip.scrollLeft=previousScroll;classicPinnedTabs.scrollLeft=previousPinnedScroll;}}
}
new ResizeObserver(()=>{sizeClassicTabs();revealClassicTab();}).observe(tabStrip);
for(const strip of [tabStrip,classicPinnedTabs])strip.addEventListener("wheel",e=>{
  if(strip.scrollWidth<=strip.clientWidth||e.ctrlKey||Math.abs(e.deltaX)>=Math.abs(e.deltaY))return;
  e.preventDefault();strip.scrollLeft+=e.deltaY*(e.deltaMode===1?30:e.deltaMode===2?strip.clientWidth:1);
},{passive:false});

function renderCompactTabs(){
  const wanted = state.tabs.filter(x=>x.active||x.url||x.favicon);
  const keys=new Set(wanted.map(x=>String(x.id)));
  compactToolbar.querySelectorAll('[data-compact-rendered]').forEach(n=>{
    const id=n.dataset.activeTab||n.dataset.tabId;
    const tab=wanted.find(x=>String(x.id)===id);
    if(!keys.has(id)||Boolean(n.dataset.activeTab)!==Boolean(tab?.active)){if(n.addressSuggestions){n.disposeAddress?.();hideSuggestions(n.addressSuggestions);n.addressSuggestions.remove();}n.remove();}
  });
  let previous=compactTabsAnchor;
  for(const x of wanted){
    let node=compactToolbar.querySelector(x.active?`[data-active-tab="${x.id}"]`:`[data-compact-rendered][data-tab-id="${x.id}"]`);
    if(!node){
      node=document.createRange().createContextualFragment(x.active?activeTab(x):`<div role="tab" tabindex="0" class="compact-tab" data-compact-rendered data-tab-id="${x.id}">${fav(x)}</div>`).firstElementChild;
      if(x.active){
        bindAddress(node,node.querySelector('input'),node.querySelector('.suggestions'));
        node.querySelector('[data-reload]').onclick=()=>window.browserShell.reload();
        node.querySelector('[data-close-active]').onclick=()=>window.browserShell.closeTab(x.id);
        node.querySelector('[data-page-menu]').onclick=()=>window.browserShell.pageMenu();
        node.querySelector('[data-favorites]').onclick=async()=>{renderBookmarks(await window.browserShell.getBookmarks());openPanel('favorites');};
      }else {node.onclick=e=>{if(!e.target.closest('[data-mute-tab]'))window.browserShell.switchTab(x.id);};node.onkeydown=e=>{if(e.target===node&&['Enter',' '].includes(e.key)){e.preventDefault();window.browserShell.switchTab(x.id);}};}
    }
    if(previous.nextElementSibling!==node)previous.after(node);
    previous=node;

    let activity=node.querySelector('.tab-activity');if(!activity){activity=document.createElement('span');activity.className='tab-activity';x.active?node.querySelector('input').after(activity):node.append(activity);}
    const media=mediaMarkup(x);if(activity.innerHTML!==media){activity.innerHTML=media;bindMedia(activity);}
    node.dataset.tooltip=x.title||x.label||tr('newTab');
    node.removeAttribute('title');
    const src=x.url==='aruni://settings'?'settings-icon.svg':x.favicon;
    let icon=node.querySelector('img.favicon');
    if(src){
      if(!icon){icon=document.createElement('img');icon.className='favicon';icon.alt='';x.active?node.querySelector('input').before(icon):node.prepend(icon);}
      if(icon.getAttribute('src')!==src)icon.src=src;
      icon.classList.toggle('settings-favicon',x.url==='aruni://settings');
    }else icon?.remove();
    if(x.active){
      node.classList.toggle('no-favicon',!src);
      const input=node.querySelector('input');
      if(document.activeElement!==input)input.value=addressDisplay(x);
      input.placeholder=x.url==='aruni://home'?'':tr('addressPlaceholder');
      const reload=node.querySelector('[data-reload]');
      reload.classList.toggle('loading',Boolean(x.loading));
      reload.title=x.loading?tr('stop'):tr('reload');
    }
  }
  const flow = $('#compactTabFlow');
  const current = flow.querySelector('[data-active-tab]');
  if (current && flow.dataset.visibleTab !== current.dataset.activeTab) {
    flow.dataset.visibleTab = current.dataset.activeTab;
    current.scrollIntoView({block:'nearest', inline:'nearest'});
  }
}

const tabDropSelector='[data-tab-id],[data-active-tab]';
const tabDropId=node=>Number(node.dataset.tabId||node.dataset.activeTab);
function tabDropLayout(){
  const compact=document.body.dataset.layout==='compact';
  const area=compact?$('#compactTabFlow'):$('.tabs-zone');
  const toolbar=compact?$('.compact-toolbar-surface'):area;
  const bounds=element=>{
    const {left,top,right,bottom}=element.getBoundingClientRect();
    return {left:Math.round(left),top:Math.round(top),right:Math.round(right),bottom:Math.round(bottom)};
  };
  const tabs=[...area.querySelectorAll(tabDropSelector)].filter(node=>node.getClientRects().length);
  return {scale:window.devicePixelRatio,band:bounds(toolbar),tabs:tabs.map(node=>({id:tabDropId(node),...bounds(node)}))};
}
let dropLayoutFrame=0,lastDropLayout='';
function queueTabDropLayout(){
  if(!window.browserShell.updateTabDropLayout||dropLayoutFrame)return;
  dropLayoutFrame=requestAnimationFrame(()=>{
    dropLayoutFrame=0;
    const layout=tabDropLayout(),signature=JSON.stringify(layout);
    if(lastDropLayout===signature)return;
    lastDropLayout=signature;
    window.browserShell.updateTabDropLayout(layout).catch(console.error);
  });
}

function enableTabReordering(strip){
  let drag=null,suppressClick=false;
  const selector=tabDropSelector;
  const tabId=tabDropId;
  const clear=()=>{
    if(!drag)return;
    for(const {node} of drag.slots){
      node.style.translate='';
      node.classList.remove('tab-reordering','tab-reorder-peer');
    }
    drag=null;
  };
  strip.addEventListener('pointerdown',event=>{
    if(!window.browserShell.reorderTab||event.button!==0||drag||
       event.target.closest('button,input,select,textarea'))return;
    const node=event.target.closest(selector);
    if(!node||node.parentElement!==strip)return;
    const selected=state.tabs.find(tab=>tab.id===tabId(node));
    if(!selected)return;
    const peers=[...strip.children].filter(candidate=>candidate.matches(selector)&&
      state.tabs.some(tab=>tab.id===tabId(candidate)&&!!tab.pinned===!!selected.pinned));
    const slots=peers.map(node=>({node,rect:node.getBoundingClientRect()}));
    const index=peers.indexOf(node);
    if(index<0)return;
    suppressClick=false;
    drag={node,slots,index,target:index,startX:event.clientX,startY:event.clientY,active:false};
    event.preventDefault();
    window.browserShell.startWindowTabDrag?.(selected.id,tabDropLayout()).catch(console.error);
  });
  strip.addEventListener('dragstart',event=>{
    if(event.target.closest(selector))event.preventDefault();
  });
  strip.addEventListener('pointermove',event=>{
    if(!drag)return;
    if(!(event.buttons&1)){clear();return;}
    const dx=event.clientX-drag.startX,dy=event.clientY-drag.startY;
    if(!drag.active){
      if(Math.abs(dx)<5||Math.abs(dx)<Math.abs(dy))return;
      strip.setPointerCapture(event.pointerId);
      drag.active=true;
      drag.node.classList.add('tab-reordering');
      for(const slot of drag.slots)if(slot.node!==drag.node)slot.node.classList.add('tab-reorder-peer');
    }
    event.preventDefault();
    const bounds=strip.getBoundingClientRect();
    if(event.clientY<bounds.top-25||event.clientY>bounds.bottom+25)return;
    const {slots,index}=drag;
    const rect=slots[index].rect;
    const center=rect.left+rect.width/2+dx;
    let target=index;
    while(target>0&&center<slots[target-1].rect.left+slots[target-1].rect.width/2)--target;
    while(target+1<slots.length&&center>slots[target+1].rect.left+slots[target+1].rect.width/2)++target;
    if(target!==drag.target)window.browserShell.keepShellMotion?.(180).catch(console.error);
    drag.target=target;
    for(let i=0;i<slots.length;++i){
      let shift=0;
      if(i===index)shift=dx;
      else if(i>index&&i<=target)shift=-rect.width-(slots[index+1].rect.left-rect.right);
      else if(i<index&&i>=target)shift=rect.width+(rect.left-slots[index-1].rect.right);
      slots[i].node.style.translate=`${shift}px 0`;
    }
  });
  strip.addEventListener('pointerup',()=>{
    if(!drag)return;
    const {node,slots,index,target,active}=drag;
    suppressClick=active;
    clear();
    if(active&&target!==index)window.browserShell.reorderTab(tabId(node),tabId(slots[target].node)).catch(console.error);
  });
  window.browserShell.onTabDragMoved?.(()=>{if(drag)suppressClick=true;clear();});
  strip.addEventListener('pointercancel',clear);
  strip.addEventListener('lostpointercapture',clear);
  strip.addEventListener('pointerleave',()=>{if(drag&&!drag.active)clear();});
  strip.addEventListener('click',event=>{
    if(!suppressClick)return;
    suppressClick=false;
    event.preventDefault();
    event.stopImmediatePropagation();
  },true);
}

for(const strip of [tabStrip,classicPinnedTabs,$('#compactTabFlow')])enableTabReordering(strip);

let tabMotionKey='',tabMotionLayout='',previousCompactTabCount=0;
const tabMotionAnimations=new Set();
const tabReducedMotion=matchMedia('(prefers-reduced-motion: reduce)');
function cancelTabMotion(){
  for(const animation of tabMotionAnimations)animation.cancel();
  tabMotionAnimations.clear();
}
function renderTabs(){
  const aruniRuntime=document.documentElement.classList.contains('aruni-runtime');
  const layout=document.body.dataset.layout;
  const key=state.tabs.map(tab=>tab.id).join(',');
  const changed=key!==tabMotionKey||layout!==tabMotionLayout;
  const structural=aruniRuntime&&tabMotionKey&&key!==tabMotionKey&&layout===tabMotionLayout&&
    !tabReducedMotion.matches&&!document.querySelector('.tab-reordering');
  const adaptiveRowMotion = layout === 'adaptive' &&
    (state.tabs.length < 2 || !tabMotionKey.includes(','));
  const geometry=()=>{
    const selector=layout==='compact'?'[data-compact-rendered]':'[data-tab-id]';
    const strips=layout==='compact'?[compactToolbar]:[classicPinnedTabs,tabStrip];
    return strips.flatMap(strip=>[...strip.querySelectorAll(selector)].map(node=>({
      node, id:node.dataset.tabId||node.dataset.activeTab, rect:node.getBoundingClientRect()
    }))).filter(({rect})=>rect.width>0&&rect.height>0);
  };
  const flow=$('#compactTabFlow');
  const compactTabCount=state.tabs.filter(tab=>tab.active||tab.url||tab.favicon).length;
  const singleTabResize=structural&&layout==='compact'&&
    (previousCompactTabCount===2&&compactTabCount===1||previousCompactTabCount===1&&compactTabCount===2);
  const address=()=>flow.querySelector('[data-active-tab]');
  const oldAddressX=singleTabResize?address()?.getBoundingClientRect().left:undefined;
  const before=structural&&!singleTabResize&&!adaptiveRowMotion?new Map(geometry().map(({id,rect})=>[id,rect.left])):null;
  previousCompactTabCount=compactTabCount;
  if(changed)cancelTabMotion();
  tabMotionKey=key;
  tabMotionLayout=layout;
  // Aruni: only the visible toolbar is reconciled; the hidden one is rebuilt
  // from scratch when the layout switches to it.
  if(layout==='compact'){classicTabsSignature='';classicVisibleTabId=null;}else renderClassicTabs();
  if(layout==='compact')renderCompactTabs();
  const track=animation=>{
    tabMotionAnimations.add(animation);
    const finish=()=>{
      if(tabMotionAnimations.delete(animation)&&!tabMotionAnimations.size)queueTabDropLayout();
    };
    animation.finished.then(finish,finish);
  };
  const timing={duration:180,easing:'cubic-bezier(.22,1,.36,1)'};
  if(oldAddressX!==undefined&&address()){
    const dx=oldAddressX-address().getBoundingClientRect().left;
    const offset={transform:`translateX(${dx}px)`};
    if(Math.abs(dx)>=1){
      window.browserShell.keepShellMotion?.(timing.duration+32).catch(console.error);
      // The address field and adjacent buttons share this surface.
      track(flow.animate([offset,{transform:'none'}],timing));
    }
  }
  if(before){
    // Measure the entire strip before mutating transforms or opacity.
    const after=geometry();
    for(const {node,id,rect} of after){
      const oldLeft=before.get(id);
      const dx=oldLeft===undefined?0:oldLeft-rect.left;
      if(oldLeft!==undefined&&Math.abs(dx)<1)continue;
      track(node.animate(oldLeft===undefined?[{opacity:0},{opacity:1}]:
        [{transform:`translateX(${dx}px)`},{transform:'none'}],timing));
    }
  }
  queueTabDropLayout();
}
for(const event of ['resize','pagehide'])addEventListener(event,cancelTabMotion);
tabReducedMotion.addEventListener('change',cancelTabMotion);
document.addEventListener('pointerdown',e=>{if(e.target.closest(tabDropSelector))cancelTabMotion();},true);
window.addEventListener('resize',queueTabDropLayout);
function renderSidebar(){const signature=JSON.stringify([state.settings?.language,state.tabs.map(x=>[x.id,x.title,x.label,x.favicon,x.active])]);if(signature===sidebarSignature)return;sidebarSignature=signature;const box=$("#sidebarTabs");$("#sidebarCount").textContent=`${state.tabs.length} ${tr("opened")}`;box.innerHTML=state.tabs.map((x)=>`<div class="sidebar-tab${x.active?" active":""}">${fav(x,"sidebar-favicon")}<button data-select="${x.id}"><strong>${esc(x.title||tr("newTab"))}</strong><small>${esc(x.label)}</small></button><button data-close="${x.id}">×</button></div>`).join("");fallbacks(box);box.querySelectorAll("[data-select]").forEach((b)=>b.onclick=()=>window.browserShell.switchTab(+b.dataset.select));box.querySelectorAll("[data-close]").forEach((b)=>b.onclick=()=>window.browserShell.closeTab(+b.dataset.close));}
let pendingState=null,stateFrame=0;
function renderState(v){pendingState=v||pendingState||state;if(stateFrame)return;stateFrame=requestAnimationFrame(()=>{stateFrame=0;applyState(pendingState);pendingState=null;});}
function applyState(v){const language=state.settings?.language;state=v||state;appearance();if(rightPanel==="downloads"&&language!==state.settings?.language)drawDownloadRows(lastDownloads);renderTabs();backButtons.forEach((button)=>button.disabled=!state.page?.canGoBack);sidebar.classList.toggle("visible",!!state.sidebarVisible&&!state.bookmarksSidebarVisible);if((!state.sidebarVisible||state.bookmarksSidebarVisible)&&sidebar.contains(document.activeElement))sidebarButtons.find(b=>b.getClientRects().length)?.focus();sidebar.inert=!state.sidebarVisible||!!state.bookmarksSidebarVisible;sidebarButtons.forEach((button)=>button.classList.toggle("active",!!state.sidebarVisible&&!state.bookmarksSidebarVisible));[$("#windowMaximize"),$("#compactWindowMaximize")].forEach((m)=>{const mk=(state.maximized?"1":"0")+state.settings?.language;if(m.dataset.aruniMax===mk)return;m.dataset.aruniMax=mk;m.title=state.maximized?tr("restore"):tr("maximize");m.innerHTML=state.maximized?'<svg viewBox="0 0 24 24"><rect x="8.25" y="5.25" width="10.5" height="10.5"/><path d="M15.75 15.75v3h-10.5v-10.5h3"/></svg>':'<svg viewBox="0 0 24 24"><rect x="5.25" y="5.25" width="13.5" height="13.5"/></svg>';});document.title=state.page?.title?`${state.page.title} — Aruni`:"Aruni";renderSidebar();}
function closePanel(){rightPanel="";[favoritesPanel,downloadsPanel].forEach((x)=>x.classList.remove("open"));[...favoritesButtons,...downloadsButtons,...vpnButtons,...settingsButtons].forEach((x)=>x.classList.remove("active"));window.browserShell.setRightPanel(0);}
function openPanel(type){if(type==="settings")return window.browserShell.openSettingsWindow();if(rightPanel===type)return closePanel();closePanel();rightPanel=type;const map={favorites:[favoritesPanel,favoritesButtons,330],downloads:[downloadsPanel,downloadsButtons,350]},[panel,buttons,width]=map[type];panel.classList.add("open");buttons.forEach((button)=>button.classList.add("active"));window.browserShell.setRightPanel(width);}
function bytes(n){n=+n||0;return n<1024?`${n} B`:n<1048576?`${Math.round(n/1024)} KB`:`${(n/1048576).toFixed(1)} MB`;}
function syncDownloadVisibility(){const active=lastDownloads.some((x)=>x.state==="progressing"),always=state.settings?.downloadsMode==="always";downloadsButtons.forEach((button)=>{button.classList.toggle("auto-hidden",!always&&!active&&!button.dataset.recent);button.classList.toggle("is-downloading",active);});}
function renderDownloads(items){items=items||[];const hadActive=lastDownloads.some((x)=>x.state==="progressing"),activeItems=items.filter((x)=>x.state==="progressing"),n=activeItems.length;lastDownloads=items;downloadsBadges.forEach((badge)=>{badge.textContent=n?String(n):"";badge.classList.toggle("visible",n>0);});if(n){clearTimeout(downloadHideTimer);downloadsButtons.forEach((button)=>{button.dataset.recent="true";});}else if(hadActive){clearTimeout(downloadHideTimer);downloadsButtons.forEach((button)=>{button.dataset.recent="true";});downloadHideTimer=setTimeout(()=>{downloadsButtons.forEach((button)=>delete button.dataset.recent);syncDownloadVisibility();},30000);}syncDownloadVisibility();drawDownloadRows(items);}
const downloadGlyphs={
  file:"M7 3h7l4 4v14H7zM14 3v5h5M10 13h5m-5 4h5",
  empty:"M12 3v11m-4-4 4 4 4-4M5 16v4h14v-4",
  open:"M13 5h6v6m0-6-8 8m5 1v5H5V8h5",
  show:"M3 7h7l2 2h9v10H3z",
  pause:"M9 5v14m6-14v14",
  resume:"m8 5 11 7-11 7z",
  cancel:"m7 7 10 10M17 7 7 17"
};
function downloadIcon(name){
  const ns="http://www.w3.org/2000/svg";
  const svg=document.createElementNS(ns,"svg"),path=document.createElementNS(ns,"path");
  svg.setAttribute("viewBox","0 0 24 24");svg.setAttribute("aria-hidden","true");
  path.setAttribute("d",downloadGlyphs[name]);svg.append(path);return svg;
}
function downloadText(tag,text){
  const element=document.createElement(tag);element.textContent=text;return element;
}
function drawDownloadRows(items){
  const box=$("#downloadsList"),message=$("#downloadsMessage");
  const focus=document.activeElement?.dataset.downloadAction;
  const fragment=document.createDocumentFragment();
  if(!items.length){
    const empty=document.createElement("div");empty.className="download-empty";
    const badge=document.createElement("span");badge.className="download-empty-icon";
    badge.append(downloadIcon("empty"));
    empty.append(badge,downloadText("strong",tr("emptyDownloads")),downloadText("span",tr("downloadHint")));
    fragment.append(empty);
  }
  for(const item of items){
    const active=item.state==="progressing",complete=item.state==="completed";
    const row=document.createElement("article");row.className="download-row";
    const icon=document.createElement("span");icon.className="download-icon";icon.append(downloadIcon("file"));
    const copy=document.createElement("div");copy.className="download-copy";
    const name=downloadText("strong",item.filename);name.title=item.filename;
    const stateLabel=tr(item.needsReview?"reviewDownload":complete?"done":item.paused?"pausedDownload":active?"activeDownload":item.state==="cancelled"?"cancelled":"error");
    const sizes=active&&item.totalBytes>0?bytes(item.receivedBytes)+" / "+bytes(item.totalBytes):bytes(item.receivedBytes);
    copy.append(name,downloadText("small",sizes+" · "+stateLabel));
    if(active&&!item.needsReview){
      const progress=document.createElement("progress");
      progress.setAttribute("aria-label",item.filename);
      if(item.totalBytes>0){progress.max=item.totalBytes;progress.value=item.receivedBytes;}
      copy.append(progress);
    }
    const actions=document.createElement("div");actions.className="download-actions";
    function add(operation,label){
      const button=document.createElement("button");button.type="button";button.title=tr(label);
      button.setAttribute("aria-label",tr(label));button.dataset.downloadAction=item.id+":"+operation;
      button.append(downloadIcon(operation));
      button.onclick=async()=>{
        button.disabled=true;message.hidden=true;
        try{renderDownloads(await window.browserShell.downloadAction(item.id,operation));}
        catch{message.textContent=tr("downloadActionError");message.hidden=false;}
        finally{button.disabled=false;}
      };
      actions.append(button);
    }
    if(item.id){
      if(item.canOpen){add("open","open");add("show","showDownload");}
      else if(!item.needsReview){
        if(item.canResume&&(item.paused||!active))add("resume","resumeDownload");
        else if(active&&!item.paused)add("pause","pauseDownload");
        if(active)add("cancel","cancelDownload");
      }
    }
    row.append(icon,copy,actions);fragment.append(row);
  }
  box.replaceChildren(fragment);
  if(focus)Array.from(box.querySelectorAll("button")).find(button=>button.dataset.downloadAction===focus)?.focus({preventScroll:true});
}
function renderBookmarks(items){items=items||[];const box=$("#favoritesList");if(!items.length){box.innerHTML=`<div class="empty"><b>☆</b><strong>${tr("emptyFavorites")}</strong><small>${tr("favoriteHint")}</small></div>`;return;}box.innerHTML=items.map((x)=>`<div class="favorite-row">${fav(x,"list-favicon")}<button data-open="${esc(x.url)}"><strong>${esc(x.title)}</strong><small>${esc(x.url)}</small></button><button data-remove="${x.id}">×</button></div>`).join("");fallbacks(box);box.querySelectorAll("[data-open]").forEach((b)=>b.onclick=()=>{window.browserShell.openBookmark(b.dataset.open);closePanel();});box.querySelectorAll("[data-remove]").forEach((b)=>b.onclick=async()=>renderBookmarks(await window.browserShell.removeBookmark(+b.dataset.remove)));}

function updateVpnState(v={}){vpnState=v.state||"disconnected";vpnBusy=["connecting","reconnecting","disconnecting"].includes(vpnState);const connected=vpnState==="connected",title=v.error?"VPN: "+v.error:vpnBusy?tr("vpnBusy"):connected?tr("vpnOn"):tr("vpnOff");vpnButtons.forEach(button=>{button.disabled=vpnBusy;button.classList.toggle("connected",connected);button.classList.toggle("busy",vpnBusy);button.setAttribute("aria-pressed",String(connected));button.setAttribute("aria-label",title);button.title=title;});}
async function toggleVpn(){if(vpnBusy)return;const disconnect=vpnState==="connected";updateVpnState({state:disconnect?"disconnecting":"connecting"});try{if(!disconnect){const settings=await window.vpn.settingsGet();if(!settings.defaultProfileId&&!settings.lastProfileId){updateVpnState({state:"disconnected"});await window.browserShell.openSettingsWindow("vpn");return;}}const result=await window.vpn.send(disconnect?"disconnect":"connect");if(result.ok===false)throw Error(result.error||"VPN connection failed");updateVpnState(result);}catch(error){updateVpnState({state:"error",error:error.message});}}



bindAddress($("#classicAddressForm"),$("#classicAddress"),$("#classicSuggestions"));
sidebarButtons.forEach((button)=>button.onclick=()=>window.browserShell.toggleSidebar());
backButtons.forEach((button)=>button.onclick=()=>window.browserShell.back());
favoritesButtons.forEach((button)=>button.onclick=async()=>{renderBookmarks(await window.browserShell.getBookmarks());openPanel("favorites");});
downloadsButtons.forEach((button)=>button.onclick=async()=>{if(!lastDownloads.some((x)=>x.state==="progressing"))delete button.dataset.recent;renderDownloads(await window.browserShell.getDownloads());openPanel("downloads");});
[$("#newTabButton"),$("#compactNewTabButton")].forEach(button=>{
  button.onpointerdown=e=>{if(e.button===0){e.preventDefault();window.browserShell.newTab();}};
  button.onclick=e=>{if(e.detail===0)window.browserShell.newTab();};
});
vpnButtons.forEach((button)=>button.onclick=toggleVpn);
$("#classicPageMenu").onclick=()=>window.browserShell.pageMenu();
$('#closeDownloads').onclick=closePanel;
for(const button of document.querySelectorAll('[data-home]'))button.onclick=()=>window.browserShell.goHome();
$("#sidebarNewTab").onclick=()=>window.browserShell.newTab();
$("#addFavoriteButton").onclick=async()=>renderBookmarks(await window.browserShell.addBookmark());
[$("#windowClose"),$("#compactWindowClose")].forEach((button)=>button.onclick=()=>window.browserShell.close());
[$("#windowMinimize"),$("#compactWindowMinimize")].forEach((button)=>button.onclick=()=>window.browserShell.minimize());
[$("#windowMaximize"),$("#compactWindowMaximize")].forEach((button)=>button.onclick=()=>window.browserShell.maximize());
$(".classic-reload").onclick=()=>window.browserShell.reload();
// The native shell does not implement -webkit-app-region. Resolve current DOM geometry
// on each gesture so layout switches cannot leave stale drag rectangles.
document.addEventListener("mousedown",(event)=>{
  if(event.button!==0 || !event.target.closest('[data-toolbar-surface]'))return;
  if(event.target.closest('button,input,select,textarea,form,a,[role="tab"],.compact-tab,.compact-tab-flow,.extension-slot,.bookmarks-bar'))return;
  event.preventDefault();window.browserShell.dragStart(event.detail);
});
document.addEventListener("contextmenu",(event)=>{if(!event.target.closest(".browser-toolbar")||event.target.closest("button,input,.classic-tab,.compact-tab,.compact-active-tab,.classic-address-pill"))return;event.preventDefault();window.browserShell.toolbarMenu();},true);


window.vpn.onState(updateVpnState);
window.browserShell.onState(renderState);
// Geometry ticks can arrive after a state snapshot but before its batched paint.
// Preserve the newest native animation frame in that pending snapshot.
function updateAdaptiveGeometry(frame){state.adaptiveToolbar=frame;if(pendingState)pendingState.adaptiveToolbar=frame;}
window.browserShell.onAdaptiveGeometry?.(updateAdaptiveGeometry);
window.browserShell.onSettings?.((settings)=>{state.settings={...state.settings,...settings};appearance();renderTabs();});
window.browserShell.onDownloads(renderDownloads);
window.browserShell.onFocusAddress(()=>{const input=state.settings.layout!=="compact"?$("#classicAddress"):$("#compactAddress");if(input&&state.page?.url==='aruni://home'){
  input.value='';input.dispatchEvent(new Event('input',{bubbles:true}));
  const box=input.closest('form')?.addressSuggestions;if(box)hideSuggestions(box);
}input?.focus();input?.select();});
window.browserShell.onOpenSettings(()=>openPanel("settings"));
window.browserShell.onOpenDownloads(async()=>{renderDownloads(await window.browserShell.getDownloads());openPanel("downloads");});
window.browserShell.onOpenFavorites(async()=>{if(window.aruniNavigation)return window.aruniNavigation.openBookmarks();renderBookmarks(await window.browserShell.getBookmarks());openPanel("favorites");});
window.browserShell.onOpenVpnSettings(()=>window.browserShell.openSettingsWindow("vpn"));
Promise.all([
 window.browserShell.getState(),
 window.browserShell.getDownloads().catch(()=>[]),
 window.browserShell.getBookmarks().catch(()=>[])
]).then(([s,d,b])=>{renderState(s);renderDownloads(d);renderBookmarks(b);});

let settingsPollBusy=false,lastSettingsSignature="";
async function synchronizeSettings(){
  if(settingsPollBusy)return;
  settingsPollBusy=true;
  try{
    const current=await window.browserShell.getSettings();
    const signature=JSON.stringify(current||{});
    if(current&&signature!==lastSettingsSignature){
      lastSettingsSignature=signature;
      state.settings={...state.settings,...current};
      appearance();
      renderTabs();

    }
  }catch(error){console.error("Aruni settings synchronization failed",error);}
  finally{settingsPollBusy=false;}
}
setInterval(synchronizeSettings,500);
window.addEventListener("focus",synchronizeSettings);
window.vpn.send("status").then(updateVpnState).catch(()=>updateVpnState({state:"disconnected"}));


setInterval(()=>{if(vpnState==='connected'&&!vpnBusy)window.vpn.send('status').then(result=>{if(result.ok!==false)updateVpnState(result)}).catch(()=>{});},5000);
