(() => {
  'use strict';
  // Shared by the settings overlay and the first-run capabilities tab.
  const groups=[
    ['Приватность и безопасность','Privacy and security',[
      ['vpn','vpn','VPN и маршрутизация','VPN and routing','VLESS с Xray, TSudoku 2.0 и маршрутизация сайтов без VPN.','VLESS with Xray, TSudoku 2.0 and direct site routing.','vpn','','Настройки VPN','VPN settings','protocols'],
      ['adblock','privacy','Блокировщик рекламы','Ad blocker','Блокировка рекламных запросов и трекеров, исключения и списки фильтров.','Block ad and tracking requests, with exceptions and filter lists.','privacy','blocking-contentBlocking','Настроить блокировку','Ad blocking settings','adblock'],
      ['cookies','cookie','Управление cookies','Cookie management','Aruni отклоняет необязательные cookies в поддерживаемых баннерах.','Aruni rejects optional cookies on supported banners.','privacy','settings-automaticCookieConsent','Настройки cookies','Cookie settings'],
      ['cleanup','history','Автоматическая очистка','Automatic cleanup','Очистка данных по расписанию или при закрытии браузера, с исключениями для сайтов.','Clear data on a schedule or on exit, with site exceptions.','history','features-cleanup','Настроить очистку','Cleanup settings']
    ]],
    ['Работа с контентом','Content tools',[
      ['translation','translation','Перевод','Translation','Локальный перевод страниц и текста для поддерживаемых языков, русская озвучка видео YouTube.','Local page and text translation for supported languages, and Russian YouTube voice-over.','translation','settings-translationTarget','Настройки перевода','Translation settings','translation'],
      ['reading','reading','Режим чтения','Reader mode','Упрощённое отображение статьи, выбор темы, шрифта и размера текста.','A simplified article view with adjustable theme, font and text size.','reading','reader-theme','Настройки чтения','Reader settings','reader'],
      ['ocr','scan','Распознавание текста','Text recognition','Локальное распознавание русского и английского текста на изображениях и в областях страницы.','Local recognition of Russian and English text in images and page regions.','','','','','ocr','Используйте распознавание в контекстном меню изображения или выделите область видимой страницы. Результат можно редактировать и копировать.','Use recognition in an image context menu or select a visible page region. Edit or copy the result.'],
      ['qr','qr','QR-коды','QR codes','Создавайте и распознавайте коды для страниц, ссылок и текста.','Create and scan codes from pages, links and text.','','','','','','Используйте контекстное меню страницы, ссылки или выделенного текста для создания кода. Для распознавания откройте меню изображения. Готовый код можно скопировать или сохранить в PNG.','Use the page, link or selection context menu to create a code. Use an image context menu to scan one. Copy or save generated codes as PNG.'],
      ['image','image','Предпросмотр изображений','Image preview','Увеличивайте изображения без открытия новой вкладки.','Enlarge images without opening another tab.','','','','','','Наведите курсор на изображение и удерживайте Alt. Отпустите Alt, чтобы закрыть предпросмотр.','Hover over an image and hold Alt. Release Alt to close the preview.']
    ]],
    ['Интерфейс и продуктивность','Interface and productivity',[
      ['overview','overview','Обзор вкладок','Tab overview','Быстро находите открытые страницы по визуальным миниатюрам.','Find open pages quickly using visual previews.','','','','','tabs','Нажмите кнопку обзора вкладок рядом с кнопкой новой вкладки.','Use the tab overview button next to the new-tab button.'],
      ['bookmarks','favorite','Закладки и список для чтения','Bookmarks and reading list','Сохраняйте страницы и возвращайтесь к ним позже.','Save pages and return to them later.','interface','settings-bookmarksBarMode','Настройки закладок','Bookmark settings','bookmarks','Откройте боковую панель и выберите закладки или список для чтения.','Open the sidebar and choose bookmarks or the reading list.'],
      ['compact','interface','Компактный режим','Compact mode','Компактная адресная панель оставляет больше места для веб-страниц.','The compact toolbar leaves more room for web pages.','interface','settings-layout','Настройки панели','Toolbar settings'],
      ['shortcuts','keyboard','Горячие клавиши и панель','Keyboard and toolbar','Быстрые команды и управление окном браузера.','Quick commands and browser window controls.','','','','','','Ctrl+H — история. Ctrl+Shift+Delete — очистка данных. Alt — предпросмотр изображения. Нажмите правой кнопкой на свободной части панели для доступа к командам или перетащите её, чтобы переместить окно.','Ctrl+H — history. Ctrl+Shift+Delete — clear data. Alt — image preview. Right-click a free part of the toolbar for commands, or drag it to move the window.']
    ]],
    ['Интеграции и расширяемость','Integrations and extensions',[
      ['mcp','mcp','MCP','MCP','Подключение внешнего ИИ-агента в изолированном AI-профиле с контролем прав и журналом действий.','Connect an external AI agent in an isolated AI profile with permission controls and audit logs.','mcp','settings-mcpPanel','Настройки MCP','MCP settings','mcp'],
      ['extensions','extensions','Расширения Chrome','Chrome extensions','Каталог Chrome Web Store и локальная установка расширений. Совместимость зависит от расширения.','Chrome Web Store catalog and local extension installation. Compatibility varies by extension.','extensions','','Управление расширениями','Manage extensions','extensions']
    ]]
  ];
  const entries=groups.flatMap(([group,enGroup,items])=>items.map(([id,icon,ru,en,desc,enDesc,section,target,action,enAction,preview,detail,enDetail])=>({id,icon,ru,en,desc,enDesc,section,target,action,enAction,preview,detail,enDetail,group,enGroup})));
  const el=(tag,text,cls)=>{const n=document.createElement(tag);if(text!==undefined)n.textContent=text;if(cls)n.className=cls;return n;};
  const icon=id=>window.aruniSettingsIcons.create(id);
  function example(f,t,settings){
    const p=el('div',undefined,'feature-preview preview-'+f.preview);p.setAttribute('aria-hidden','true');
    const chip=s=>el('span',s,'feature-chip');
    const line=()=>el('i',undefined,'feature-line');
    switch(f.preview){
      case 'protocols':p.append(icon('vpn'),chip('VLESS'),chip('Xray'),chip('TSudoku 2.0'));break;
      case 'adblock':p.append(icon('privacy'),chip(settings?.adblock===undefined?t('Фильтры','Filters'):settings.adblock?t('Включён','Enabled'):t('Выключен','Disabled')));break;
      case 'translation':{const pair=el('div',undefined,'feature-translation-example');pair.append(el('small','EN'),el('b','Explore the world.'),el('small','RU'),el('b','Исследуйте мир.'));p.append(pair);break;}
      case 'reader':{const sheet=el('div',undefined,'feature-sheet');sheet.append(line(),line(),line(),line());p.append(el('strong','Aa'),sheet);break;}
      case 'ocr':p.append(icon('scan'),chip('RU / EN'));break;
      case 'tabs':for(let i=0;i<4;i++){const tab=el('span',undefined,'feature-mini-tab');tab.append(line(),line());p.append(tab);}break;
      case 'bookmarks':p.append(icon('favorite'),chip(t('Закладки','Bookmarks')),icon('reading'),chip(t('Список для чтения','Reading list')));break;
      case 'mcp':p.append(icon('mcp'),chip('Aruni'),icon('connect'),chip('AI'));break;
      case 'extensions':p.append(icon('extensions'),chip('Chrome Web Store'));break;
    }
    return p;
  }
  function render(content,{t,openSection,openOverview,report=console.error,settings}){
    const gallery=el('div',undefined,'feature-gallery');
    const button=(label,fn)=>{const b=el('button',label,'feature-action');b.type='button';b.append(icon('chevron'));b.onclick=()=>Promise.resolve().then(fn).catch(report);return b;};
    groups.forEach(([ru,en,items])=>{
      const group=el('section',undefined,'feature-group'),grid=el('div',undefined,'feature-grid');group.append(el('h2',t(ru,en)),grid);
      items.forEach(item=>{
        const f=entries.find(x=>x.id===item[0]);
        const card=el('article',undefined,'feature-card'+(['vpn','adblock','translation','mcp'].includes(f.id)?' feature-featured':'')+(f.id==='translation'?' feature-wide':''));
        card.id='control-features-'+f.id;card.tabIndex=-1;
        const title=el('h3',undefined,'feature-title');title.append(icon(f.icon),el('span',t(f.ru,f.en)));
        const copy=el('div',undefined,'feature-copy');copy.append(title,el('p',t(f.desc,f.enDesc)));
        const body=el('div',undefined,'feature-body');body.append(copy);if(f.preview)body.append(example(f,t,settings));card.append(body);
        const footer=el('div',undefined,'feature-actions');
        if(f.section)footer.append(button(t(f.action,f.enAction),()=>openSection(f.section,f.target||undefined)));
        if(f.id==='overview'&&openOverview)footer.append(button(t('Открыть обзор','Open overview'),openOverview));
        if(f.detail){
          const detail=el('div',t(f.detail,f.enDetail),'feature-detail');detail.id='feature-detail-'+f.id;detail.hidden=true;
          const toggle=button(t('Как использовать','How to use'),()=>{detail.hidden=!detail.hidden;toggle.setAttribute('aria-expanded',String(!detail.hidden));});toggle.classList.add('feature-disclosure');toggle.setAttribute('aria-expanded','false');toggle.setAttribute('aria-controls',detail.id);footer.append(toggle);
          card.append(footer,detail);
        }else card.append(footer);
        grid.append(card);
      });gallery.append(group);
    });content.append(gallery);
  }
  window.aruniFeatureGallery={entries,render};
})();
