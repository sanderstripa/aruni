(()=>{
 'use strict';
 const manage=payload=>new Promise((resolve,reject)=>window.aruniQuery({request:JSON.stringify({action:'browser.components.manage',payload}),persistent:false,onSuccess:raw=>{try{const result=JSON.parse(raw);result.ok===false?reject(Error(result.error||'Component operation failed')):resolve(result)}catch(e){reject(e)}},onFailure:(_,message)=>reject(Error(message))}));
 function componentError(message){const t=window.aruniSettings.t;if(message.includes('component response too large'))return t('Список выпусков превышает допустимый размер. Повторите проверку.','The release response exceeds its size limit. Retry the check.');if(/HTTP (403|429)/.test(message))return t('GitHub временно ограничил запросы. Повторите проверку позже.','GitHub temporarily limited requests. Retry later.');if(message.includes('HTTP 404'))return t('Указанный выпуск не найден в официальном репозитории.','The specified release was not found in the official repository.');return message;}
 const tagKey=tag=>tag.trim().replace(/^v(?=\d)/i,'').toLowerCase();
 const tagParts=tag=>tagKey(tag).match(/^(\d+(?:\.\d+)*)(?:-(.+))?$/);
 function compareReleases(left,right){
  const a=tagParts(left.version),b=tagParts(right.version);
  if(!a||!b)return null;
  const x=a[1].split('.').map(Number),y=b[1].split('.').map(Number);
  for(let i=0;i<Math.max(x.length,y.length);i++){
   const difference=(x[i]||0)-(y[i]||0);
   if(difference)return difference;
  }
  if(left.prerelease!==right.prerelease)return left.prerelease?-1:1;
  if(left.prerelease&&Boolean(a[2])!==Boolean(b[2]))return a[2]?-1:1;
  return (a[2]||'').localeCompare(b[2]||'','en',{numeric:true});
 }
 function render(host){
  if(host.dataset.ready)return;host.dataset.ready='true';
  const ui=window.aruniSettings,{el,t,button}=ui;
  const readStatuses=[];
  for(const id of ['xray','tsudoku']){
   const card=el('section',undefined,'component-card'),heading=el('h4',id==='xray'?'Xray':'TSudoku'),installed=el('p',t('Определение версии…','Reading installed version…'),'note'),latest=el('p',t('Стабильная: — · Предварительная: —','Stable: — · Preview: —'),'note'),note=el('p','','note'),error=el('p','','note error'),actions=el('div',undefined,'component-actions'),select=el('select'),custom=el('input');
   select.setAttribute('aria-label',t('Версия компонента','Component release'));select.disabled=true;custom.type='text';custom.placeholder='v…';custom.hidden=true;custom.setAttribute('aria-label',t('Тег версии','Release tag'));
   let snapshot={},releases=[],busy=false,operation=0;
   function state(value){snapshot={...snapshot,...value,error:value.error||''};value=snapshot;installed.textContent=t('Установлена: ','Installed: ')+(value.installed||t('Не определена','Unknown'));latest.replaceChildren(...[t('Стабильная: ','Stable: ')+(value.latestStable||'—'),t('Предварительная: ','Preview: ')+(value.latestPreview||'—')].map(label=>el('span',label)));rollback.disabled=busy||!value.previous;rollback.title=value.previous?t('Вернуть ','Restore ')+value.previous:'';if(value.error)error.textContent=value.error;}
   function selectedVersion(){return select.value==='custom'?custom.value.trim():select.value;}
   function updateSelection(){
    custom.hidden=select.value!=='custom';
    const version=selectedVersion();
    install.disabled=busy||!version||tagKey(version)===tagKey(snapshot.installed||'');
    const chosen=releases.find(row=>row.version===version);
    const newer=chosen&&snapshot.installed&&compareReleases(chosen,installedRelease())>0;
    install.textContent=newer?t('Обновить','Update'):t('Установить','Install');
   }
   function installedRelease(){
    return releases.find(row=>tagKey(row.version)===tagKey(snapshot.installed||''))||
     {version:snapshot.installed,prerelease:/-(?:alpha|beta|rc|pre|dev|nightly)/i.test(snapshot.installed||'')};
   }
   function refreshChoices(){
    const available=releases.filter(row=>tagKey(row.version)!==tagKey(snapshot.installed||''));
    const installedRow=installedRelease();
    const newer=available.find(row=>(installedRow.prerelease||!row.prerelease)&&compareReleases(row,installedRow)>0);
    const stable=releases.find(row=>!row.prerelease);
    const reference=installedRow.prerelease?releases[0]:stable;
    const comparison=reference&&snapshot.installed?compareReleases(reference,installedRow):null;
    const current=snapshot.installed&&reference&&(comparison!==null?comparison<=0:tagKey(reference.version)===tagKey(snapshot.installed));
    select.replaceChildren(new Option(t('Выбрать версию…','Choose a release…'),''));
    for(const row of available)select.append(new Option(row.version+(row.prerelease?t(' · предварительная',' · preview'):''),row.version));
    select.append(new Option(t('Указать другой тег…','Enter another tag…'),'custom'));
    select.value=newer?.version||(!snapshot.installed&&stable?.version)||'';
    note.textContent=current?t('Установлена актуальная версия','Up to date'):newer?t('Доступна версия ','Available version ')+newer.version:'';
    updateSelection();
   }
   async function run(fn){
    if(busy)return;
    ++operation;busy=true;error.textContent='';
    for(const control of [check,install,rollback,select,custom])control.disabled=true;
    try{await fn()}catch(e){note.textContent='';error.textContent=componentError(e.message||String(e))}
    finally{busy=false;check.disabled=false;select.disabled=!releases.length;custom.disabled=false;rollback.disabled=!snapshot.previous;updateSelection();}
   }
   const check=button(t('Проверить версии','Check releases'),()=>run(async()=>{
    note.textContent=t('Проверка официального источника…','Checking the official source…');
    const result=await manage({component:id,operation:'list'});
    state(result);
    if(result.error)throw Error(result.error);
    releases=(result.releases||[]).sort((a,b)=>compareReleases(b,a)||0);
    refreshChoices();
   }));
   const install=button(t('Установить','Install'),()=>run(async()=>{
    const version=selectedVersion();
    if(!version||tagKey(version)===tagKey(snapshot.installed||''))return;
    note.textContent=t('Загрузка и проверка компонента…','Downloading and verifying the component…');
    await manage({component:id,operation:'install',version});
    state(await manage({component:id,operation:'status'}));
    refreshChoices();
   }));install.disabled=true;
   const rollback=button(t('Откатить','Roll back'),()=>run(async()=>{
    await manage({component:id,operation:'rollback'});
    state(await manage({component:id,operation:'status'}));
    refreshChoices();
   }));rollback.disabled=true;
   select.onchange=()=>{updateSelection();if(!custom.hidden)custom.focus();};
   custom.oninput=updateSelection;
   actions.append(check,select,custom,install,rollback);const support=el('p',id==='xray'?t('Поддержка: VLESS encryption, TCP/RAW, WebSocket, gRPC, XHTTP (extra/downloadSettings), TLS и REALITY.','Support: VLESS encryption, TCP/RAW, WebSocket, gRPC, XHTTP (extra/downloadSettings), TLS and REALITY.'):t('Поддержка: HTTPMask legacy/stream/poll/auto/ws, multiplex off/auto/on, TLS/Host/path, AEAD, directional ASCII, packed downlink и ротация таблиц.','Support: HTTPMask legacy/stream/poll/auto/ws, multiplex off/auto/on, TLS/Host/path, AEAD, directional ASCII, packed downlink and table rotation.'),'note');
   installed.classList.add('component-installed');latest.classList.add('component-releases');const header=el('div',undefined,'component-heading');header.append(heading,installed);
   card.append(header,latest,support,actions,note,error);host.append(card);
   readStatuses.push(async()=>{
    const generation=operation;
    try {
     const result=await manage({component:id,operation:'status'});
     return ()=>{if(!busy&&generation===operation)state(result);};
    } catch(e) {
     return ()=>{if(!busy&&generation===operation)error.textContent=e.message;};
    }
   });
  }
  requestAnimationFrame(async()=>{
   // Apply both status rows together after the section reveal settles.
   const animations=host.closest('#settingsContent')?.getAnimations()||[];
   await Promise.allSettled(animations.map(animation=>animation.finished));
   if(!host.isConnected)return;
   const updates=await Promise.all(readStatuses.map(read=>read()));
   if(host.isConnected)for(const update of updates)update();
  });
 }
 window.aruniComponents={render,status:id=>manage({component:id,operation:'status'})};
})();
