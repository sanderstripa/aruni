(() => {
  'use strict';
  const $=id=>document.getElementById(id);
  const request=(action,payload=null)=>new Promise((resolve,reject)=>window.aruniQuery({request:JSON.stringify({action,payload}),persistent:false,onSuccess:v=>resolve(v?JSON.parse(v):null),onFailure:(_,m)=>reject(Error(m))}));
  const invoke=(action,payload)=>request('onboarding.'+action,payload);
  let flow={},sources=[],busy=false,vpnDraft='',activeProfileId='';
  // Import 3.0: the import step is inline. Nothing is chosen until the user clicks a source.
  let picked=null,caps=null,dataChoice={},importPhase='pick',importProgress=null,importResult=null,capsToken=0;
  const dataNames={bookmarks:'Закладки',history:'История',autofill:'Автозаполнение',tabs:'Открытые вкладки',passwords:'Пароли',preferences:'Поисковые системы'};
  const displayStep=step=>step>=4?step-1:Math.min(step,2);
  const el=(tag,text,className)=>{const n=document.createElement(tag);if(text)n.textContent=text;if(className)n.className=className;return n;};
  const image=(src,className)=>{const n=el('img',null,className);n.src=src;n.alt='';return n;};
  function symbol(kind){
    const paths={bookmark:'M6 3h12v18l-6-4-6 4V3Z',clock:'M12 7v5l4 2 M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0Z',key:'M14 3a7 7 0 1 1-4 13l-6 6H1v-3l6-6a7 7 0 0 1 7-10Z M16 7h.01',shield:'M12 2 21 6v6c0 5-5 8-9 10-4-2-9-5-9-10V6l9-4Z',lock:'M6 10h12v11H6V10Z M8 10V6a4 4 0 0 1 8 0v4'};
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('viewBox','0 0 24 24');svg.setAttribute('aria-hidden','true');svg.classList.add('line-icon');
    const path=document.createElementNS(svg.namespaceURI,'path');path.setAttribute('d',paths[kind]);svg.append(path);return svg;
  }
  const report=e=>{$('message').textContent=e.message||String(e);};
  async function run(fn){if(busy)return;busy=true;document.querySelector('main').setAttribute('aria-busy','true');disable();try{await fn();}catch(e){report(e);}finally{busy=false;document.querySelector('main').setAttribute('aria-busy','false');disable();}}
  function disable(){document.querySelectorAll('button,input').forEach(n=>{n.disabled=(busy&&n.dataset.keep!=='true')||n.dataset.unavailable==='true';});}
  const persist=async patch=>{flow=await invoke('progress',{...patch,step:patch.step||flow.step||1});};
  const parseVpn=()=>window.aruniParseVpnKey(vpnDraft);
  const go=async step=>{await persist({step});render();$('title').focus();};
  function button(text,fn,kind=''){const n=el('button',text,kind);n.type='button';n.onclick=()=>run(fn);return n;}
  function note(text){$('controls').append(el('p',text,'note'));}
  function check(parent,text,checked,onChange,options={}){
    const row=el('label',null,options.className||'row');
    if(options.icon)row.append(image(options.icon));
    if(options.symbol){const icon=el('span',null,'symbol');icon.append(symbol(options.symbol));row.append(icon);}
    const copy=el('span',null,'copy');copy.append(el('strong',text));if(options.detail)copy.append(el('small',options.detail));
    const input=el('input');input.type=options.radio?'radio':'checkbox';input.checked=checked;
    input.setAttribute('aria-label',text);if(options.radio)input.name='source';
    if(options.symbol==='shield'||options.symbol==='lock'){input.setAttribute('role','switch');input.setAttribute('aria-checked',String(checked));}
    input.dataset.unavailable=String(!!options.disabled);input.disabled=!!options.disabled;
    input.onchange=()=>run(async()=>{await onChange(input.checked);render(false);});
    row.append(copy,input);parent.append(row);
  }
  function art(step){const container=$('art');container.replaceChildren();
    if(step===4){container.append(el('div',null,'glass-shield'),el('div',null,'orbit'));return;}
    if(step===5){const tunnel=el('div',null,'tunnel');tunnel.append(el('div',null,'glass-shield'));container.append(tunnel);return;}

    if(step===2){const data=el('div',null,'data-art');for(const kind of ['bookmark','clock','key']){const tile=el('span');tile.append(symbol(kind));data.append(tile);}container.append(data);}
  }
  function summary(){const ul=el('ul',null,'summary');
    const values=[flow.privacyApplied?'Приватность настроена':'Приватность: текущие настройки сохранены',flow.vpnAdded?'VPN добавлен':'VPN можно добавить позже'];
    const successes=[flow.privacyApplied,flow.vpnAdded];
    values.forEach((text,i)=>{const li=el('li',null,successes[i]?'':'pending');li.append(el('span',successes[i]?'✓':'—'),document.createTextNode(text));ul.append(li);});$('controls').append(ul);
  }
  function render(clearMessage=true){
    const focused=clearMessage?null:document.activeElement?.getAttribute('aria-label');
    let step=flow.step||1;if(step===3)step=2;art(step);$('counter').textContent=`${displayStep(step)} из 5`;
    $('controls').replaceChildren();$('actions').replaceChildren();if(clearMessage)$('message').textContent='';
    const titles=['Добро пожаловать в Aruni','Перенести данные','Что перенести?','Приватность и защита','Встроенный VPN','Всё готово — добро пожаловать в Aruni'];
    const source=sources.find(s=>s.id===flow.source);
    const descriptions=['Спокойный браузер с чистым интерфейсом, вкладками, закладками и приватностью под твоим контролем.',importPhase==='running'?'Переносим данные. Это займёт немного времени.':importPhase==='done'?importSummaryText():sources.length?'Выбери браузер, из которого перенести данные. Ничего не переносится без твоего выбора.':'Браузеры для импорта не найдены. Можно перенести данные из файла.',`Выбери, какие данные импортировать из ${source?.browser||'выбранного браузера'}.`,'Базовые настройки, которые можно изменить позже.','Добавь ключ подключения сейчас или настрой позже.','Базовые параметры настроены. Остальное можно изменить в настройках в любой момент.'];
    $('title').textContent=titles[step-1];$('description').textContent=descriptions[step-1];
    if(step===6&&!flow.privacyApplied)$('description').textContent='Первичная настройка завершена. Остальное можно изменить в настройках в любой момент.';
    const actions=$('actions'),controls=$('controls');
    const finish=(skip,showFeatures=false)=>invoke('finish',{skip,showFeatures});
    if(step===1){note('Первичная настройка займёт пару минут.');actions.append(button('Не сейчас',()=>finish(true)),button('Начать',()=>go(2),'primary'));}
    if(step===2)renderImportStep(controls,actions);
    if(step===4){controls.className='privacy';
      check(controls,'Блокировать рекламу',flow.adblock,v=>persist({adblock:v}),{symbol:'shield',detail:'Скрывать рекламные элементы на сайтах.'});
      check(controls,'Проверять разрешения сайтов',flow.askPermissions,v=>persist({askPermissions:v}),{symbol:'lock',detail:'Показывать запросы на доступ к камере, микрофону и геолокации. Если выключено — запрещать доступ.'});
      note('Расширенные правила и исключения доступны в настройках.');
      actions.append(button('Назад',()=>go(2)),button('Пропустить',()=>go(5)),button('Продолжить',async()=>{await invoke('privacy');flow.privacyApplied=true;await go(5);},'primary'));
    }else controls.className='';
    if(step===5){const input=el('input',null,'vpn-input');input.id='vpnKey';input.type='password';input.autocomplete='off';input.placeholder='Вставь ключ или ссылку подключения';input.setAttribute('aria-label','Ключ подключения VPN');input.value=vpnDraft;input.maxLength=16384;input.oninput=()=>{vpnDraft=input.value;$('message').textContent='';};controls.append(input);
      note('Поддерживаются ключи Xray (VLESS) и TSudoku');
      controls.append(button('Проверить ключ',()=>{parseVpn();$('message').textContent='Формат ключа распознан. При добавлении его проверит VPN backend. Подключение не запускается.';},'link'));
      actions.append(button('Назад',()=>go(4)),button('Пропустить',()=>go(6)),button('Добавить',async()=>{const parsed=parseVpn();const result=await invoke('vpn',parsed);if(result?.ok===false)throw Error(result.error||'Ключ не сохранён');flow.vpnAdded=true;vpnDraft='';await go(6);},'primary'));
    }
    if(step===6){summary();note('Если хочешь, можно сразу сделать Aruni браузером по умолчанию.');controls.lastChild.classList.add('divider');
      actions.append(button('Сделать браузером по умолчанию',async()=>{const result=await invoke('default');if(!result.ok)throw Error('Не удалось открыть стандартные приложения Windows');$('message').textContent=result.message;}),button('Открыть Aruni',()=>finish(false),'primary'));
      controls.append(button('Посмотреть возможности Aruni',()=>finish(false,true),'link'));
    }
    disable();
    if(focused)for(const n of document.querySelectorAll('input'))if(n.getAttribute('aria-label')===focused)n.focus();
  }
  async function reload(){const state=await invoke('get');flow=state.flow;sources=state.sources;activeProfileId=state.activeProfileId;
    if(!sources.some(source=>source.id===flow.source))flow.source='';
    if(flow.adblock===undefined)flow.adblock=state.policy.blocking.enabled;
    if(flow.askPermissions===undefined)flow.askPermissions=['camera','microphone','geolocation','notifications'].every(k=>state.policy.defaults[k]===1);
  }
  function importSummaryText(){
    const rows=Object.values(importResult?.categories||{});
    const added=rows.reduce((n,r)=>n+(r.imported||0),0),skipped=rows.reduce((n,r)=>n+(r.skipped||0),0);
    if(importResult?.status==='cancelled')return 'Импорт отменён. Уже перенесённое сохранено.';
    if(importResult?.status==='error'&&!added)return 'Не удалось перенести данные. Можно продолжить и повторить позже в настройках.';
    return `Готово: добавлено ${added.toLocaleString('ru-RU')}${skipped?`, уже было ${skipped.toLocaleString('ru-RU')}`:''}.`;
  }
  async function pickSource(source){
    const token=++capsToken;picked=source;caps=null;dataChoice={};importResult=null;
    await persist({source:source.id});render(false);
    try{caps=await request('browser.import.capabilities',{source:source.id});}catch(e){caps={};report(e);}
    if(token!==capsToken)return;
    for(const key of ['bookmarks','history','autofill'])dataChoice[key]=caps?.[key]?.status==='available';
    render(false);
  }
  function chosenData(){return ['bookmarks','history','autofill','tabs'].filter(key=>dataChoice[key]&&caps?.[key]?.status==='available');}
  async function runInlineImport(){
    const keys=chosenData();if(!picked||!keys.length)return;
    importPhase='running';importProgress=null;render();
    const payload={source:picked.id,target:activeProfileId,consent:false};for(const key of keys)payload[key]=true;
    let polling=false;const timer=setInterval(async()=>{if(polling)return;polling=true;try{importProgress=await request('browser.import.progress');if(importPhase==='running')render(false);}catch{}finally{polling=false;}},400);
    try{importResult=await request('browser.import.run',payload);}catch(e){importResult={status:'error',categories:{},message:e.message};}
    finally{clearInterval(timer);}
    importPhase='done';
    try{const rows=Object.values(importResult.categories||{});localStorage.setItem('aruni.lastImport',JSON.stringify({at:Date.now(),source:`${picked.browser} · ${picked.name}`,imported:rows.reduce((n,r)=>n+(r.imported||0),0),skipped:rows.reduce((n,r)=>n+(r.skipped||0),0),status:importResult.status}));}catch{}
    render();
  }
  function importLine(controls,key,stateText,mark){
    const row=el('div',null,'row import-line'+(mark?' '+mark:''));
    const copy=el('span',null,'copy');copy.append(el('strong',dataNames[key]||key),el('small',stateText));
    const badge=el('span',mark==='done'?'✓':mark==='error'?'!':mark==='running'?'…':'·','import-mark');
    row.append(copy,badge);controls.append(row);
  }
  function counts(r){const parts=[`добавлено ${(r.imported||0).toLocaleString('ru-RU')}`];if(r.skipped)parts.push(`уже было ${r.skipped.toLocaleString('ru-RU')}`);if(r.failed)parts.push(`ошибок ${r.failed.toLocaleString('ru-RU')}`);return parts.join(' · ');}
  function renderImportStep(controls,actions){
    if(importPhase==='running'){
      for(const key of chosenData()){const r=importProgress?.categories?.[key];
        if(r?.status)importLine(controls,key,counts(r),r.status==='error'?'error':'done');
        else importLine(controls,key,importProgress?.running===key?'Переносим…':'Ожидает',importProgress?.running===key?'running':'');}
      // The run holds the busy flag, so cancelling bypasses run().
      const cancel=el('button','Отменить');cancel.type='button';cancel.dataset.keep='true';
      cancel.onclick=()=>{cancel.dataset.unavailable='true';cancel.disabled=true;request('browser.import.cancel').catch(report);};
      actions.append(cancel);
      return;
    }
    if(importPhase==='done'){
      const rank=['bookmarks','history','autofill','tabs','passwords','preferences'];for(const [key,r] of Object.entries(importResult?.categories||{}).sort((a,b)=>rank.indexOf(a[0])-rank.indexOf(b[0])))importLine(controls,key,r.status==='cancelled'?'Отменено':counts(r)+(r.message&&r.status!=='ok'?' — '+r.message:''),r.status==='error'||r.status==='partial'?'error':'done');
      note('Остальное можно перенести позже: Настройки → Профили и данные → Импорт данных.');
      actions.append(button('Импортировать ещё',()=>{importPhase='pick';importResult=null;render();}),button('Далее',()=>go(4),'primary'));
      return;
    }
    sources.forEach((s,index)=>{
      const suggested=!picked&&index===0;
      check(controls,`${s.browser} · ${s.name}`,picked?.id===s.id,()=>pickSource(s),{icon:s.icon,radio:true,className:'row source-row'+(suggested?' suggested':''),detail:suggested?'Рекомендуем: найден на этом компьютере':''});
      if(picked?.id===s.id){
        const chips=el('div',null,'data-chips');
        if(!caps)chips.append(el('span','Проверяем данные…','chip-note'));
        else for(const key of ['bookmarks','history','autofill','tabs']){
          const c=caps[key]||{},available=c.status==='available';
          const label=el('label',null,'data-chip'+(available?'':' off'));
          const input=el('input');input.type='checkbox';input.checked=available&&!!dataChoice[key];input.disabled=!available;input.dataset.unavailable=String(!available);
          input.setAttribute('aria-label',dataNames[key]);input.onchange=()=>{dataChoice[key]=input.checked;render(false);};
          label.append(input,document.createTextNode(dataNames[key]+(Number.isInteger(c.count)?' · '+c.count.toLocaleString('ru-RU'):'')));
          if(!available)label.title=c.status==='blocked'?'Закройте исходный браузер и выберите его снова':'Нет данных';
          chips.append(label);
        }
        if(caps&&!caps.passwords?.status?.startsWith('avail'))chips.append(el('small','Пароли переносятся из CSV-экспорта — в полном окне импорта.','chip-note'));
        controls.append(chips);
      }
    });
    const more=el('div',null,'import-links');
    more.append(button('Импорт из файла или другой папки…',()=>openImport('__files__'),'link'));
    controls.append(more);
    const run=button('Импортировать',runInlineImport,'primary');
    if(!chosenData().length){run.dataset.unavailable='true';}
    actions.append(button('Назад',()=>go(1)),button('Пропустить',()=>go(4)),run);
  }
  function openImport(sourceHint){
    return window.aruniBrowserImport.open({
      sourceHint,
      currentProfileOnly:true,
      api:{
        getState:async()=>({activeProfileId,profiles:[{id:activeProfileId,name:'Текущий профиль'}]}),
        browserImport:(action,payload)=>request('browser.import.'+action,payload)
      },
      ui:{
        t:ru=>ru,
        el,
        button:(text,fn,kind)=>{
          const control=el('button',text,kind);
          control.type='button';
          control.onclick=()=>Promise.resolve().then(fn).catch(report);
          return control;
        },
        dialog:(title,build)=>{
          $('actionTitle').textContent=title;
          $('actionContent').replaceChildren();
          build($('actionContent'));
          $('actionDialog').showModal();
        }
      }
    });
  }
  document.addEventListener('keydown',e=>{if($('actionDialog').open)return;if(e.key==='Escape'){e.preventDefault();return;}if(e.key==='Enter'&&e.target.tagName!=='BUTTON'&&!['checkbox','radio'].includes(e.target.type)){const primary=$('actions').querySelector('.primary');if(primary&&!primary.disabled){e.preventDefault();primary.click();}}});
  run(async()=>{await reload();await persist({source:flow.source||'',adblock:flow.adblock,askPermissions:flow.askPermissions});render();($('vpnKey')||$('actions').querySelector('.primary'))?.focus();}).catch(report);
})();
