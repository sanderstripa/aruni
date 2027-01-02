(() => {
  'use strict';
  // Import 3.0: one two-pane dialog. Sources on the left (detected browser
  // profiles, another profile folder, files), data with counts on the right.
  const names={bookmarks:['Закладки и папки','Bookmarks and folders'],history:['История','History'],autofill:['Автозаполнение','Autofill'],tabs:['Открытые вкладки','Open tabs'],passwords:['Пароли','Passwords'],preferences:['Поисковые системы','Search engines']};
  const hints={bookmarks:['Объединяются с вашими закладками, повторы пропускаются','Merged with your bookmarks; duplicates are skipped'],history:['Адреса и время посещений','Addresses and visit times'],autofill:['Адреса и значения форм, без банковских карт','Addresses and form values, no cards'],tabs:['Откроются фоновыми вкладками','Open as background tabs'],passwords:['Сохраняются в менеджере паролей Aruni','Saved to the Aruni password manager'],preferences:['Поисковые системы исходного браузера','Search engines from the source browser']};
  const order=['bookmarks','history','autofill','tabs','preferences'];
  const fileKinds=[['bookmarks','Закладки','Bookmarks','HTML-файл','HTML file','bookmark'],['passwords','Пароли','Passwords','CSV-файл','CSV file','key'],['tabs','Вкладки','Tabs','HTML-файл','HTML file','tabs']];
  const palette=['#4a8af4','#2a9d8f','#e07a3f','#8a6ad8','#d0477a','#3c9d4b','#c28a1a'];
  const ICON={bookmark:'M6 3h12v18l-6-4-6 4V3Z',key:'M14 3a7 7 0 1 1-4 13l-6 6H1v-3l6-6a7 7 0 0 1 7-10Z|M16 7h.01',tabs:'M3 8h18v12H3z|M8 8V4h8v4',folder:'M3 6h6l2 2h10v11H3z',info:'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Z|M12 11v5|M12 8h.01',ok:'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Z|m8 12.5 2.8 2.8L16 9.5',wait:'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Z',spin:'M12 3a9 9 0 1 0 9 9',warn:'M12 4 3 20h18L12 4Z|M12 10v4|M12 17h.01',file:'M7 3h7l5 5v13H7V3Z|M14 3v5h5'};
  const svg=kind=>{const s=document.createElementNS('http://www.w3.org/2000/svg','svg');s.setAttribute('viewBox','0 0 24 24');s.setAttribute('aria-hidden','true');for(const d of ICON[kind].split('|')){const p=document.createElementNS(s.namespaceURI,'path');p.setAttribute('d',d);s.append(p);}return s;};
  const plural=(n,one,few,many)=>{const a=Math.abs(n)%100,b=a%10;return a>10&&a<20?many:b===1?one:b>1&&b<5?few:many;};
  const LAST='aruni.lastImport';
  function lastImport(){try{return JSON.parse(localStorage.getItem(LAST)||'null');}catch{return null;}}
  async function open({ui=window.aruniSettings,api=window.browserShell,sourceHint='',currentProfileOnly=false}={}) {
    const {t,el,button,dialog}=ui;
    const L=(ru,en)=>t(ru,en);
    const call=(action,payload)=>api.browserImport(action,payload);
    const state=await api.getState();
    const targets=(state.profiles||[]).filter(p=>p.id!=='__incognito__');
    const activeTarget=ui.persisted?.profile||state.activeProfileId;
    const modal=document.getElementById('actionDialog'),closeButton=document.getElementById('closeAction');
    const previousClose=closeButton.onclick;
    let phase='form',closed=false,serial=0,timer=null,cancelRequested=false;
    let catalog=null,source=null,caps=null,csv=null,files={},portable=[],toggles={},target=targets.some(p=>p.id===activeTarget)?activeTarget:targets[0]?.id||'',newName='',lastResult=null,progress=null,selectedKeys=[];
    let box,srcPane,mainPane,foot,notice,body;
    const fmt=n=>Number(n||0).toLocaleString(L('ru-RU','en-US'));
    const message=e=>{const text=e?.message||String(e||'');if(closed)return;notice.textContent=translate(text);notice.hidden=!text;};
    const wrap=fn=>()=>Promise.resolve().then(fn).catch(message);
    function translate(text){
      const known=[[/busy|close the source browser/i,'Закройте исходный браузер полностью и повторите.'],[/turned off in the destination/i,'Эти данные отключены в профиле Aruni, куда идёт импорт.'],[/could not be read|unreadable/i,'Файл недоступен или повреждён.'],[/more than 500 tabs/i,'В файле больше 500 вкладок.'],[/CSV file could not/i,'CSV-файл не подошёл: нужны столбцы url, username, password.'],[/password manager is unavailable/i,'Менеджер паролей недоступен.'],[/No window is open/i,'Нет окна для профиля назначения.'],[/bookmarks could not be added/i,'Закладки не удалось добавить.'],[/No supported profile data/i,'В выбранной папке нет данных браузера.'],[/does not match/i,'Формат файла не подходит.']];
      if(L('ru','en')==='en')return text;
      for(const [re,ru] of known)if(re.test(text))return ru;
      return text;
    }
    const avatar=(label,index)=>{const n=el('span',undefined,'imp2-ico');n.textContent=(label||'?').trim()[0]?.toUpperCase()||'?';n.style.background=palette[index%palette.length];return n;};
    const fileIcon=kind=>{const n=el('span',undefined,'imp2-ico f');n.append(svg(kind));return n;};
    const item=(main,sub,selected,onClick,lead)=>{const b=button('',wrap(onClick),'imp2-item');b.type='button';b.setAttribute('aria-pressed',String(!!selected));if(lead)b.append(lead);const copy=el('span');copy.append(el('b',main));if(sub)copy.append(el('small',sub));b.append(copy);b.disabled=phase!=='form';return b;};
    function renderSources(){
      srcPane.replaceChildren(el('h4',L('Браузеры на этом компьютере','Browsers on this computer')));
      if(!catalog)srcPane.append(el('p',L('Ищем браузеры…','Finding browsers…'),'imp2-empty'));
      else if(!catalog.length)srcPane.append(el('p',L('Браузеры не найдены','No browsers found'),'imp2-empty'));
      (catalog||[]).forEach((browser,index)=>{
        const ids=browser.profiles.map(p=>p.id);const selected=source&&ids.includes(source.id);
        const sub=browser.profiles.length>1?browser.profiles.length+' '+L(plural(browser.profiles.length,'профиль','профиля','профилей'),'profiles'):browser.profiles[0]?.name||'';
        srcPane.append(item(browser.browser,sub,selected,()=>choose({...browser.profiles[0],browser:browser.browser}),avatar(browser.browser,index)));
        if(browser.profiles.length>1){const list=el('div',undefined,'imp2-sub');for(const p of browser.profiles){const b=button('',wrap(()=>choose({...p,browser:browser.browser})));b.type='button';b.setAttribute('aria-pressed',String(source?.id===p.id));b.append(el('i'),document.createTextNode(p.name));b.disabled=phase!=='form';list.append(b);}srcPane.append(list);}
      });
      for(const p of portable)srcPane.append(item(p.name,L('Папка профиля','Profile folder'),source?.id===p.id,()=>choose(p),fileIcon('folder')));
      srcPane.append(item(L('Другая папка профиля…','Other profile folder…'),L('Firefox, Opera и другие','Firefox, Opera and others'),false,pickFolder,fileIcon('folder')));
      srcPane.append(el('h4',L('Из файла','From a file')));
      for(const [kind,ru,en,fru,fen,ic] of fileKinds){const f=files[kind];srcPane.append(item(L(ru,en),f?f.name:L(fru,fen),source?.kind===kind,()=>pickFile(kind,true),fileIcon(ic)));}
    }
    function importSwitch(key,checked,disabled){
      const label=el('label',undefined,'imp2-switch');
      const input=el('input');
      input.type='checkbox';
      input.setAttribute('role','switch');
      input.setAttribute('aria-label',L(...names[key]));
      input.checked=checked;
      input.disabled=disabled;
      input.onchange=()=>{toggles[key]=input.checked;renderFooter();};
      const track=el('span',undefined,'imp2-switch-track');
      track.setAttribute('aria-hidden','true');
      track.append(el('span',undefined,'imp2-switch-thumb'));
      label.append(input,track);
      return label;
    }
    function row(key,{count,status,reason}={}){
      const available=status==='available';
      const r=el('div',undefined,'row'+(available?'':' off'));const copy=el('span');copy.append(el('b',L(...names[key])));
      copy.append(el('small',available?L(...hints[key]):reasonText(key,status,reason)));r.append(copy);
      if(Number.isInteger(count))r.append(el('span',fmt(count),'cnt'));
      r.append(importSwitch(key,available&&!!toggles[key],!available||phase!=='form'));
      return r;
    }
    function reasonText(key,status,reason){
      if(status==='not_found')return L('В этом профиле нет таких данных','Nothing to import in this profile');
      if(status==='blocked'&&/Encrypted/i.test(reason||''))return L('Сессия защищена — используйте HTML-файл с вкладками','Protected session — use an open-tabs HTML file');
      if(status==='blocked')return caps?.running?L('Браузер открыт — закройте его и проверьте снова','The browser is open — close it and check again'):L('Файл профиля недоступен','The profile file is unavailable');
      return L('Не поддерживается для этого источника','Not supported for this source');
    }
    function renderMain(){
      mainPane.replaceChildren();
      if(!source){mainPane.append(el('h3',L('Откуда перенести данные?','Where should data come from?')),el('p',L('Выберите браузер или файл слева. Ничего не переносится, пока вы не нажмёте «Импортировать».','Choose a browser or file on the left. Nothing is imported until you press Import.'),'sub'));return;}
      if(caps?.running){const banner=el('div',undefined,'imp2-banner');const text=el('span');text.append(el('b',L(source.browser+' сейчас открыт',source.browser+' is open now')),document.createTextNode(L('История и автозаполнение могут быть недоступны. Закройте браузер и проверьте снова.','History and autofill may be unavailable. Close the browser and check again.')));banner.append(svg('info'),text,button(L('Проверить снова','Check again'),wrap(()=>inspect(source)),''));mainPane.append(banner);}
      mainPane.append(el('h3',source.kind?L('Файл','File')+' · '+source.name:(source.browser?source.browser+' · ':'')+source.name));
      mainPane.append(el('p',!caps?L('Проверяем данные…','Checking data…'):L('Отмеченное будет перенесено. Повторы пропускаются.','Checked items will be imported. Duplicates are skipped.'),'sub'));
      if(!caps)return;
      for(const key of order){if(!(key in caps))continue;if(key==='preferences'&&caps[key].status!=='available')continue;mainPane.append(row(key,caps[key]));}
      if(caps.passwords){
        if(caps.passwords.status==='available')mainPane.append(row('passwords',caps.passwords));
        else if(!source.kind){const r=el('div',undefined,'row imp2-pw'+(csv?'':' off'));const copy=el('span');copy.append(el('b',L(...names.passwords)));
          if(csv){const chip=el('span',undefined,'imp2-chip');chip.append(svg('file'),document.createTextNode(csv.name));const x=button('×',wrap(()=>{csv=null;renderAll();}),'imp2-chip-x');x.setAttribute('aria-label',L('Убрать файл','Remove file'));chip.append(x);const small=el('small');small.append(chip,document.createTextNode(' '+L('Пароли в CSV хранятся открытым текстом; файл не удаляется.','A CSV stores passwords as plain text; the file is kept.')));copy.append(small);r.append(copy);r.append(importSwitch('passwords',!!toggles.passwords,phase!=='form'));}
          else{copy.append(el('small',L(source.browser?source.browser+' защищает пароли — их можно перенести только из CSV-экспорта':'Пароли переносятся из CSV-экспорта',source.browser?source.browser+' protects passwords — import them from a CSV export':'Passwords come from a CSV export')));r.append(copy,button(L('Выбрать CSV…','Choose CSV…'),wrap(()=>pickFile('passwords',false)),''));}
          mainPane.append(r);}
      }
      mainPane.append(el('p',L('Cookies, платёжные данные и расширения не переносятся.','Cookies, payment data and extensions are not imported.'),'imp2-note'));
    }
    function renderFooter(){
      foot.replaceChildren();
      if(phase==='form'){
        if(!currentProfileOnly&&targets.length){const label=el('label',undefined,'to');label.append(document.createTextNode(L('Куда','To')));const select=el('select');for(const p of targets)select.add(new Option(p.name+(p.id===activeTarget?L(' · текущий',' · current'):''),p.id));select.add(new Option(L('+ Новый профиль Aruni','+ New Aruni profile'),'__new__'));select.value=target;select.onchange=()=>{target=select.value;renderFooter();};label.append(select);foot.append(label);
          if(target==='__new__'){const input=el('input');input.type='text';input.maxLength=80;input.placeholder=L('Название профиля','Profile name');input.value=newName;input.oninput=()=>{newName=input.value;run.disabled=!canRun();};foot.append(input);}}
        foot.append(el('span',undefined,'sp'));
        const cancel=button(L('Отмена','Cancel'),()=>modal.close(),'ghost');
        const run=button(L('Импортировать','Import'),wrap(execute),'primary');run.disabled=!canRun();foot.append(cancel,run);
      }else if(phase==='running'||phase==='creating'){
        foot.append(el('span',undefined,'sp'));const cancel=button(cancelRequested?L('Отменяем…','Cancelling…'):L('Отменить импорт','Cancel import'),wrap(requestCancel),'');cancel.disabled=cancelRequested||phase==='creating';foot.append(cancel);
      }else{
        foot.append(el('span',undefined,'sp'));foot.append(button(L('Импортировать ещё','Import more'),wrap(()=>{phase='form';lastResult=null;setTitle(L('Импорт данных','Import data'));renderAll();}),''),button(L('Готово','Done'),()=>modal.close(),'primary'));
      }
    }
    function selection(){const chosen=order.filter(k=>toggles[k]&&caps?.[k]?.status==='available');if(caps?.passwords?.status==='available'&&toggles.passwords)chosen.push('passwords');if(csv&&toggles.passwords&&caps?.passwords?.status!=='available')chosen.push('passwords');return chosen;}
    function canRun(){if(phase!=='form'||!source||!caps)return false;if(target==='__new__'&&!newName.trim())return false;if(!currentProfileOnly&&target!=='__new__'&&!targets.some(p=>p.id===target))return false;return selection().length>0;}
    function setTitle(text){const title=document.getElementById('actionTitle');if(title)title.textContent=text;}
    function renderAll(){if(closed)return;box.dataset.importState=phase;body.classList.toggle('single',phase!=='form');srcPane.hidden=phase!=='form';if(phase==='form'){renderSources();renderMain();}else if(phase==='result')renderResult();else renderProgress();renderFooter();}
    async function inspect(chosen){
      const token=++serial;source=chosen;caps=null;notice.hidden=true;renderAll();
      try{const result=await call('capabilities',{source:chosen.id});if(closed||token!==serial)return;caps=result||{};}
      catch(e){if(closed||token!==serial)return;caps={};message(e);}
      toggles={};for(const key of ['bookmarks','history','autofill'])toggles[key]=caps[key]?.status==='available';
      toggles.passwords=!!csv;renderAll();
    }
    function choose(entry){csv=entry.kind?null:csv;return inspect(entry);}
    async function pickFile(kind,asSource){
      const token=++serial;notice.hidden=true;
      // Automated tests can name a file; the native side accepts that only in its test mode.
      const request={kind},testPath=window.aruniImportTestPaths?.[kind];if(testPath)request.path=testPath;
      const selected=await call('file',request);if(closed||token!==serial||!selected?.id)return;
      if(selected.kind&&selected.kind!==kind)throw Error('does not match');
      const entry={id:selected.id,kind,name:selected.name};
      if(!asSource){if(kind==='passwords')delete files.passwords;csv=entry;toggles.passwords=true;renderAll();return;}
      if(kind==='passwords')csv=null;files[kind]=entry;source=entry;caps={[kind]:{status:'available'}};toggles={[kind]:true};renderAll();
    }
    async function pickFolder(){
      const token=++serial;notice.hidden=true;
      const selected=await call('portable');if(closed||token!==serial||!selected?.id)return;
      const found=(selected.profiles?.length?selected.profiles:[selected]).map(p=>({...p,browser:''}));
      portable=[...portable.filter(p=>!found.some(f=>f.id===p.id)),...found];return inspect(found[0]);
    }
    async function discover(){
      try{const list=await call('catalog');if(closed)return;catalog=(list||[]).reduce((all,b)=>{const same=all.find(x=>x.browser===b.browser);if(same)same.profiles.push(...b.profiles);else all.push({browser:b.browser,profiles:[...b.profiles]});return all;},[]);}
      catch(e){catalog=[];message(e);}
      renderAll();
    }
    function categoryState(key){
      const report=progress?.categories?.[key];
      if(report?.status)return report.status==='ok'?'ok':report.status==='partial'?'ok':'err';
      if(progress?.running===key||(progress?.running==='*'))return 'run';
      return 'wait';
    }
    function countsText(r){const parts=[];parts.push(L(fmt(r.imported)+' добавлено',fmt(r.imported)+' added'));if(r.skipped)parts.push(L(fmt(r.skipped)+' уже было',fmt(r.skipped)+' already present'));if(r.failed)parts.push(L(fmt(r.failed)+' с ошибками',fmt(r.failed)+' failed'));return parts.join(' · ');}
    function stateIcon(kind){const n=el('span',undefined,'imp2-state '+kind);n.append(svg(kind==='run'?'spin':kind==='err'?'warn':kind));return n;}
    function renderProgress(){
      mainPane.replaceChildren(el('p',L('Можно продолжать пользоваться браузером. При отмене уже перенесённые данные сохранятся.','You can keep browsing. If you cancel, data already imported stays.'),'imp2-note top'));
      const list=el('div',undefined,'imp2-prog');
      for(const key of selectedKeys){const s=categoryState(key);const r=el('div',undefined,'row');r.append(stateIcon(s));const copy=el('span');copy.append(el('b',L(...names[key])));const report=progress?.categories?.[key];
        copy.append(el('small',s==='run'?L('Переносим…','Importing…'):s==='wait'?L('Ожидает','Waiting'):countsText(report)));if(s==='run'){const bar=el('div',undefined,'imp2-bar');bar.append(el('i'));copy.append(bar);}r.append(copy);list.append(r);}
      mainPane.append(list);
    }
    function renderResult(){
      const result=lastResult;const rank=key=>{const i=[...order,'passwords'].indexOf(key);return i<0?99:i;};const reports=Object.entries(result.categories||{}).sort((a,b)=>rank(a[0])-rank(b[0]));
      const totals={imported:0,skipped:0,failed:0};for(const [,r] of reports){totals.imported+=r.imported||0;totals.skipped+=r.skipped||0;totals.failed+=(r.failed||0)+(r.status==='error'&&!r.failed?1:0);}
      mainPane.replaceChildren();
      const dl=el('dl',undefined,'import-totals');for(const [key,ru,en] of [['imported','Добавлено','Added'],['skipped','Уже было','Already present'],['failed','Ошибки','Errors']]){const d=el('div');d.append(el('dt',L(ru,en)),el('dd',fmt(totals[key])));dl.append(d);}mainPane.append(dl);
      for(const [key,r] of reports){const row=el('div',undefined,'row');const copy=el('span');copy.append(el('b',L(...(names[key]||[key,key]))));let detail=r.status==='cancelled'?L('Отменено','Cancelled'):countsText(r);if(r.message&&r.status!=='ok')detail+=' — '+translate(r.message);copy.append(el('small',detail));row.append(copy);
        if(r.status==='error'||r.status==='partial'){if(source&&!source.kind&&key!=='passwords')row.append(button(L('Повторить','Retry'),wrap(()=>{phase='form';lastResult=null;toggles={[key]:true};setTitle(L('Импорт данных','Import data'));inspect(source);}),''));else row.append(stateIcon('err'));}
        else row.append(stateIcon(r.status==='cancelled'?'wait':'ok'));mainPane.append(row);}
      if(result.status==='cancelled')mainPane.append(el('p',L('Уже перенесённые данные сохранены.','Data already imported was kept.'),'imp2-note'));
    }
    async function requestCancel(){if(phase!=='running')return modal.close();cancelRequested=true;renderFooter();try{await call('cancel');}catch(e){cancelRequested=false;renderFooter();message(e);}}
    async function execute(){
      if(!canRun())return;notice.hidden=true;
      const keys=selection();let destination=target;
      if(target==='__new__'){phase='creating';selectedKeys=keys;renderAll();
        try{await ui.flush?.();const profile=await call('createProfile',{name:newName.trim()});if(!profile?.id)throw Error(L('Не удалось создать профиль.','Could not create a profile.'));targets.push(profile);target=destination=profile.id;}
        catch(e){phase='form';renderAll();throw e;}}
      if(currentProfileOnly)destination=activeTarget;
      const payload={source:source.id,target:destination,consent:keys.includes('passwords')};
      for(const key of keys)if(!(key==='passwords'&&csv&&!source.kind&&caps?.passwords?.status!=='available'))payload[key]=true;
      if(csv&&!source.kind&&keys.includes('passwords')&&caps?.passwords?.status!=='available')payload.passwordsFile=csv.id;
      phase='running';selectedKeys=keys;progress=null;cancelRequested=false;setTitle(L('Импорт','Import')+' · '+(source.kind?source.name:(source.browser?source.browser+' · ':'')+source.name));box.setAttribute('aria-busy','true');renderAll();
      let polling=false;timer=setInterval(async()=>{if(polling)return;polling=true;try{const p=await call('progress');if(!closed&&phase==='running'){progress=p;renderProgress();}}catch{}finally{polling=false;}},400);
      let result;try{result=await call('run',payload);}catch(e){result={status:'error',categories:{},message:e.message};}finally{clearInterval(timer);box.removeAttribute('aria-busy');}
      if(closed)return;finish(result);
    }
    function finish(result){
      phase='result';lastResult=result;cancelRequested=false;
      setTitle(result.status==='ok'?L('Импорт завершён','Import complete'):result.status==='cancelled'?L('Импорт отменён','Import cancelled'):result.status==='partial'?L('Импорт завершён частично','Import partially complete'):L('Импорт не удался','Import failed'));
      if(result.message)message(result.message);
      const reports=Object.values(result.categories||{});
      try{localStorage.setItem(LAST,JSON.stringify({at:Date.now(),source:source.kind?source.name:(source.browser?source.browser+' · ':'')+source.name,imported:reports.reduce((n,r)=>n+(r.imported||0),0),skipped:reports.reduce((n,r)=>n+(r.skipped||0),0),status:result.status}));}catch{}
      window.dispatchEvent(new CustomEvent('aruni-import-finished'));
      renderAll();document.querySelector('.imp2-foot .primary')?.focus();
    }
    dialog(L('Импорт данных','Import data'),host=>{
      box=host;box.classList.add('browser-import','imp2-wrap');modal.classList.add('browser-import-dialog','imp2');
      body=el('div',undefined,'imp2-body');srcPane=el('aside',undefined,'imp2-src');mainPane=el('section',undefined,'imp2-main');body.append(srcPane,mainPane);
      notice=el('p',undefined,'import-notice');notice.hidden=true;notice.setAttribute('role','alert');
      foot=el('footer',undefined,'imp2-foot');box.append(body,notice,foot);renderAll();
    });
    const escape=e=>{if(phase==='running'||phase==='creating'){e.preventDefault();if(phase==='running')requestCancel().catch(message);}};
    closeButton.onclick=wrap(requestCancel);modal.addEventListener('cancel',escape);
    const cleanup=()=>{closed=true;++serial;clearInterval(timer);if(phase==='running')call('cancel').catch(()=>{});box.classList.remove('browser-import','imp2-wrap');modal.classList.remove('browser-import-dialog','imp2');closeButton.onclick=previousClose;modal.removeEventListener('cancel',escape);modal.removeEventListener('close',cleanup);};
    modal.addEventListener('close',cleanup);
    await discover();
    if(closed)return;
    if(sourceHint==='__html__')await pickFile('bookmarks',true).catch(message);
    else if(sourceHint==='__csv__')await pickFile('passwords',true).catch(message);
    else if(sourceHint){for(const b of catalog||[]){const p=b.profiles.find(x=>x.id===sourceHint);if(p){await inspect({...p,browser:b.browser});break;}}}
  }
  window.aruniBrowserImport={open,lastImport};
})();
