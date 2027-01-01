(() => {
  'use strict';
  if(new URLSearchParams(location.search).get('host')==='overlay')document.body.dataset.host='overlay';
  const $=id=>document.getElementById(id), el=(tag,text,cls)=>{const n=document.createElement(tag);if(text!==undefined)n.textContent=text;if(cls)n.className=cls;return n;};
  const clone=v=>structuredClone(v);
  const invoke=(action,payload=null)=>new Promise((resolve,reject)=>window.aruniQuery({request:JSON.stringify({action:'settings.'+action,payload}),persistent:false,onSuccess:v=>resolve(v?JSON.parse(v):null),onFailure:(_,message)=>reject(Error(message))}));
  let lastStartupPage='aruni',loaded=null,persisted=null,current=null,state={},section='',busy=false,reloading=false,queue=Promise.resolve(),index=[];
  const t=(ru,en)=>current?.settings.language==='en'?en:ru;
  const icons=window.aruniSettingsIcons;
  const icon=id=>icons.create(id);
  const opt=(value,ru,en=ru)=>({value,ru,en});
  const row=(key,ru,en,type='toggle',options=[],hint='',enHint='',store='settings',tags='')=>({key,ru,en,type,options,hint,enHint,store,tags});
  const action=(key,ru,en)=>row(key,ru,en,'action');
  const group=(ru,en,rows)=>({ru,en,rows});
  const withField=(r,field)=>{r.field=field;return r;};
  const pageOptions=[opt('aruni','Страница Aruni','Aruni page'),opt('blank','Пустая страница','Blank page'),opt('custom','Свой адрес','Custom address')];
  const permissionNames=[['geolocation','Геолокация','Location'],['camera','Камера','Camera'],['microphone','Микрофон','Microphone'],['notifications','Уведомления','Notifications'],['sound','Звук','Sound'],['popups','Всплывающие окна','Pop-ups'],['downloads','Автоматические загрузки','Automatic downloads']];
  const sections=[
    {id:'general',ru:'Общие',en:'General',hint:'Язык и основные настройки Aruni.',enHint:'Language and basic Aruni settings.',groups:[group('Язык и система','Language and system',[row('language','Язык интерфейса','Interface language','select',[opt('ru','Русский'),opt('en','English')],'Язык меню, настроек и элементов интерфейса Aruni.','Language of Aruni menus, settings and interface.'),action('defaultBrowser','Браузер по умолчанию','Default browser')])]},
    {id:'interface',ru:'Интерфейс',en:'Interface',hint:'Внешний вид и элементы браузера.',enHint:'Appearance and browser controls.',groups:[
      group('Внешний вид','Appearance',[row('theme','Тема','Theme','segments',[opt('system','Системная','System'),opt('light','Светлая','Light'),opt('dark','Тёмная','Dark')],'','', 'settings','тёмная темная светлая dark light')]),
      group('Режим панели','Toolbar mode',[row('layout','Режим панели','Toolbar mode','segments',[opt('adaptive','Основная','Main'),opt('compact','Компактная','Compact')])]),
      group('Элементы панели','Toolbar items',[
        row('showHome','Кнопка домашней страницы','Home button','toolbarIcon'),
        row('showFavorites','Кнопка избранного','Favorites button','toolbarIcon',[],'','','settings','закладки bookmarks'),
        row('vpnToolbarVisible','Кнопка VPN','VPN button','toolbarIcon'),
        row('downloadsMode','Кнопка загрузок','Downloads button','segments',[opt('always','Всегда','Always'),opt('dynamic','Во время загрузки','During downloads')],'Отображение на панели браузера','Visibility in the browser toolbar')
      ])
    ]},
    {id:'tabs',ru:'Вкладки и страницы',en:'Tabs and pages',hint:'Вкладки, запуск и страницы браузера.',enHint:'Tabs, startup and browser pages.',groups:[group('Страницы','Pages',[
      row('startupMode','Продолжать с предыдущего места','Continue where you left off','toggle',[],'','','settings','запуск при запуске продолжить предыдущее место startup'),
      withField(row('startupPage','Открывать при запуске','Open on startup','segments',pageOptions,'','','settings','запуск при запуске страница aruni пустая свой адрес startup'),'startupMode'),
      row('startupUrl','Адрес для запуска','Startup address','url'),
      row('newTabMode','Новая вкладка','New tab','segments',pageOptions,'','','settings','страница aruni пустая свой адрес'),
      row('newTabUrl','Адрес для новой вкладки','New tab address','url'),
      row('homeMode','Домашняя страница','Home page','segments',pageOptions,'','','settings','страница aruni пустая свой адрес'),
      row('homeUrl','Адрес для домашней страницы','Home page address','url')]),group('Погода','Weather',[row('homeWeatherMode','Местоположение','Location','select',[opt('automatic','Автоматически','Automatic'),opt('configured','Указанный город','Selected city')],'Автоматическое определение использует разрешённую геолокацию Windows.','Automatic location uses permitted Windows geolocation.'),row('homeWeatherCity','Город','City','text'),row('homeWeatherUnits','Единицы температуры','Temperature units','select',[opt('celsius','Цельсий','Celsius'),opt('fahrenheit','Фаренгейт','Fahrenheit')]),action('weatherPermission','Доступ к геолокации для погоды','Weather location permission'),action('weatherCredits','Источники погоды','Weather sources')])]},
    {id:'search',ru:'Поиск',en:'Search',hint:'Поисковая система и адресная строка.',enHint:'Search engine and address bar.',groups:[group('Адресная строка','Address bar',[row('searchEngine','Поисковая система','Search engine','select',[opt('google','Google'),opt('yandex','Яндекс','Yandex'),opt('bing','Bing'),opt('duckduckgo','DuckDuckGo')]),row('addressOpenMode','Открывать введённый адрес','Open entered address','select',[opt('current','В текущей вкладке','In current tab'),opt('newIfOccupied','В новой, если текущая занята','In new tab when occupied')])])]},
    {id:'bookmarks',groups:[group('Панель закладок','Bookmarks bar',[
      row('bookmarksBarMode','Когда показывать панель','When to show the bar','bookmarkPreview',[
        opt('always','Всегда показывать','Always show'),opt('newTab','Только на новой вкладке','On the new tab page'),opt('never','Не показывать','Hidden')
      ]),
      row('bookmarksIconsOnly','Показывать только иконки','Show icons only','toggle',[],'Без названий сайтов и папок','Hide site and folder names')
    ])]},
    {id:'sites',ru:'Веб-сайты',en:'Websites',hint:'Разрешения, данные и содержимое сайтов.',enHint:'Permissions, data and site content.',groups:[group('Разрешения','Permissions',permissionNames.map(([key,ru,en])=>row(key,ru,en,'select',key==='sound'?[opt(0,'Разрешать','Allow'),opt(1,'Приглушать','Mute'),opt(2,'Блокировать','Block')]:[opt(0,'Разрешать','Allow'),opt(1,'Спрашивать','Ask'),opt(2,'Блокировать','Block')],'','', 'permissions'))),group('Исключения сайтов','Site exceptions',[action('exceptions','Исключения разрешений','Permission exceptions')]),group('Блокировка рекламы','Ad blocking',[row('contentBlocking','Блокировать рекламу','Block ads','toggle',[],'Блокировка рекламных запросов и трекеров, скрытие рекламных контейнеров.','Blocks advertising and tracking requests and hides advertising containers.','blocking'),action('adblockExceptions','Разрешить рекламу на выбранных сайтах','Allow ads on selected sites'),action('adblockFilters','Списки фильтров','Filter lists')]),group('Режим чтения','Reader mode',[
      row('theme','Тема чтения','Reader theme','select',[opt('light','Светлая','Light'),opt('sepia','Сепия','Sepia'),opt('gray','Серая','Gray'),opt('dark','Тёмная','Dark')],'','','reader','reader режим чтения'),row('font','Шрифт','Font','select',[opt('system','Системный','System'),opt('sans','Без засечек','Sans-serif'),opt('serif','С засечками','Serif')],'','','reader'),row('size','Размер текста','Text size','select',[14,16,18,20,22,24,26,28,30,32].map(v=>opt(v,String(v))),'','','reader'),row('width','Ширина текста','Text width','select',[opt(0,'Узкая','Narrow'),opt(1,'Средняя','Medium'),opt(2,'Широкая','Wide')],'','','reader'),row('spacing','Межстрочный интервал','Line spacing','select',[opt(0,'Обычный','Normal'),opt(1,'Свободный','Relaxed'),opt(2,'Широкий','Wide')],'','','reader'),row('images','Показывать изображения','Show images','toggle',[],'','','reader')]),group('Aruni Translate','Aruni Translate',[row('translationTarget','Язык локального перевода','Local translation language','select',[opt('ru','Русский','Russian'),opt('en','Английский','English')],'Текст остаётся на устройстве. Правила языков и сайтов доступны в панели перевода.','Text stays on your device. Language and site rules are available in the translation panel.')]),group('Данные сайтов','Site data',[action('siteData','Очистить данные сайта…','Clear site data…')])]},
    {id:'profiles',ru:'Профили и данные',en:'Profiles and data',hint:'Профили, пароли и импорт данных.',enHint:'Profiles, passwords and data import.',groups:[group('История и очистка','History and clearing',[row('saveHistory','Сохранять историю браузера','Save browsing history'),row('historyGroupDays','Группировать историю по дням','Group history by day'),row('historyDefaultFilter','Начальный период истории','Default history period','select',[opt('all','Все записи','All visits'),opt('today','Сегодня','Today'),opt('yesterday','Вчера','Yesterday'),opt('week','Последние 7 дней','Last 7 days'),opt('older','Более старые','Older visits')]),action('history','Открыть историю','Open history'),action('clearData','Очистить данные браузера…','Clear browsing data…')]),group('Профили','Profiles',[action('profileList','Текущий профиль и другие профили','Current and other profiles'),action('createProfile','Создать профиль','Create profile')]),group('Пароли','Passwords',[{...action('passwords','Открыть менеджер паролей','Open password manager'),tags:'пароль логин password'}]),group('Импорт данных','Import data',[row('import','Из другого браузера','From another browser','action',[],'Закладки, история, автозаполнение и вкладки','Bookmarks, history, autofill and tabs','settings','импорт chrome edge firefox яндекс браузер перенести'),row('importFile','Из файла','From a file','action',[],'Закладки HTML, пароли CSV или вкладки HTML','HTML bookmarks, CSV passwords or HTML tabs','settings','импорт файл html csv закладки пароли вкладки')]),group('Инкогнито','Incognito',[action('incognito','Открыть вкладку инкогнито','Open incognito tab')])]},
    {id:'downloads',ru:'Загрузки',en:'Downloads',hint:'Папка загрузок и сохранение файлов.',enHint:'Download folder and saving files.',groups:[group('Сохранение файлов','Saving files',[row('downloadPath','Папка загрузок','Downloads folder','text'),action('chooseFolder','Изменить папку','Change folder'),row('askDownloadLocation','Всегда спрашивать, куда сохранять файлы','Always ask where to save files'),action('openFolder','Открыть папку загрузок','Open downloads folder')])]},
    {id:'vpn',ru:'VPN',en:'VPN',hint:'Подключения VLESS и TSudoku.',enHint:'VLESS and TSudoku connections.',groups:[group('Подключения','Connections',[row('profiles','Сохранённые ключи','Saved connections','vpnProfiles',[],'','','vpn')]),group('Маршрутизация','Routing',[row('directDomains','Сайты без VPN','Sites without VPN','textarea',[],'По одному домену или адресу на строку. Поддомены также подключаются напрямую. Изменения применяются сразу.','One domain or URL per line. Subdomains also connect directly. Changes apply immediately.','vpn')])]},
    {id:'updates',ru:'Обновления',en:'Updates',hint:'Версии Aruni и Chromium.',enHint:'Aruni and Chromium versions.',groups:[group('Компоненты','Components',[{...action('versions','Версии компонентов','Component versions'),tags:'chromium версия version'}])]}
  ];
  // Reuse the canonical controls and bindings in the fixed Settings 2.0 map.
  const old=Object.fromEntries(sections.map(s=>[s.id,s]));
  old.general.groups.push({...old.downloads.groups[0],ru:'Загрузки',en:'Downloads'});
  old.interface.groups.push(...old.bookmarks.groups);
  old.tabs.id='startup';old.tabs.ru='Запуск и главная';old.tabs.en='Startup and home';
  old.sites.id='privacy';old.sites.ru='Конфиденциальность и защита';old.sites.en='Privacy and security';
  old.sites.hint='Разрешения, реклама и сохранённые данные.';old.sites.enHint='Permissions, ads and stored data.';
  const reading={id:'reading',ru:'Режим чтения',en:'Reader mode',hint:'Оформление текста в режиме чтения.',enHint:'Text appearance in Reader mode.',groups:old.sites.groups.filter(g=>g.en==='Reader mode')};
  const translation={id:'translation',ru:'Перевод',en:'Translation',hint:'Перевод страниц и озвучка видео YouTube.',enHint:'Page translation and YouTube video voice-over.',groups:[...old.sites.groups.filter(g=>g.en==='Aruni Translate'),group('YouTube Translate','YouTube Translate',[row('videoTranslationEnabled','Перевод видео YouTube','YouTube video translation','toggle',[],'Русская озвучка VOT запускается кнопкой на самом видео.','Start VOT Russian voice-over using the button on the video.'),action('videoOptions','Настройки перевода YouTube','YouTube translation settings')])]};
  const extensions={id:'extensions',ru:'Расширения',en:'Extensions',hint:'Каталог и установленные расширения браузера.',enHint:'Extension catalog and installed browser extensions.',groups:[group('Каталог расширений','Extension catalog',[row('extensionCatalog','Расширения для Aruni','Extensions for Aruni','extensionCatalog')])]};
  const performance={id:'performance',ru:'Производительность',en:'Performance',hint:'Ресурсы, память и фоновые вкладки.',enHint:'Resources, memory and background tabs.',groups:[group('Режим работы','Operating mode',[row('performanceMode','Режим работы браузера','Browser operating mode','select',[opt('balanced','Сбалансированный','Balanced'),opt('eco','Экономия ресурсов','Resource saver'),opt('performance','Максимальная производительность','Maximum performance')],'Экономия приостанавливает неактивные вкладки через минуту. Максимальная производительность оставляет их работающими.','Resource saver pauses idle tabs after one minute. Maximum performance keeps them running.')]),group('Фоновые вкладки','Background tabs',[row('freezeBackgroundTabs','Приостанавливать неактивные вкладки','Pause inactive tabs','toggle',[],'Страница и введённый текст сохраняются. Вкладка продолжает работу при открытии. Звук, камера, микрофон, закреплённые вкладки и загрузки защищены.','The page and entered text are preserved. Opening a tab resumes it. Audio, camera, microphone, pinned tabs and downloads are protected.'),row('backgroundTabTimeout','Приостанавливать через','Pause after','select',[opt('60','1 минуту','1 minute'),opt('300','5 минут','5 minutes'),opt('900','15 минут','15 minutes'),opt('1800','30 минут','30 minutes')]),row('performanceExclusions','Всегда активные сайты','Always-active sites','textarea',[],'Один домен в строке, включая его поддомены.','One domain per line, including its subdomains.'),action('optimizeNow','Приостановить подходящие фоновые вкладки сейчас','Pause eligible background tabs now')])]};
  old.sites.groups=old.sites.groups.filter(g=>!['Reader mode','Aruni Translate'].includes(g.en));
  old.sites.groups.splice(3,0,old.profiles.groups[0]);
  old.sites.groups.push(old.profiles.groups[2]);
  old.profiles.groups=old.profiles.groups.filter(g=>!['History and clearing','Passwords'].includes(g.en));
  old.profiles.ru='Профили и импорт';old.profiles.en='Profiles and import';
  old.profiles.hint='Профили, импорт и инкогнито.';old.profiles.enHint='Profiles, import and incognito.';
  old.vpn.groups.push(group('Компоненты VPN','VPN components',[row('vpnComponents','Xray и TSudoku','Xray and TSudoku','components')]));
  const mcp={id:'mcp',ru:'MCP',en:'MCP',hint:'Внешний агент в изолированном AI-профиле.',enHint:'External agent in the isolated AI profile.',groups:[group('Подключение','Connection',[row('mcpPanel','MCP','MCP','mcpPanel',[],'Выключено по умолчанию. Агент работает только в AI-профиле.','Off by default. The agent works only in the AI profile.','settings','mcp агент hermes claude cursor')]),group('Сайты и инструменты','Sites and tools',[row('mcpAllowlist','Список сайтов','Site allowlist','mcpAllowlist',[],'По умолчанию список включён и пуст. Агент не может менять свои права.','The allowlist is on and empty by default. The agent cannot change its rights.','settings','mcp allowlist сайты инструменты')]),group('Журнал','Audit log',[row('mcpAudit','Журнал действий','Action log','mcpAudit',[],'Только владелец может смотреть, экспортировать и очищать журнал.','Only the owner can view, export and clear the log.','settings','mcp журнал audit log')])]};
  old.updates.id='about';old.updates.ru='О Aruni';old.updates.en='About Aruni';
  const [pages,weather]=old.tabs.groups;
  old.tabs.groups=[
    group('Запуск браузера','Browser startup',pages.rows.slice(0,3)),
    group('Новая вкладка','New tab',pages.rows.slice(3,5)),
    group('Домашняя страница','Home page',pages.rows.slice(5)),weather];
  const [permissions,exceptions,ads,historyGroup,siteData,passwords]=old.sites.groups;
  permissions.rows.push(...exceptions.rows);
  permissions.ru='Разрешения сайтов';
  const historySection={id:'history',ru:'История',en:'History',
    hint:'Открытие полной истории и управление очисткой.',enHint:'Open the full history and manage cleanup.',
    groups:[group('Параметры истории','History preferences',historyGroup.rows.slice(0,3))]};
  old.sites.groups=[permissions,ads,group('Согласие на cookies','Cookie consent',[
    row('automaticCookieConsent','Разрешать только необходимые cookies','Allow only essential cookies','toggle',[],
      'Aruni отклоняет необязательные cookies в поддерживаемых баннерах.','Aruni rejects optional cookies on supported banners.'),
    row('cookieConsentExceptions','Исключения','Exceptions','textarea',[],
      'Один домен на строку. Включает поддомены.','One domain per line. Includes subdomains.'),
  ]),
    group('Управление данными','Manage data',[...historyGroup.rows.slice(4),...siteData.rows,...passwords.rows])];
  performance.groups[0].rows[0].type='segments';
  performance.groups.unshift(group('Использование ресурсов','Resource usage',[
    row('metrics','Процессор, оперативная память и диск','CPU, memory and disk','metrics',[],'','','settings','нагрузка данные браузера график RAM CPU')]));
  old.updates.groups.unshift(group('Обновления браузера','Browser updates',[action('checkUpdates','Проверить обновления','Check for updates')]));
  const service=op=>window.browserShell.settingsService(op);
  const bytes=v=>(v>=1073741824?(v/1073741824).toFixed(2)+t(' ГБ',' GB'):(v/1048576).toFixed(1)+t(' МБ',' MB'));
  function monitor(host){
    host.classList.add('resource-strip');
    const widgets=[
      [t('Процессор','CPU'),'performance'],
      [t('Оперативная память','Memory'),'memory'],
      [t('Диск','Disk'),'disk']
    ].map(([title,glyph],i)=>{
      const box=el('div',undefined,'resource-card');
      const heading=el('div',undefined,'resource-title');
      heading.append(icon(glyph),el('span',title));
      const value=el('b',t('Измерение…','Measuring…'),'resource-value pending');
      const chart=el('div',undefined,'resource-chart');
      box.append(heading,value);
      host.append(box);
      if(i===2){
        box.append(el('small',t('Данные браузера','Browser data')));
        return label=>{value.textContent=label;value.classList.toggle('pending',!/^\d/.test(label));};
      }
      const note=el('small',t('Сбор данных…','Collecting data…'));
      const line=document.createElementNS('http://www.w3.org/2000/svg','svg');
      const path=document.createElementNS(line.namespaceURI,'polyline');
      line.setAttribute('viewBox','0 0 300 48');
      line.setAttribute('preserveAspectRatio','none');
      line.setAttribute('aria-hidden','true');
      path.setAttribute('vector-effect','non-scaling-stroke');
      line.append(path);
      line.setAttribute('hidden','');
      chart.append(note,line);
      box.append(chart);
      const samples=[];
      return (label,v)=>{
        value.textContent=label;
        value.classList.toggle('pending',!Number.isFinite(v));
        if(!Number.isFinite(v)){
          note.textContent=label;
          note.hidden=false;
          line.setAttribute('hidden','');
          return;
        }
        note.textContent=t('Сбор данных…','Collecting data…');
        samples.push(v);
        if(samples.length>60)samples.shift();
        if(samples.length<2)return;
        const max=i?Math.max(...samples,1):100;
        path.setAttribute('points',samples.map((sample,j)=>
          (2+j*296/(samples.length-1))+','+(45-42*sample/max)).join(' '));
        note.hidden=true;
        line.removeAttribute('hidden');
      };
    });
    let last;
    const visible=()=>host.isConnected&&current&&section==='performance'&&!document.hidden&&host.getClientRects().length&&window.frameElement?.closest('dialog')?.open!==false;
    async function tick(op){
      if(!visible()){
        if(host.isConnected&&current&&section==='performance'&&window.frameElement?.closest('dialog')?.open!==false){
          last=null;setTimeout(()=>tick(op),2000);
        }
        return;
      }
      try{
        const r=await service(op);
        if(!visible()){setTimeout(()=>tick(op),2000);return}
        if(!r||r.error)throw Error();
        if(op==='disk')widgets[2](bytes(r.disk));
        else{
          if(last&&r.at>last.at){
            let delta=0;
            for(const [id,value] of Object.entries(r.times))delta+=Math.max(0,value-(last.times[id]??value));
            const load=Math.min(100,delta/100/(r.at-last.at)/r.cores);
            widgets[0](load.toFixed(1)+'%',load);
          }
          widgets[1](bytes(r.ram),r.ram);last=r;
        }
      }catch{for(const i of op==='disk'?[2]:[0,1])widgets[i](t('Нет данных','Unavailable'))}
      if(visible())setTimeout(()=>tick(op),op==='disk'?120000:2000);
    }
    requestAnimationFrame(()=>{tick('metrics');tick('disk')});
  }
  const bundledComponentVersions = [];
  let operation='check',updateBusy=false,updateText='',downloadSize=0,downloadedBytes=0,lastUpdateCheck=null,updateCurrent=false;
  function refreshUpdate(){
    const node=$('control-settings-checkUpdates');if(!node)return;
    const btn=node.querySelector('button');btn.disabled=updateBusy;
    btn.textContent=operation==='download'?t('Скачать','Download'):operation==='install'?t('Перезапустить','Restart'):t('Проверить обновления','Check for updates');
    node.querySelector('.about-update-status').textContent=updateText||t('Обновления ещё не проверены','Updates have not been checked');
    node.querySelector('.about-update-time').textContent=lastUpdateCheck?t('Последняя проверка: ','Last checked: ')+lastUpdateCheck.toLocaleString(t('ru-RU','en-US')):'';
    node.dataset.current=String(updateCurrent&&!updateBusy);
    const progress=node.querySelector('progress');
    progress.hidden=!(updateBusy&&operation==='download'&&downloadSize);
    if(!progress.hidden){progress.max=downloadSize;progress.value=downloadedBytes;}
  }
  async function updateBrowser(){
    if(updateBusy)return;
    const checking=operation==='check';
    updateBusy=true;downloadedBytes=0;updateCurrent=false;
    updateText={check:t('Проверка…','Checking…'),download:t('Скачивание…','Downloading…'),install:updateText}[operation];
    refreshUpdate();
    const timer=operation==='download'&&setInterval(async()=>{
      try{const p=await service('progress');if(p.coreState===undefined&&updateBusy&&operation==='download'&&downloadSize){downloadedBytes=p.bytes;updateText=bytes(downloadedBytes)+' / '+bytes(downloadSize);refreshUpdate()}}catch{}
    },1000);
    try{
      let result=await service(operation);
      if(result?.coreState!==undefined){
        const deadline=Date.now()+16*60*1000;
        while([1,4,6].includes(result.coreState)){
          if(Date.now()>deadline)throw Error(t('Обновлятор не ответил','Updater timed out'));
          if(result.coreState===4){
            downloadSize=100;downloadedBytes=result.percent??0;
            updateText=t('Скачивание… ','Downloading… ')+downloadedBytes+'%';refreshUpdate();
          }
          await new Promise(resolve=>setTimeout(resolve,300));
          result=await service('progress');
          if(!result||result.error)throw Error(result?.error);
        }
        if(result.coreState===3){
          operation='download';updateText=t('Доступна версия ','Available version ')+result.version;
        }else if(result.coreState===9){
          operation='install';
          updateText=t('Предыдущее обновление прервалось. Перезапустите Aruni для восстановления.','The previous update was interrupted. Restart Aruni to recover.');
        }else if(result.coreState===5||result.coreState===10){
          operation='install';
          updateText=result.coreState===10?t('Завершите текущие действия и повторите перезапуск','Finish current activity and retry the restart'):t('Обновление готово','Update ready');
        }else if(result.coreState===2){
          operation='check';updateCurrent=true;updateText=t('Установлена актуальная версия','Up to date');
        }else{
          throw Error(t('Update Core завершил операцию с ошибкой','Update Core could not finish'));
        }
        return;
      }
      if(!result||result.error)throw Error(result?.error);
      if(operation==='check'){
        downloadSize=result.size;
        updateText=result.size?t('Доступна версия ','Available version ')+result.version:t('Установлена актуальная версия','Up to date');
        if(result.size)operation='download';else updateCurrent=true;
      }else if(operation==='download'){
        operation='install';updateText=t('Обновление готово','Update ready');
      }else{
        if(!result.launched)throw Error(t('Перезапуск не начался','Restart did not start'));
      }
    }catch(e){
      updateText={check:t('Не удалось проверить обновления','Update check failed'),download:t('Не удалось скачать обновление','Download failed'),install:t('Не удалось запустить установку','Installation failed')}[operation]+' · '+e.message;
      operation='check';
    }finally{if(checking)lastUpdateCheck=new Date();clearInterval(timer);updateBusy=false;refreshUpdate()}
  }
  const featuresSection={id:'features',ru:'Возможности Aruni',en:'Aruni features',
    hint:'Что умеет браузер и где найти нужные команды.',
    enHint:'What the browser can do and where to find its commands.',groups:[]};
  sections.splice(0,sections.length,old.general,old.interface,old.tabs,old.search,historySection,old.sites,old.vpn,mcp,reading,translation,extensions,performance,old.profiles,featuresSection,old.updates);
  document.querySelector('.search-box').prepend(icon('search'));
  for(const id of ['closeSettings','clearSearch','closeAction'])$(id).replaceChildren(icon('close'));
  function get(r){if(r.key==='startupMode'&&r.type==='toggle')return current.settings.startupMode==='continue';if(r.field)return current[r.store][r.field];if(r.key==='bookmarksBarMode'&&current.settings.bookmarksBarPosition==='hidden')return 'never';if(r.store==='permissions')return current.rules.defaults[r.key];if(r.store==='blocking')return current.rules.blocking.enabled;return current[r.store][r.key];}
  function attachCities(input,host,r){
    // Weather city autocomplete: the browser queries the same geocoding service as the weather widget.
    host.classList.add('city-field');input.setAttribute('autocomplete','off');
    const list=el('div',undefined,'city-suggest');list.setAttribute('role','listbox');list.hidden=true;host.append(list);
    let seq=0,timer=0,index=-1;
    const hide=()=>{list.hidden=true;list.replaceChildren();index=-1;};
    const mark=()=>[...list.children].forEach((b,i)=>b.setAttribute('aria-selected',String(i===index)));
    const choose=name=>{input.value=name;hide();set(r,name);};
    input.addEventListener('input',()=>{clearTimeout(timer);const query=input.value.trim();if(query.length<2){seq++;hide();return;}
      timer=setTimeout(async()=>{const mine=++seq;let rows=[];try{rows=await invoke('weatherCities',{query});}catch{}
        if(mine!==seq||document.activeElement!==input)return;
        list.replaceChildren();index=-1;for(const c of rows||[]){const b=el('button',c.label,'city-option');b.type='button';b.tabIndex=-1;b.dataset.name=c.name;b.setAttribute('role','option');b.onmousedown=e=>{e.preventDefault();choose(c.name);};list.append(b);}
        list.hidden=!list.children.length;},250);});
    input.addEventListener('keydown',e=>{if(list.hidden)return;
      if(e.key==='ArrowDown'||e.key==='ArrowUp'){e.preventDefault();const n=list.children.length;index=e.key==='ArrowDown'?(index+1)%n:(index<=0?n-1:index-1);mark();}
      else if(e.key==='Enter'&&index>=0){e.preventDefault();e.stopImmediatePropagation();choose(list.children[index].dataset.name);}
      else if(e.key==='Escape'){e.stopPropagation();hide();}},true);
    input.addEventListener('blur',()=>{seq++;hide();});
  }
  function pageAddress(value){const raw=String(value||'').trim();if(!raw)return '';const url=new URL(/^[a-z][a-z0-9+.-]*:\/\//i.test(raw)?raw:'https://'+raw);if(!['http:','https:'].includes(url.protocol)||!url.hostname||url.username||url.password)throw Error();return url.href;}
  function set(r,value){if(r.key==='startupMode'&&r.type==='toggle')value=value?'continue':lastStartupPage;if(r.type==='url'){try{value=pageAddress(value);}catch{report(Error(t('Введите адрес сайта, например google.com','Enter a site address, for example google.com')));return;}const field=document.querySelector('#control-settings-'+r.key+' input');if(field)field.value=value;if(value&&(r.key==='homeUrl'||field?.dataset.customMode)){current.settings[field?.dataset.customMode||'homeMode']='custom';if(field)delete field.dataset.customMode;}}if(r.store==='vpn'&&r.key==='link'&&value.trim()){try{const parsed=window.aruniParseVpnKey(value);Object.assign(current.vpn,parsed);value=parsed.link;const field=document.getElementById('vpn-link');if(field)field.value=value;for(const radio of document.querySelectorAll('input[name=vpn-protocol]'))radio.checked=radio.value===parsed.protocol;}catch(error){report(error);return;}}if(r.key==='bookmarksBarMode'){if(value==='never')current.settings.bookmarksBarPosition='hidden';else{current.settings.bookmarksBarPosition='above';current.settings.bookmarksBarMode=value;}}else if(r.store==='permissions')current.rules.defaults[r.key]=Number(value);else if(r.store==='blocking')current.rules.blocking.enabled=value;else current[r.store][r.field||r.key]=r.store==='reader'&&['size','width','spacing'].includes(r.key)?Number(value):value;changed();}
  function report(error){const text=/not been ported/.test(String(error?.message||error))?t('Эта настройка пока недоступна.','This setting is not available yet.'):(error?.message||error);error={message:text};if(section){let n=document.getElementById('sectionError');if(!n){n=el('p',undefined,'note error');n.id='sectionError';n.setAttribute('role','alert');$('sectionContent').prepend(n);}n.textContent=error.message||error;}$('dataMessage').textContent=error.message||error;$('dataMessage').classList.add('error');}
  function status(){document.querySelector('main').setAttribute('aria-busy',String(busy));}
  let saveGeneration=0;
  function changed(){
    window.aruniMotion.cancel();$('dataMessage').classList.remove('error');$('sectionError')?.remove();
    document.body.dataset.theme=current.settings.theme;updateConditional();
    if(document.documentElement.lang!==current.settings.language)render();
    const snapshot=clone(current),generation=++saveGeneration;
    queue=queue.then(async()=>{
      const result=await invoke('save',snapshot);
      persisted=result.persisted;loaded=clone(persisted);
      if(generation===saveGeneration){
        current=clone(persisted);
        if(!result.ok){render();throw Error(result.error);}
        document.body.dataset.theme=current.settings.theme;
        updateConditional();
      }
      if(!result.ok)throw Error(result.error);
    }).catch(report);
    return queue;
  }
  function updateConditional(){
    interfacePreview?.();
    for(const radio of document.querySelectorAll('input[name=settings-performanceMode]'))radio.checked=radio.value===current.settings.performanceMode;
    const managed=current.settings.performanceMode!=='balanced';
    {const startup=current.settings.startupMode;if(startup!=='continue')lastStartupPage=startup;const toggle=$('startupMode');if(toggle)toggle.checked=startup==='continue';
      for(const [id,mode] of [['startupPage',startup==='continue'?lastStartupPage:startup],['newTabMode',current.settings.newTabMode],['homeMode',current.settings.homeMode]]){const n=$('control-settings-'+id);if(!n)continue;if(id==='startupPage'){n.classList.toggle('inactive',startup==='continue');for(const radio of n.querySelectorAll('input'))radio.disabled=startup==='continue';}for(const radio of n.querySelectorAll('input[type=radio]'))radio.checked=radio.value===mode;}}
    const freeze=$('freezeBackgroundTabs');if(freeze)freeze.disabled=managed;
    const timeout=$('backgroundTabTimeout');if(timeout)timeout.disabled=managed||!current.settings.freezeBackgroundTabs;
for(const kind of ['startup','newTab','home']){const n=$('control-settings-'+kind+'Url');if(n){const field=n.querySelector('input');const inactive=current.settings[kind+'Mode']!=='custom'&&!field.dataset.customMode;n.hidden=inactive;field.disabled=inactive;n.querySelector('.search-mode-note')?.remove();}}const n=$('control-settings-bookmarksIconsOnly');if(n){n.querySelector('input').checked=current.settings.bookmarksIconsOnly===true;}}
  function button(text,fn,cls){const b=el('button',text,cls);b.type='button';b.onclick=()=>Promise.resolve().then(fn).catch(report);return b;}
  function render(){window.aruniMotion.cancel();if(!current)return;const english=current.settings.language==='en';document.documentElement.lang=english?'en':'ru';document.title=t('Настройки','Settings');document.body.dataset.theme=current.settings.theme;$('closeSettings').setAttribute('aria-label',t('Закрыть настройки','Close settings'));const activeSection=sections.find(s=>s.id===section);$('settingsTitle').textContent=activeSection?t(activeSection.ru,activeSection.en):t('Настройки','Settings');$('settingsSearch').placeholder=t('Поиск в настройках','Search settings');$('settingsSearch').setAttribute('aria-label',$('settingsSearch').placeholder);$('clearSearch').title=t('Очистить поиск','Clear search');$('clearSearch').setAttribute('aria-label',$('clearSearch').title);$('closeAction').setAttribute('aria-label',t('Закрыть','Close'));$('sectionNav').setAttribute('aria-label',t('Разделы настроек','Settings sections'));$('settingsContent').setAttribute('aria-label',t('Настройки','Settings'));
    $('homeCards').replaceChildren();$('sectionNav').replaceChildren();const all=button('',()=>openSection(''),'nav-item');all.append(icon('all'),el('span',t('Все настройки','All settings')));all.title=t('Все настройки','All settings');all.setAttribute('aria-label',all.title);$('sectionNav').append(all);
    index=[];
    for(const s of sections){const b=button('',()=>openSection(s.id,undefined,true),'category-card icon-'+s.id);const tile=el('span',undefined,'icon-tile');tile.append(icon(s.id));const text=el('span',undefined,'category-copy');text.append(el('strong',t(s.ru,s.en)),el('small',t(s.hint,s.enHint)));b.dataset.section=s.id;b.append(tile,text,icon('chevron'));$('homeCards').append(b);
      const nav=button('',()=>openSection(s.id),'nav-item');nav.dataset.section=s.id;nav.append(icon(s.id),el('span',t(s.ru,s.en)));nav.dataset.tooltip=t(s.ru,s.en);nav.setAttribute('aria-label',nav.dataset.tooltip);nav.classList.toggle('active',section===s.id);if(section===s.id)nav.setAttribute('aria-current','page');$('sectionNav').append(nav);
      for(const g of s.groups)for(const r of g.rows)index.push({section:s.id,key:r.store+'-'+r.key,title:t(r.ru,r.en),path:t(s.ru,s.en)+' → '+t(g.ru,g.en),hay:[s.ru,s.en,g.ru,g.en,r.ru,r.en,r.hint,r.enHint,r.key,r.tags,...r.options.flatMap(o=>[o.ru,o.en])].join(' ').toLowerCase().replaceAll('ё','е')});
    }
    for(const f of window.aruniFeatureGallery.entries)index.push({section:'features',key:'features-'+f.id,title:t(f.ru,f.en),path:t('Возможности Aruni','Aruni features')+' → '+t(f.group,f.enGroup),hay:[f.ru,f.en,f.desc,f.enDesc,f.detail,f.enDetail,f.group,f.enGroup].join(' ').toLowerCase().replaceAll('ё','е')});
    renderSection();showSearch();status();resizePanel();
  }
  let interfacePreview;
  function renderToolbarPreview(card, controls){
    const preview=el('div',undefined,'interface-toolbar-preview');
    const strip=el('div',undefined,'interface-toolbar-strip');
    const fixed=(glyph,ru,en)=>{
      const item=el('span',undefined,'interface-toolbar-icon');
      item.title=t(ru,en);
      item.append(icon(glyph));
      return item;
    };
    const configurable=(key,glyph)=>{
      const control=controls.find(r=>r.key===key);
      const item=button('',()=>set(control,get(control)===false),'interface-toolbar-icon');
      item.id='control-settings-'+key;
      item.title=t(control.ru,control.en);
      item.setAttribute('aria-label',item.title);
      item.append(icon(glyph));
      return item;
    };
    const address=el('div',undefined,'interface-preview-address');
    address.append(icon('vpn'),el('span','aruni.com'),configurable('showFavorites','favorite'));
    const downloads=fixed('download','Загрузки','Downloads');
    strip.append(fixed('sidebar','Боковая панель','Sidebar'),fixed('back','Назад','Back'),
      configurable('showHome','startup'),configurable('vpnToolbarVisible','connect'),address,
      downloads,fixed('add','Новая вкладка','New tab'),fixed('more','Меню','Menu'));
    const legend=el('div',undefined,'interface-toolbar-legend');
    for(const [kind,ru,en] of [
      ['fixed','Постоянные','Fixed'],['on','Включены','Enabled'],['off','Отключены','Disabled']
    ]){
      const label=el('span',t(ru,en));
      label.dataset.kind=kind;
      legend.append(label);
    }
    preview.append(strip,legend,el('small',t(
      'Нажмите на настраиваемую иконку, чтобы изменить её видимость.',
      'Click a configurable icon to change its visibility.'
    )));
    card.append(preview);
    interfacePreview=()=>{
      for(const control of controls){
        $(`control-settings-${control.key}`).setAttribute('aria-pressed',String(get(control)!==false));
      }
      const dynamic=current.settings.downloadsMode!=='always';
      downloads.dataset.dynamic=String(dynamic);
      downloads.title=dynamic?t('Загрузки во время скачивания','Downloads during downloads'):t('Загрузки всегда видны','Downloads always visible');
      for(const input of card.querySelectorAll('input[name=settings-downloadsMode]')){
        input.checked=input.value===current.settings.downloadsMode;
      }
    };
  }

  function renderBookmarksPreview(card, control){
    const root=el('div',undefined,'interface-bookmarks-preview');
    root.id='control-settings-'+control.key;
    root.tabIndex=-1;
    root.append(el('p',t('Выберите, когда показывать панель закладок в браузере.',
      'Choose when to show the bookmarks bar in the browser.')));
    const grid=el('div',undefined,'interface-bookmarks-grid');
    const examples=[
      ['site','Обычный сайт','Website','example.com'],
      ['newTab','Новая вкладка','New tab',t('Новая вкладка','New tab')],
      ['home','Домашняя страница','Home page','google.com']
    ].map(([kind,ru,en,url])=>{
      const example=el('div',undefined,'interface-bookmark-example');
      const surface=el('div',undefined,'interface-bookmark-surface');
      surface.append(el('div',url,'interface-bookmark-address'));
      const bar=el('div',undefined,'interface-bookmark-bar');
      for(const [glyph,name] of [['search','Google'],['more','GitHub']]){
        const bookmark=el('span');
        bookmark.append(icon(glyph),el('span',name));
        bar.append(bookmark);
      }
      const page=el('div',kind==='site'?'':kind==='home'?'Google':'Aruni','interface-bookmark-page');
      page.dataset.kind=kind;
      page.append(el('span'));
      surface.append(bar,page);
      const status=el('small');
      example.append(surface,el('b',t(ru,en)),status);
      grid.append(example);
      return {kind,bar,status};
    });
    const options=el('fieldset',undefined,'interface-bookmarks-options');
    options.append(el('legend',t(control.ru,control.en)));
    const radios=control.options.map(option=>{
      const label=el('label');
      const input=el('input');
      input.type='radio';
      input.name=control.key;
      input.value=option.value;
      input.onchange=()=>set(control,input.value);
      label.append(input,el('span',t(option.ru,option.en)));
      options.append(label);
      return input;
    });
    const legacy=el('small');
    root.append(grid,options,legacy);
    card.append(root);
    const update=()=>{
      const mode=get(control);
      const iconsOnly=current.settings.bookmarksIconsOnly===true;
      legacy.hidden=mode!=='home'&&mode!=='auto';
      legacy.textContent=mode==='home'
        ?t('Текущий режим: только на домашней странице.','Current mode: home page only.')
        :t('Текущий режим: при наведении.','Current mode: on hover.');
      for(const input of radios)input.checked=input.value===mode;
      const pageKey=kind=>{
        const mode=current.settings[kind+'Mode'];
        return mode==='custom'?current.settings[kind+'Url']:mode;
      };
      const samePage=pageKey('home')===pageKey('newTab');
      for(const {kind,bar,status} of examples){
        const pageMode=mode==='home'||mode==='newTab';
        const visible=mode==='always'||(pageMode&&(mode===kind||(kind!=='site'&&samePage)));
        bar.hidden=!visible;
        bar.classList.toggle('icons-only',iconsOnly);
        status.textContent=visible?t('Панель видна','Bar visible'):t('Панель скрыта','Bar hidden');
      }
    };
    const updateToolbar=interfacePreview;
    interfacePreview=()=>{
      updateToolbar?.();
      update();
    };
  }


  async function openHistoryTab(clear=false){
    await window.browserShell.openHistory(clear);
    await requestClose();
  }
  function renderHistoryCleanup(content){
    const card=el('article',undefined,'card settings-history');card.id='control-features-cleanup';card.tabIndex=-1;
    card.append(el('h3',t('Автоматическая очистка','Automatic cleanup')));
    const form=el('div'), status=el('p');
    status.setAttribute('role','status');
    card.append(form,status);
    content.append(card);

    function field(container,title,input){
      const label=el('label',undefined,'row');
      label.append(el('span',title),input);
      container.append(label);
      return input;
    }
    function checkbox(container,title,value){
      const input=el('input');input.type='checkbox';input.checked=value;
      return field(container,title,input);
    }
    function select(container,title,choices,value){
      const input=el('select');
      for(const [key,ru,en] of choices)input.add(new Option(t(ru,en),key));
      input.value=value;
      return field(container,title,input);
    }

    invoke('history.cleanup.read').then(options=>{
      if(!options||!card.isConnected)return;
      const interval=el('input');
      interval.type='number';interval.min='1';interval.max='365';interval.value=options.interval;
      const onExit=checkbox(form,t('Очищать при закрытии браузера','Clean when the browser closes'),options.onExit);
      const scheduled=checkbox(form,t('Очищать по расписанию','Clean on a schedule'),options.scheduled);
      field(form,t('Интервал','Interval'),interval);
      const unit=select(form,t('Единица интервала','Interval unit'),[
        ['minutes','Минуты','Minutes'],['hours','Часы','Hours'],['days','Дни','Days'],
      ],options.unit);
      const range=select(form,t('Период удаления','Time range to clear'),[
        ['hour','Последний час','Last hour'],['day','Последние 24 часа','Last 24 hours'],
        ['week','Последние 7 дней','Last 7 days'],['month','Последние 4 недели','Last 4 weeks'],
        ['all','Всё время','All time'],
      ],options.range);
      const types=el('fieldset');types.append(el('legend',t('Типы данных','Data types')));
      form.append(types);
      const choices=[
        ['history','История посещений','Browsing history'],
        ['downloads','История загрузок','Download history'],
        ['cache','Кеш','Cache'],
        ['cookies','Cookies','Cookies'],
        ['storage','Локальные данные сайтов','Local site data'],
      ];
      const flags=Object.fromEntries(choices.map(([key,ru,en])=>[
        key,checkbox(types,t(ru,en),options[key]),
      ]));
      const exceptions=el('textarea');
      exceptions.rows=3;exceptions.maxLength=8192;exceptions.value=options.exceptions;
      exceptions.placeholder=t('Один домен на строку','One domain per line');
      field(form,t('Домены, данные которых сохраняются','Domains to keep'),exceptions);
      const actions=el('div',undefined,'settings-history-controls');
      const save=button(t('Сохранить','Save'),()=>persist(false));
      const run=button(t('Очистить сейчас…','Clean now…'),()=>{
        dialog(t('Очистить выбранные данные?','Clear selected data?'),box=>{
          const confirm=button(t('Очистить','Clear'),async()=>{
            confirm.disabled=true;
            const success=await persist(true);
            if(success)$('actionDialog').close();
            else $('actionMessage').textContent=status.textContent;
            confirm.disabled=false;
          });
          box.append(confirm);
        });
      });
      actions.append(save,run);form.append(actions);

      async function persist(execute){
        if(!interval.reportValidity())return false;
        save.disabled=run.disabled=true;
        try{
          const values=Object.fromEntries(Object.entries(flags).map(([key,input])=>[key,input.checked]));
          await invoke('history.cleanup.save',{
            ...values,onExit:onExit.checked,scheduled:scheduled.checked,interval:interval.valueAsNumber,
            unit:unit.value,range:range.value,exceptions:exceptions.value,
          });
          if(execute){
            await invoke('history.cleanup.run',true);
          }
          status.textContent=execute?t('Данные очищены.','Data cleared.'):t('Настройки сохранены.','Settings saved.');
          return true;
        }catch{
          status.textContent=execute?t('Не удалось очистить данные.','Could not clear data.'):t('Не удалось сохранить настройки. Проверьте интервалы и домены.','Could not save settings. Check the interval and domains.');
          return false;
        }finally{
          save.disabled=run.disabled=false;
        }
      }
    }).catch(()=>{
      status.textContent=t('Настройки очистки недоступны.','Cleanup settings are unavailable.');
    });
  }
  function renderHistory(content){
    const card=el('article',undefined,'card');
    const line=el('div',undefined,'row');
    const title=el('span');
    title.append(el('b',t('История посещений','Browsing history')));
    if(state.incognito){
      title.append(el('small',t('История недоступна в инкогнито.','History is unavailable in incognito.')));
    }else{
      line.append(button(t('Открыть историю','Open history'),()=>openHistoryTab().catch(report)));
    }
    line.prepend(title);
    card.append(line);
    content.append(card);
    if(!state.incognito)renderHistoryCleanup(content);
  }
  function renderFeatures(content){window.aruniFeatureGallery.render(content,{t,openSection,report,settings:{adblock:current.rules?.blocking?.enabled},openOverview:async()=>{await queue;await window.browserShell.setOverview(true);await requestClose();}});}
  function renderAboutVersions(){
    const grid=el('div',undefined,'about-bento');
    const bundled=new Map(bundledComponentVersions);
    const aruni=state.update?.aruni;
    const groups=[
      ['Браузер','Browser','globe', [['Aruni',aruni],['Chromium',state.update?.chromium]]],
      ['VPN','VPN','vpn', [['Xray Core',null,'xray'],['TSudoku',null,'tsudoku'],['VPN Host',aruni]]],
      ['Блокировка рекламы','Ad blocking','privacy', [['Aruni Adblock'],['Adblock Engine']]],
      ['Распознавание речи','Speech recognition','microphone', [['Whisper.cpp'],['Whisper Tiny']]],
      ['Перевод','Translation','translation', [['Bergamot Translator'],['Bergamot WASM'],['tinyld'],['VOT',bundled.get('Voice Over Translation')]]],
      ['QR-коды','QR codes','qr', [['qrcode-generator'],['ZXing-WASM']]],
      ['Распознавание текста','Text recognition','scan', [['Tesseract.js'],['Tesseract.js Core'],['Tesseract Data EN',bundled.get('Tesseract data (EN)')],['Tesseract Data RU',bundled.get('Tesseract data (RU)')]]],
      ['Режим чтения','Reader mode','reading', [['Readability',bundled.get('Readability')?.replace(/^SHA-256\s+/,'')]]],
      ['Системные компоненты','System components','general', [['MCP Bridge',aruni],['Update Core','2.0'],['Connect Installer Core']]]
    ];
    for(const [ru,en,symbol,items] of groups){
      const card=el('section',undefined,'about-component-card');
      const heading=el('h4');heading.append(icon(symbol),el('span',t(ru,en)));
      const list=el('dl',undefined,'about-version-list');
      for(const [name,value=bundled.get(name),id] of items){
        const row=el('div',undefined,'about-version-row');
        const version=el('dd',id?t('Определение…','Reading…'):value||'—');
        row.append(el('dt',name),version);list.append(row);
        if(id)window.aruniComponents.status(id).then(result=>{
          if(version.isConnected)version.textContent=result.installed?.replace(/^v(?=\d)/i,'')||t('Не определена','Unknown');
        }).catch(()=>{if(version.isConnected)version.textContent=t('Не определена','Unknown');});
      }
      card.append(heading,list);grid.append(card);
    }
    return grid;
  }
  function aboutLink(label,url){
    const link=el('a',label,'about-link');link.href=url;
    link.addEventListener('click',e=>{e.preventDefault();window.browserShell.openTab(url).catch(report);});
    return link;
  }
  function aboutLicenses(){
    dialog(t('Лицензионная информация','License information'),box=>{
      const links=[
        ['Chromium','https://chromium.googlesource.com/chromium/src/+/main/LICENSE'],
        ['Aruni Adblock','https://github.com/sanderstripa/aruni/tree/main/adblock/notices'],
        ['Whisper.cpp','https://github.com/sanderstripa/aruni/tree/main/ui/speech'],
        [t('Перевод, QR и OCR','Translation, QR and OCR'),'https://github.com/sanderstripa/aruni/blob/main/ui/third_party/notices/THIRD-PARTY.md'],
        ['Voice Over Translation','https://github.com/sanderstripa/aruni/blob/main/ui/third_party/vot/LICENSE'],
        ['Readability','https://github.com/sanderstripa/aruni/blob/main/ui/third_party/Readability.LICENSE.md'],
        ['Xray Core','https://github.com/XTLS/Xray-core/blob/main/LICENSE'],
        ['TSudoku','https://github.com/SUDOKU-ASCII/tsudoku']
      ];
      for(const [label,url] of links)box.append(aboutLink(label,url));
    });
  }
  function renderAboutProject(content){
    const footer=el('footer',undefined,'about-footer');
    const github=aboutLink('GitHub','https://github.com/sanderstripa/aruni');github.append(icon('open'));
    footer.append(el('span',t('О проекте','About the project')),github,button(t('Лицензионная информация','License information'),aboutLicenses,'about-license-link'),el('strong','by Connect'));
    content.append(footer);
  }
  function renderSection(){interfacePreview=null;const content=$('sectionContent');content.replaceChildren();content.dataset.section=section;const s=sections.find(x=>x.id===section);if(!s)return;const h=el('header',undefined,'section-heading');const words=el('div');words.append(el('p',t(s.hint,s.enHint)));h.append(icon(s.id),words);if(section==='about'){
      const logo=el('img');logo.src='aruni-icon-new.png';logo.width=60;logo.height=60;logo.alt='';
      h.classList.add('about-hero');
      h.replaceChildren(logo,el('h2','Aruni'));
      h.append(el('p','Developer Preview'));
    }
    if(section!=='features')content.append(h);
    if(section==='history')renderHistory(content);
    if(section==='features')renderFeatures(content);
    for(const g of s.groups){if(g.rows.some(r=>r.key==='checkUpdates')){
      const updates=el('div',undefined,'row about-updates');updates.id='control-settings-checkUpdates';updates.tabIndex=-1;
      const status=el('strong','','about-update-status');status.setAttribute('role','status');
      const statusGroup=el('div',undefined,'about-update-copy');statusGroup.append(status,el('small','','about-update-time'));
      const progress=el('progress');progress.hidden=true;
      progress.setAttribute('aria-label',t('Ход скачивания','Download progress'));
      updates.append(statusGroup,button('',updateBrowser),progress);content.append(updates);queueMicrotask(refreshUpdate);continue;
    }const card=el('article',undefined,'card');card.append(el('h3',t(g.ru,g.en)));
      if(section==='startup'&&g!==weather)card.classList.add('startup-page-group');
      if(g===weather)card.querySelector('h3').prepend(icon('weather'));
      const toolbarControls=g.rows.filter(r=>r.type==='toolbarIcon');
      if(toolbarControls.length)renderToolbarPreview(card,toolbarControls);
      for(const r of g.rows){
        if(r.type==='toolbarIcon')continue;
        if(r.type==='bookmarkPreview'){renderBookmarksPreview(card,r);continue;}
        const n=el('div',undefined,'row'+(r.type==='textarea'?' long':''));n.id='control-'+r.store+'-'+r.key;n.tabIndex=-1;const text=el('span');text.append(el('b',t(r.ru,r.en)));if(r.hint)text.append(el('small',t(r.hint,r.enHint)));if(r.key==='import'){const last=window.aruniBrowserImport?.lastImport?.();if(last){const when=new Date(last.at).toLocaleDateString(t('ru-RU','en-US'),{day:'numeric',month:'long'});text.append(el('small',t('Последний импорт: '+when+' · '+last.source+(last.profile?' · '+last.profile:'')+' · добавлено '+Number(last.imported||0).toLocaleString('ru-RU'),'Last import: '+when+' · '+last.source+(last.profile?' · '+last.profile:'')+' · '+Number(last.imported||0).toLocaleString('en-US')+' added'),'import-last'));}}n.append(text);
        if(r.type==='metrics'){n.replaceChildren();card.append(n);monitor(n);continue}
        if(r.type==='extensionCatalog'){
          n.classList.add('long');n.replaceChildren();card.querySelector('h3')?.remove();
          const controls=el('div',undefined,'extension-controls');
          controls.append(button(t('Установленные','Installed'),()=>placeExtensions('installed')),
            button(t('Chrome Web Store','Chrome Web Store'),()=>placeExtensions('store')));
          const help=el('details',undefined,'extension-help');help.append(el('summary',t('Локальная установка и совместимость','Local installation and compatibility')));
          help.append(el('p',t('Для локальной установки включите «Режим разработчика» ниже и нажмите «Загрузить распакованное расширение». Выберите папку с manifest.json. Разрешения и удаление доступны в карточке расширения.','For local installation, enable Developer mode below and choose Load unpacked. Select the folder containing manifest.json. Permissions and removal are available on each extension card.'),'note'));
          help.append(el('p',t('Совместимость зависит от расширения. Функции, требующие панели Chrome, могут быть недоступны в оболочке Aruni.','Compatibility depends on the extension. Features requiring the Chrome toolbar may be unavailable in the Aruni shell.'),'note'));
          help.addEventListener('toggle',scheduleExtensions);n.append(controls,help);
          const host=el('div',undefined,'extensions-surface');host.id='extensionsSurface';n.append(host);
          const pins=el('div',undefined,'extension-pin-list');pins.id='extensionPins';n.insertBefore(pins,host);
          renderExtensionPins(pins);
          card.append(n);requestAnimationFrame(()=>placeExtensions());continue;
        }
        if(r.key==='defaultBrowser')text.append(el('small',t(state.capabilities?.defaultBrowser?'Aruni используется как браузер по умолчанию':'Aruni не является браузером по умолчанию',state.capabilities?.defaultBrowser?'Aruni is the default browser':'Aruni is not the default browser')));if(r.type==='vpnProfiles'){text.remove();n.classList.add('long');const host=el('div',undefined,'vpn-profile-manager');n.append(host);window.aruniVpnSettings.render(host);}else if(r.type==='mcpPanel'){text.remove();n.classList.add('long');const host=el('div',undefined,'mcp-panel');n.append(host);window.aruniMcpSettings.render(host);}else if(r.type==='mcpAllowlist'){text.remove();n.classList.add('long');const host=el('div',undefined,'mcp-panel');n.append(host);window.aruniMcpSettings.renderAllowlist(host);}else if(r.type==='mcpAudit'){text.remove();n.classList.add('long');const host=el('div',undefined,'mcp-panel');n.append(host);window.aruniMcpSettings.renderAudit(host);}else if(r.type==='components'){text.remove();n.classList.add('long');const host=el('div',undefined,'component-manager');n.append(host);window.aruniComponents.render(host);}else if(r.type==='action'){if(r.key==='versions'){n.classList.add('long','about-versions');card.classList.add('about-components');n.replaceChildren(renderAboutVersions());}else n.append(button(r.key==='defaultBrowser'?t(state.capabilities?.defaultBrowser?'Настройки Windows':'Сделать основным',state.capabilities?.defaultBrowser?'Windows settings':'Make default'):t('Открыть','Open'),()=>runAction(r.key)));}
        else if(r.type==='segments'){const box=el('div',undefined,'segments');box.setAttribute('role','radiogroup');box.setAttribute('aria-label',t(r.ru,r.en));for(const o of r.options){const label=el('label'),input=el('input');input.type='radio';input.name=r.store+'-'+r.key;input.value=o.value;input.checked=get(r)===o.value;input.onchange=()=>{const kind={startupPage:'startup',newTabMode:'newTab',homeMode:'home'}[r.key];if(kind&&input.value!=='custom')$('control-settings-'+kind+'Url').querySelector('input').removeAttribute('data-custom-mode');if(kind&&input.value==='custom'&&!current.settings[kind+'Url']){const target=$('control-settings-'+kind+'Url');target.hidden=false;const field=target.querySelector('input');field.disabled=false;field.dataset.customMode=kind+'Mode';field.focus();return;}set(r,o.value);};label.append(input,el('span',t(o.ru,o.en)));box.append(label);}n.append(box);}
        else{const input=el(r.type==='select'?'select':r.type==='textarea'?'textarea':'input');input.id=r.store==='settings'?r.key:r.store+'-'+r.key;input.setAttribute('aria-label',t(r.ru,r.en));if(r.type==='select'){for(const o of (r.store==='reader'&&r.key==='font'&&current.readerFonts?current.readerFonts.map(f=>opt(f.id,f.label)):r.options))input.append(new Option(t(o.ru,o.en),o.value));if(r.store==='reader'&&r.key==='size'&&!r.options.some(o=>o.value===get(r)))input.append(new Option(String(get(r)),get(r)));input.value=get(r);}else{if(r.type!=='textarea')input.type=r.type==='toggle'?'checkbox':r.type==='url'?'url':'text';if(r.type==='toggle')input.checked=get(r)!==false;else input.value=get(r)||'';if(r.type==='url')input.placeholder='google.com';if(r.key==='downloadPath'){input.placeholder=t('Папка загрузок Windows','Windows downloads folder');input.title=input.value;}}
          input.onchange=()=>{if(r.key.endsWith('Mode')&&['startupMode','newTabMode','homeMode'].includes(r.key)&&input.value==='custom'&&!current.settings[r.key.replace('Mode','Url')]){const target=$('control-settings-'+r.key.replace('Mode','Url'));target.hidden=false;const field=target.querySelector('input');field.disabled=false;field.dataset.customMode=r.key;field.focus();return;}set(r,r.type==='toggle'?input.checked:input.value);};if(['text','url','textarea'].includes(r.type))input.onkeydown=e=>{if(e.key==='Enter'&&r.type!=='textarea'){e.preventDefault();input.blur();}};if(r.store==='settings'&&r.type==='toggle')input.dataset.setting=r.key;n.append(input);if(r.key==='homeWeatherCity')attachCities(input,n,r);}
        if(section==='startup'&&r.type==='segments'){
          n.classList.add('page-choice');
          if(r.key!=='startupPage')text.remove();
        }
        if(r.key==='performanceMode'){
          n.classList.add('long','mode-choice');text.remove();
          n.querySelectorAll('label').forEach((label,i)=>{
            label.prepend(icon(['general','leaf','performance'][i]));
            label.append(el('small',[t('По настройкам ниже','Use settings below'),t('Пауза через минуту','Pause after a minute'),t('Без приостановки','Keep tabs running')][i]));
          });
        }
        if(r.key==='optimizeNow')n.querySelector('button').textContent=t('Приостановить сейчас','Pause now');
        if(r.store==='permissions')n.prepend(icon(r.key));
        if(section==='privacy'&&r.type==='action'){
          const btn=n.querySelector('button');btn.replaceChildren(icon('chevron'));btn.setAttribute('aria-label',t(r.ru,r.en));
          n.classList.add('action-link');
          if(['clearData','siteData','passwords'].includes(r.key))n.prepend(icon({clearData:'remove',siteData:'globe',passwords:'key'}[r.key]));
          n.onclick=e=>{if(!btn.contains(e.target))btn.click()};
        }
        if(r.key==='downloadPath'){
          n.classList.add('folder-line');n.prepend(icon('folder'));
          const field=n.querySelector('input');text.append(field);field.oninput=()=>field.title=field.value;
        }
        if(['chooseFolder','openFolder'].includes(r.key)){
          const btn=n.querySelector('button');btn.id=n.id;
          if(r.key==='chooseFolder')btn.textContent=t('Изменить…','Change…');
          card.querySelector('.folder-line').append(btn);continue
        }
        if(section==='profiles'){
          const btn=n.querySelector('button');
          if(r.key==='createProfile')btn.textContent=t('Создать','Create');
          if(r.key==='profileList'){
            n.prepend(icon('profiles'));text.replaceChildren(el('small',t('Текущий профиль','Current profile')),el('b',state.profiles?.find(p=>p.active)?.name||state.activeProfile));
            btn.textContent=t('Управление','Manage');
          }
          if(['import','importFile'].includes(r.key)){
            n.prepend(icon(r.key==='import'?'globe':'file'));btn.textContent=t('Импортировать','Import');
          }
          if(r.key==='incognito'){n.prepend(icon('private'));text.firstChild.textContent=t('Приватный просмотр','Private browsing');btn.textContent=t(r.ru,r.en)}
        }
        card.append(n);
      }
      if(section==='vpn'&&card.querySelector('.vpn-profile-manager')){
        const add=button(t('+ Добавить','+ Add'),()=>{const form=card.querySelector('details');form.open=!form.open;if(form.open)form.querySelector('input').focus()});
        add.classList.add('add-connection');card.querySelector('h3').append(add);
      }
      if(section==='profiles'&&card.querySelector('#control-settings-import')){
        card.classList.add('import-methods');
        const last=card.querySelector('.import-last');if(last)card.append(last);
      }
      content.append(card);
    }if(section==='about')renderAboutProject(content);updateConditional();
  }

  async function renderExtensionPins(host){
    const profile=current.profile;
    try{
      const data=await window.browserShell.extensions('list',{profile});
      if(!host.isConnected||current?.profile!==profile)return;
      const signature=JSON.stringify((data.items||[]).map(e=>[e.id,e.enabled,e.pinned,e.version]));if(host.dataset.signature===signature)return;host.dataset.signature=signature;
      host.replaceChildren();host.append(el('b',t('Значки на панели после VPN','Toolbar icons after VPN')));
      for(const item of (data.items||[]).filter(e=>e.action)){
        const row=el('label',undefined,'extension-pin-row');
        if(/^data:image\//.test(item.icon||'')){const image=el('img');image.src=item.icon;image.alt='';row.append(image);}
        row.append(el('span',item.name));const toggle=el('input');toggle.type='checkbox';toggle.checked=item.pinned;toggle.disabled=!item.enabled;toggle.dataset.extensionId=item.id;toggle.setAttribute('aria-label',t('Показывать на панели: ','Show in toolbar: ')+item.name);
        toggle.onchange=async()=>{const wanted=toggle.checked;toggle.disabled=true;try{await window.browserShell.extensions('pin',{profile,id:item.id,pinned:wanted});}catch(error){toggle.checked=!wanted;report(error);}finally{toggle.disabled=!item.enabled;scheduleExtensions();}};
        row.append(toggle);host.append(row);
      }
      if(!(data.items||[]).some(e=>e.action))host.append(el('small',t('Установите расширение с кнопкой действия, чтобы закрепить его значок.','Install an extension with a toolbar action to pin its icon.')));
      scheduleExtensions();
    }catch(error){if(host.isConnected){host.textContent=error.message;report(error);}}
  }
  setInterval(()=>{const host=$('extensionPins');if(current&&section==='extensions'&&host)renderExtensionPins(host);},3000);
  let extensionFrame=0;
  function placeExtensions(page){
    const host=$('extensionsSurface'),viewport=$('settingsContent');
    const visible=section==='extensions'&&host&&host.getClientRects().length&&!$('actionDialog').open&&!$('settingsSearch').value.trim();
    if(!visible)return invoke('extensions',{visible:false}).catch(report);
    const rect=host.getBoundingClientRect(),clip=viewport.getBoundingClientRect();
    const x=Math.max(0,rect.left,clip.left),y=Math.max(0,rect.top,clip.top);
    const right=Math.min(innerWidth,rect.right,clip.right),bottom=Math.min(innerHeight,rect.bottom,clip.bottom);
    if(right<=x||bottom<=y)return invoke('extensions',{visible:false}).catch(report);
    return invoke('extensions',{visible:true,x,y,width:right-x,height:bottom-y,...(page?{page}:{})}).catch(report);
  }
  function scheduleExtensions(){cancelAnimationFrame(extensionFrame);extensionFrame=requestAnimationFrame(()=>placeExtensions());}
  window.addEventListener('resize',scheduleExtensions);
  $('settingsContent').addEventListener('scroll',scheduleExtensions);
  $('actionDialog').addEventListener('close',scheduleExtensions);
  new MutationObserver(scheduleExtensions).observe($('actionDialog'),{attributes:true,attributeFilter:['open']});

  // Own the Settings transition separately from viewport-resize cancellation.
  // Resizing the native panel must not cancel the renderer fade.
  const sectionAnimations=new Set();
  function prepareSectionMotion(id,target){
    for(const animation of sectionAnimations)animation.cancel();sectionAnimations.clear();
    return {changed:id!==section||!!target, enteringSection:!!id&&!section};
  }
  function finishSectionMotion({changed,enteringSection}){
    if(!changed)return;
    const reduced=window.aruniMotion.reduced;
    const tokens=getComputedStyle(document.documentElement);
    const duration=parseFloat(tokens.getPropertyValue(reduced?'--motion-reduced':'--motion-surface'));
    const easing=tokens.getPropertyValue('--motion-enter').trim();
    const content=$('settingsContent');
    for(const node of [content,...(enteringSection?[document.querySelector('aside')]:[])]){
      const animation=node.animate([{opacity:.72,transform:reduced?'none':'translateY(5px)'},{opacity:1,transform:'none'}],
        {duration,easing});
      sectionAnimations.add(animation);
      animation.finished.then(scheduleExtensions,()=>{}).finally(()=>sectionAnimations.delete(animation));
    }
  }

  function openSection(id,target,fromCard=false){if(section==='extensions')invoke('extensions',{visible:false}).catch(report);const previous=section;const transition=prepareSectionMotion(id,target,fromCard);section=id;$('settingsSearch').value='';document.querySelector('main').dataset.view=id?'section':'home';document.querySelector('aside').hidden=!id;$('homeCards').hidden=!!id;$('sectionContent').hidden=!id;$('searchResults').hidden=true;render();$('settingsContent').scrollTop=0;if(target){const n=$('control-'+target);if(n){if(n.hidden){n.hidden=false;n.querySelector('span').append(el('small',t('Выберите «Указанный адрес», чтобы изменить эту страницу.','Choose Custom address to edit this page.'),'search-mode-note'));}n.scrollIntoView({block:'center',behavior:'smooth'});n.classList.add('setting-highlight');n.focus({preventScroll:true});setTimeout(()=>n.classList.remove('setting-highlight'),2200);}}else if(!id&&previous)document.querySelector('#homeCards [data-section="'+previous+'"]')?.focus({preventScroll:true});else $('settingsContent').focus({preventScroll:true});cancelAnimationFrame(resizeFrame);applyPanelHeight();finishSectionMotion(transition);}
  function showSearch(){scheduleExtensions();resizePanel();window.aruniMotion.cancel();const query=$('settingsSearch').value.trim().toLowerCase().replaceAll('ё','е');$('clearSearch').hidden=!query;$('searchResults').hidden=!query;$('homeCards').hidden=!!query||!!section;$('sectionContent').hidden=!!query||!section;if(!query)return;const box=$('searchResults');box.replaceChildren();const results=index.filter(x=>query.split(/\s+/).every(word=>x.hay.includes(word)));for(const r of results){const b=button('',()=>openSection(r.section,r.key),'result');const text=el('span');text.append(el('strong',r.title),el('small',r.path));b.append(icon(r.section),text);box.append(b);}if(!results.length)box.append(el('p',t('Ничего не найдено','No settings found'),'note'));}
  async function requestClose(){window.aruniMotion.cancel();await queue;await invoke('close').catch(report);}
  function dialog(title,build){$('actionTitle').textContent=title;$('actionMessage').textContent='';$('actionContent').replaceChildren();build($('actionContent'));if(!$('actionDialog').open)$('actionDialog').showModal();}
  async function runAction(key){if(key==='optimizeNow'){await window.browserShell.optimizeBackgroundTabs();$('dataMessage').textContent=t('Оптимизация фоновых вкладок запущена.','Background tab optimization has started.');return;}if(key==='history'||key==='clearData')return openHistoryTab(key==='clearData');if(key==='defaultBrowser')return invoke('defaultBrowser');if(key==='chooseFolder'){const path=await invoke('chooseFolder');if(path){current.settings.downloadPath=path;changed();renderSection();}return;}if(key==='openFolder')return invoke('openFolder');if(key==='incognito')return window.browserShell.newIncognito();if(key==='parseVpn'){const parsed=window.aruniParseVpnKey(current.vpn.link);Object.assign(current.vpn,parsed);changed();dialog(t('Ключ распознан','Key parsed'),box=>{for(const [ru,en,value] of [['Протокол','Protocol',parsed.protocol],['Сервер','Server',parsed.address],['Название из ключа','Label from key',parsed.region]])box.append(el('p',t(ru,en)+': '+value));box.append(el('p',t('Конфигурация сохраняется автоматически.','Configuration is saved automatically.'),'note'));});return;}
    if(key==='vpnStatus'){const result=await window.vpn.send('status');dialog(t('Состояние VPN','VPN status'),box=>{box.append(el('p',result?.error||t(result?.connected?'Подключён':'Отключён',result?.connected?'Connected':'Disconnected')));});return;}
    if(key==='siteData')return window.aruniSettingsData.siteData();
    if(key==='videoOptions')return window.aruniVideoSettings.open();
    if(key==='weatherPermission')return editWeatherPermission();
    if(key==='weatherCredits')return dialog(t('Источники погоды','Weather sources'),box=>{const link=el('a','Weather data by Open-Meteo.com');link.href='https://open-meteo.com/';link.onclick=e=>{e.preventDefault();window.browserShell.openTab(link.href);};const license=el('a','CC BY 4.0');license.href='https://creativecommons.org/licenses/by/4.0/';license.onclick=e=>{e.preventDefault();window.browserShell.openTab(license.href);};box.append(link,el('p',t('Температура округляется, условия представлены значками.','Temperatures are rounded and conditions are represented by icons.'),'note'),license);});
    if(key==='adblockFilters')return editAdblockFilters();
    if(key==='exceptions'||key==='adblockExceptions')return editExceptions(key==='adblockExceptions');
    if(window.aruniSettingsData)return window.aruniSettingsData.action(key);
  }
  async function editAdblockFilters(){
    const api=window.browserShell;
    const initial=await api.adblockStatus();
    dialog(t('Списки фильтров','Filter lists'),box=>{
      const status=el('p',undefined,'note');
      status.setAttribute('role','status');
      function show(result){
        const updated=result.lastSuccessfulUpdate;
        status.textContent=result.lastUpdateError||(!result.ready
          ?t('Блокировщик недоступен','Ad blocker unavailable')
          :updated
            ?t('Последнее обновление','Last updated')+' · '+new Date(updated*1000).toLocaleString()
            :t('Используются списки из сборки','Using bundled lists'));
      }
      const refresh=button(t('Обновить списки фильтров','Update filter lists'),async()=>{
        refresh.disabled=true;
        status.textContent=t('Загрузка и компиляция фильтров…','Downloading and compiling filters…');
        try{show(await api.updateAdblockFilters());}
        catch(error){status.textContent=error.message;}
        finally{refresh.disabled=false;}
      });
      refresh.disabled=!initial.ready;
      show(initial);
      box.append(status,refresh);
    });
  }
  function editWeatherPermission(){dialog(t('Геолокация погоды','Weather location'),box=>{const select=el('select');select.setAttribute('aria-label',t('Доступ к местоположению','Location access'));select.append(new Option(t('Разрешить','Allow'),'0'),new Option(t('Не разрешать','Do not allow'),'2'));select.value=String(current.rules.sites['aruni://home']?.geolocation??2);select.onchange=()=>{current.rules.sites['aruni://home']={...(current.rules.sites['aruni://home']||{}),geolocation:Number(select.value)};changed();};box.append(select,el('p',t('Windows также должен разрешать доступ к местоположению. Координаты округляются до района и передаются только погодному сервису Open-Meteo.','Windows must also allow location access. Coordinates are rounded to the area and sent only to the Open-Meteo weather service.'),'note'));});}
  function editExceptions(blocking){dialog(t(blocking?'Исключения блокировки рекламы':'Исключения разрешений',blocking?'Ad blocking exceptions':'Permission exceptions'),box=>{const search=el('input');search.type='search';search.placeholder=t('Поиск по домену','Search domains');search.setAttribute('aria-label',search.placeholder);const list=el('div');box.append(search,list);const data=()=>blocking?current.rules.blocking.sites:current.rules.sites;
      function draw(){list.replaceChildren();for(const domain of Object.keys(data()).sort().filter(d=>d.includes(search.value.toLowerCase()))){const n=el('div',undefined,'profile-row');n.append(el('span',domain+(blocking?' · '+t(data()[domain]?'Блокировать':'Разрешать',data()[domain]?'Block':'Allow'):'')),button(t('Изменить','Edit'),()=>editDomain(domain,blocking)),button(t('Удалить исключение','Remove exception'),()=>{delete data()[domain];changed();draw();}));list.append(n);}if(!list.children.length)list.append(el('p',t('Исключений нет','No exceptions'),'note'));}
      search.oninput=draw;draw();const input=el('input');input.type='text';input.placeholder='example.com';input.setAttribute('aria-label',t('Домен','Domain'));box.append(input,button(t('Добавить сайт','Add site'),()=>{const u=new URL(input.value.includes('://')?input.value:'https://'+input.value);if(!['http:','https:'].includes(u.protocol)||!u.hostname||u.username||u.password)throw Error(t('Укажите HTTP/HTTPS-сайт','Enter an HTTP/HTTPS site'));editDomain(u.hostname.toLowerCase().replace(/\.$/,''),blocking);}),button(t('Сбросить все исключения','Reset all exceptions'),()=>{if(confirm(t('Сбросить все исключения этой группы?','Reset all exceptions in this group?'))){for(const k of Object.keys(data()))delete data()[k];changed();draw();}}));});}
  function editDomain(domain,blocking){dialog(domain,box=>{if(blocking){const select=el('select');select.append(new Option(t('По умолчанию','Default'),'default'),new Option(t('Разрешать рекламу','Allow ads'),'false'),new Option(t('Блокировать рекламу','Block ads'),'true'));select.value=current.rules.blocking.sites[domain]===undefined?'default':String(current.rules.blocking.sites[domain]);select.setAttribute('aria-label',t('Блокировка рекламы','Ad blocking'));select.onchange=()=>{if(select.value==='default')delete current.rules.blocking.sites[domain];else current.rules.blocking.sites[domain]=select.value==='true';changed();};box.append(select);}else for(const [key,ru,en] of permissionNames){const n=el('label',undefined,'row'),select=el('select');select.append(new Option(t('По умолчанию','Default'),'-1'));(key==='sound'?[t('Разрешать','Allow'),t('Приглушать','Mute'),t('Блокировать','Block')]:[t('Разрешать','Allow'),t('Спрашивать','Ask'),t('Блокировать','Block')]).forEach((text,i)=>select.append(new Option(text,i)));select.value=current.rules.sites[domain]?.[key]??-1;select.onchange=()=>{const rules=current.rules.sites[domain]||{};if(select.value==='-1')delete rules[key];else rules[key]=Number(select.value);if(Object.keys(rules).length)current.rules.sites[domain]=rules;else delete current.rules.sites[domain];changed();};n.append(el('span',t(ru,en)),select);box.append(n);}box.append(button(t('Все исключения','All exceptions'),()=>editExceptions(blocking)));});}
  $('settingsSearch').oninput=showSearch;$('clearSearch').onclick=()=>{$('settingsSearch').value='';showSearch();$('settingsSearch').focus();};$('closeSettings').onclick=requestClose;
  $('closeAction').onclick=()=>{$('actionDialog').close();$('actionContent').replaceChildren();};$('actionDialog').addEventListener('close',()=>{$('actionContent').replaceChildren();});
  document.addEventListener('keydown',e=>{if(e.altKey&&e.key==='ArrowLeft'&&section&&!document.querySelector('dialog[open]')){e.preventDefault();openSection('');}if(e.key==='Escape'&&!document.querySelector('dialog[open]')){e.preventDefault();requestClose();}if(e.target.closest('#sectionNav')&&['ArrowDown','ArrowUp','Home','End'].includes(e.key)){e.preventDefault();const buttons=[...$('sectionNav').children],i=buttons.indexOf(e.target);buttons[e.key==='Home'?0:e.key==='End'?buttons.length-1:(i+(e.key==='ArrowDown'?1:-1)+buttons.length)%buttons.length].focus();}});
  window.addEventListener('focus',()=>{if(section==='extensions'&&$('extensionPins'))renderExtensionPins($('extensionPins'));if(current)invoke('capabilities').then(capabilities=>{state.capabilities=capabilities;if(section==='general')renderSection();}).catch(()=>{});});
  document.addEventListener('keydown',e=>{
    if(e.ctrlKey&&e.key.toLowerCase()==='f'){e.preventDefault();$('settingsSearch').focus();}
    if(e.ctrlKey&&e.key.toLowerCase()==='w'){e.preventDefault();requestClose();}
    if(e.key!=='Tab')return;
    const root=document.querySelector('dialog[open]')||document.querySelector('main');
    const items=[...root.querySelectorAll('button:not(:disabled),input:not(:disabled),select:not(:disabled),textarea:not(:disabled),[tabindex="0"]')].filter(n=>n.getClientRects().length);
    const first=items[0],last=items.at(-1);if(!first)return;
    if(e.shiftKey&&(document.activeElement===first||!items.includes(document.activeElement))){e.preventDefault();last.focus();}
    else if(!e.shiftKey&&(document.activeElement===last||!items.includes(document.activeElement))){e.preventDefault();first.focus();}
  });
  // Home hugs its entries; sections retain the full desktop workspace.
  // Observe intrinsic content rather than shell height to avoid resize loops.
  let resizeFrame=0,lastPanelHeight=0;
  function measurePanelHeight(){
      const content=$('settingsContent'),style=getComputedStyle(content);
      if(!section&&!$('settingsSearch').value.trim()){
        const cards=[...$('homeCards').children],first=cards[0]?.getBoundingClientRect();
        const firstRow=cards.filter(card=>Math.abs(card.getBoundingClientRect().top-first?.top)<1);
        const rightColumn=firstRow.length>1?firstRow.at(-1):null;
        if(rightColumn){const search=document.querySelector('.search-box').getBoundingClientRect();
          document.querySelector('main').style.setProperty('--settings-search-width',Math.max(160,Math.floor(search.right-rightColumn.getBoundingClientRect().left))+'px');}
      }

      const searching=!!$('settingsSearch').value.trim();
      const entries=searching?$('searchResults'):$('homeCards');
      const height=section&&!searching?800:Math.min(800,Math.max(160,Math.ceil(
        document.querySelector('.settings-header').getBoundingClientRect().height+
        entries.getBoundingClientRect().height+parseFloat(style.paddingTop)+parseFloat(style.paddingBottom)+2)));
      const action=$('actionDialog');
      return action.open&&action.classList.contains('browser-import-dialog')?Math.max(height,640,Math.min(800,action.scrollHeight+40)):height;
  }
  function applyPanelHeight(){
    if(!current)return;
    const height=measurePanelHeight();
    if(height===lastPanelHeight)return;
    lastPanelHeight=height;
    invoke('resize',{height}).catch(report);
  }
  function resizePanel(){
    cancelAnimationFrame(resizeFrame);
    resizeFrame=requestAnimationFrame(applyPanelHeight);
  }
  const contentSize=new ResizeObserver(resizePanel);
  for(const node of [$('homeCards'),$('searchResults'),document.querySelector('.settings-header'),$('actionDialog')])contentSize.observe(node);
  window.addEventListener('resize',resizePanel);
  window.aruniSettingsProfileChanged=async()=>{window.aruniMotion.cancel();
    if($('actionDialog').open)$('actionDialog').close();
    const pending=queue;current=null;persisted=null;loaded=null;document.body.classList.remove('ready');
    await pending.catch(()=>{});queue=Promise.resolve();await window.aruniSettings.reload();
  };
  window.aruniSettingsRequestClose=requestClose;
  // Import 3.0: the shell can open Settings straight into an import action.
  function runRequestedAction(key){if(key==='bookmarkSettings'){openSection('interface','settings-bookmarksBarMode');return;}if(!['import','importFile','importHtml'].includes(key))return;Promise.resolve(window.aruniSettingsData?.action(key)).catch(report);}
  window.addEventListener('aruni-import-finished',()=>{if(current&&section==='profiles'&&!$('settingsSearch').value.trim())renderSection();});
  window.aruniSettings={runAction:runRequestedAction,t,el,button,dialog,report,invoke,changed,flush:()=>queue,get state(){return state;},get current(){return current;},get persisted(){return persisted;},get loaded(){return loaded;},reload:async()=>{if(reloading)return;reloading=true;try{persisted=await invoke('begin');loaded=clone(persisted);current=clone(persisted);state={...await window.browserShell.getState(),capabilities:await invoke('capabilities')};render();document.body.classList.add('ready');}finally{reloading=false;}},openSection};
  window.browserShell.onState(next=>{state={...next,capabilities:state.capabilities};if(!current&&loaded?.profile===next.activeProfileId){window.aruniSettings.reload().catch(report);return;}if(persisted&&next.activeProfileId!==persisted.profile){current=null;persisted=null;if($('actionDialog').open)$('actionDialog').close();document.body.classList.remove('ready');$('sectionContent').replaceChildren();$('homeCards').replaceChildren();report(t('Активный профиль изменился. Откройте настройки из него.','The active profile changed. Open settings from that profile.'));} });
  Promise.all([invoke('begin'),window.browserShell.getState(),invoke('capabilities'),window.aruniTypographyReady]).then(async ([snapshot,next,capabilities])=>{loaded=clone(snapshot);persisted=clone(snapshot);current=clone(snapshot);state={...next,capabilities};render();if(sections.some(section=>section.id===snapshot.requestedSection))openSection(snapshot.requestedSection);if(snapshot.requestedAction)queueMicrotask(()=>runRequestedAction(snapshot.requestedAction));document.body.classList.add('ready');document.querySelector('main').setAttribute('aria-busy','false');$('settingsSearch').focus();await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));cancelAnimationFrame(resizeFrame);const height=measurePanelHeight();await invoke('resize',{height});lastPanelHeight=height;await invoke('ready',{height});}).catch(report);
})();
