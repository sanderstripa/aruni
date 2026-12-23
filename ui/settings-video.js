(()=>{
 'use strict';
 const call=payload=>new Promise((resolve,reject)=>window.aruniQuery({request:JSON.stringify({action:'browser.video.settings',payload}),persistent:false,onSuccess:s=>resolve(JSON.parse(s)),onFailure:(_,s)=>reject(Error(s))}));
 const subtitleLanguages=["af","ak","sq","am","ar","hy","as","ay","az","bn","eu","be","bho","bs","bg","my","ca","ceb","zh","zh-Hans","zh-Hant","co","hr","cs","da","dv","nl","en","eo","et","ee","fil","fi","fr","gl","lg","ka","de","el","gn","gu","ht","ha","haw","iw","hi","hmn","hu","is","ig","id","ga","it","ja","jv","kn","kk","km","rw","ko","kri","ku","ky","lo","la","lv","ln","lt","lb","mk","mg","ms","ml","mt","mi","mr","mn","ne","nso","no","ny","or","om","ps","fa","pl","pt","pa","qu","ro","ru","sm","sa","gd","sr","sn","sd","si","sk","sl","so","st","es","su","sw","sv","tg","ta","tt","te","th","ti","ts","tr","tk","uk","ur","ug","uz","vi","cy","fy","xh","yi","yo","zu"];
 const options=[
 ['responseLanguage','Язык озвучки','Voice-over language','select','ru',['ru','en','kk']],
 ['useLivelyVoice','Живые голоса','Lively voices','bool',false],
 ['autoTranslate','Переводить автоматически','Translate automatically','bool',false],
 ['autoPauseOnTranslate','Приостановить видео на время перевода','Pause while translating','bool',false],
 ['dontTranslateLanguages','Не переводить языки (через запятую)','Do not translate languages (comma separated)','list',['ru']],
 ['dontTranslateByYTMusic','Не переводить YouTube Music','Skip YouTube Music','bool',false],
 ['defaultVolume','Громкость перевода','Translation volume','number',100,[0,100]],
 ['enabledAutoVolume','Автогромкость оригинала','Automatic original volume','bool',true],
 ['autoVolume','Громкость оригинала','Original volume','number',15,[0,100]],
 ['enabledSmartDucking','Приглушать оригинал во время озвучки','Smart ducking','bool',true],
 ['smartDuckingStrength','Сила приглушения','Ducking strength','number',80,[0,100]],
 ['showVideoSlider','Ползунок оригинальной дорожки','Original audio slider','bool',true],
 ['audioBooster','Усиление звука','Audio booster','bool',false],
 ['syncVolume','Синхронизация громкости','Sync volume','bool',false],
 ['newAudioPlayer','Новый аудиоплеер','New audio player','bool',true],
 ['onlyBypassMediaCSP','Обход ограничений медиадорожки','Bypass media CSP','bool',true],
 ['downloadWithName','Имя видео при скачивании','Use video name for downloads','bool',true],
 ['useAudioDownload','Скачивать аудиодорожку','Download audio track','bool',true],
 ['sendNotifyOnComplete','Уведомление о готовом переводе','Notify when translation is ready','bool',false],
 ['translationService','Перевод текста (не озвучка)','Text translation (not voice-over)','select','yandexbrowser',['yandexbrowser','msedge']],
 ['detectService','Определение языка','Language detection','select','yandexbrowser',['yandexbrowser','msedge','rust-server']],
 ['translateAPIErrors','Переводить сообщения об ошибках','Translate API errors','bool',true],
 ['sendErrorReports','Отправлять отчёты разработчикам VOT','Send error reports to VOT developers','bool',false],
 ['autoSubtitles','Автоматические субтитры','Automatic subtitles','bool',false],
 ['responseLanguageSubtitles','Язык субтитров','Subtitle language','select','auto',['auto','original',...subtitleLanguages]],
 ['subtitlesTranslationLanguage','Язык перевода субтитров','Subtitle translation language','select','auto',['auto',...subtitleLanguages]],
 ['highlightWords','Подсвечивать слова','Highlight words','bool',false],
 ['subtitlesSmartLayout','Умная компоновка субтитров','Smart subtitle layout','bool',true],
 ['subtitlesDownloadFormat','Формат субтитров','Subtitle download format','select','srt',['srt','vtt','json','ass']],
 ['subtitlesFontFamily','Шрифт субтитров','Subtitle font family','text','default-sans'],
 ['subtitlesMaxLength','Длина субтитров','Subtitle maximum length','number',300,[50,300]],
 ['subtitlesFontSize','Размер субтитров','Subtitle font size','number',20,[8,50]],
 ['subtitlesOpacity','Непрозрачность фона субтитров','Subtitle background opacity','number',20,[0,100]],
 ['showPiPButton','Кнопка «картинка в картинке» на видео','Picture-in-picture button on video','bool',false],
 ['autoHideButtonDelay','Задержка скрытия кнопки, мс','Button hide delay, ms','number',1000,[100,3000]],
 ['buttonPos','Положение кнопки на видео','Video button position','select','default',['default','left','right','top','leftCenter','rightCenter']],
 ['translationHotkey','Горячая клавиша перевода','Translation hotkey','hotkey',null],
 ['subtitlesHotkey','Горячая клавиша субтитров','Subtitle hotkey','hotkey',null],
 ['pipHotkey','Горячая клавиша PiP','PiP hotkey','hotkey',null],
 ['translateProxyEnabled','Прокси VOT','VOT proxy','select',1,[1,2]],
 ['translateProxyEnabledDefault','Прокси включён по умолчанию','Proxy enabled by default','bool',false],
 ['proxyWorkerHost','Сервер прокси VOT','VOT proxy host','text','vot-worker.eu.cc'],
 ['mediaProxyHost','Сервер медиапрокси','Media proxy host','text','media-proxy.toil.cc'],
 ['m3u8ProxyHost','Прокси M3U8','M3U8 proxy','text','media-proxy.toil.cc/v1/proxy/m3u8'],
 ['localeLangOverride','Язык интерфейса VOT','VOT interface language','select','ru',['ru','en']]
 ];
 window.aruniVideoSettings={open:async()=>{
  const {t,el,button,dialog}=window.aruniSettings;let values=await call(null),queue=Promise.resolve();
  dialog('Video Translate · VOT 1.12.3',box=>{
   box.append(el('p',t('Перевод выполняет сервис VOT/Яндекс: ему передаются адрес видео и необходимые данные для перевода. Дорожка появляется поверх видео; отдельной кнопки на панели браузера нет. Изменения сохраняются в текущем профиле.','VOT/Yandex receives the video URL and data required for translation. Controls appear on the video. Changes are saved in the current profile.'),'note'));
   const message=el('p','','note');message.setAttribute('role','status');box.append(message);
   const save=(key,value)=>{const patch={[key]:value};if(key==='syncVolume'&&value)patch.enabledSmartDucking=false;if(key==='enabledSmartDucking'&&value)patch.syncVolume=false;if(['subtitlesMaxLength','subtitlesFontSize'].includes(key))patch.subtitlesSmartLayout=false;queue=queue.then(()=>call({values:patch})).then(next=>{values=next;message.textContent=t('Сохранено','Saved')}).catch(e=>{message.textContent=e.message});return queue;};
   for(const [key,ru,en,type,fallback,choices] of options){
    const row=el('label',undefined,'row'),label=el('span',t(ru,en));let control;
    const value=key==='translateProxyEnabled'?(values[key]||1):(values[key]??fallback);
    if(type==='select'){control=el('select');for(const v of choices){let name=key==='translateProxyEnabled'?t(v===1?'Проксировать перевод':'Перевод и медиапоток',v===1?'Proxy translation':'Translation and media'):String(v);if(key.toLowerCase().includes('language')&&v!=='auto'&&v!=='original'){try{name=new Intl.DisplayNames([t('ru','en')],{type:'language'}).of(String(v))}catch{}}control.append(new Option(name,String(v)));}control.value=String(value);control.onchange=()=>save(key,typeof fallback==='number'?Number(control.value):control.value);}
    else if(type==='hotkey'){control=button(value||t('Не задана — нажмите','Unset — click'),()=>{const pressed=new Set();control.textContent=t('Нажмите сочетание; Esc — очистить','Press a shortcut; Esc to clear');control.onkeyup=e=>pressed.delete(e.code);control.onkeydown=e=>{e.preventDefault();e.stopPropagation();if(e.key==='Escape'){save(key,null);control.textContent=t('Не задана','Unset');control.onkeydown=control.onkeyup=null;return;}pressed.add(e.code);if(['Control','Alt','Shift','Meta'].includes(e.key))return;for(const [flag,prefix]of [[e.ctrlKey,'Control'],[e.altKey,'Alt'],[e.shiftKey,'Shift'],[e.metaKey,'Meta']])if(flag&&![...pressed].some(code=>code.startsWith(prefix)))pressed.add(prefix+'Left');const combo=[...pressed].map(code=>code.replace('Key','').replace('Digit','')).join('+');save(key,combo);control.textContent=combo;control.onkeydown=control.onkeyup=null;};});}
    else{control=el('input');control.type=type==='bool'?'checkbox':type==='number'?'number':'text';if(type==='bool'){control.checked=value;control.setAttribute('role','switch');}else control.value=type==='list'?value.join(', '):value;if(type==='number'){control.min=choices[0];control.max=choices[1];}control.onchange=()=>{if(!control.reportValidity())return;save(key,type==='bool'?control.checked:type==='number'?Number(control.value):type==='list'?control.value.split(',').map(v=>v.trim()).filter(Boolean):control.value.trim());};}
    if(key==='subtitlesFontFamily'){control.placeholder='default-sans / arial / google:Roboto';control.pattern='(?:default-sans|arial|helvetica|roboto|verdana|open-sans|poppins|lato|montserrat|barlow|google:.+)';control.title=t('Встроенный шрифт или google:Название шрифта','Built-in font or google:Font name');}control.setAttribute('aria-label',t(ru,en));row.append(label,control);box.append(row);
   }
   const account=el('p',values.account?.username?t('Аккаунт Яндекс: ','Yandex account: ')+values.account.username:t('Аккаунт Яндекс не подключён. Обычный перевод работает без входа; вход доступен ниже.','Yandex account is not connected. Regular translation works without signing in; sign-in is available below.'),'note');
   box.append(account,button(t('Войти в Яндекс для VOT','Sign in to Yandex for VOT'),async()=>{await window.aruniSettings.flush();const response=await call({operation:'authStart'});await window.browserShell.openTab(response.url);window.aruniSettingsRequestClose();}),button(t('Выйти из аккаунта VOT','Sign out of VOT'),async()=>{await save('account',null);account.textContent=t('Аккаунт отключён','Account disconnected')}));
   const upstream=el('a','VOT · MIT · ilyhalight/voice-over-translation');upstream.href='https://github.com/ilyhalight/voice-over-translation';upstream.onclick=e=>{e.preventDefault();window.browserShell.openTab(upstream.href)};box.append(upstream);
  });
 }};
})();
