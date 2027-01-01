(()=>{
 'use strict';
 let stop=()=>{};
 function render(host){
  stop();
  const ui=window.aruniSettings,{el,t,button}=ui;
  let editing='',filter='',limit=50,busy=false,connection={state:'disconnected'};
  const summary=el('div',undefined,'vpn-default-summary'),status=el('p','','note'),connect=el('input'),tools=el('div',undefined,'vpn-profile-tools'),search=el('input'),list=el('div',undefined,'vpn-profile-list'),editor=el('form',undefined,'vpn-profile-editor'),name=el('input'),key=el('textarea'),preview=el('p','','note'),actions=el('div',undefined,'vpn-profile-actions'),add=button(t('Добавить ключ','Add key'),save),cancel=button(t('Отмена','Cancel'),reset),message=el('p','','note');
  add.id='vpn-profile-save';search.id='vpn-profile-search';search.type='search';search.placeholder=t('Поиск по названию, протоколу или серверу','Search name, protocol or server');search.setAttribute('aria-label',search.placeholder);search.oninput=()=>{filter=search.value.toLocaleLowerCase();limit=50;drawList()};
  name.id='vpn-profile-name';name.maxLength=160;name.placeholder=t('Название подключения (необязательно)','Connection name (optional)');name.setAttribute('aria-label',t('Название подключения','Connection name'));
  key.id='vpn-profile-key';key.rows=3;key.spellcheck=false;key.autocomplete='off';key.placeholder='vless://…\ntsudoku://…';key.setAttribute('aria-label',t('Ключ подключения VPN','VPN connection key'));key.oninput=()=>{try{const p=window.aruniParseVpnKey(key.value.split(/\r?\n/).find(x=>x.trim())||'');preview.textContent=p.protocol.toUpperCase()+' · '+p.address;}catch{preview.textContent=''}};
  editor.onsubmit=e=>{e.preventDefault();save().catch(ui.report)};cancel.hidden=true;actions.append(add,cancel);editor.append(el('h4',t('Добавить подключение','Add connection')),name,key,preview,actions);const importConnect=button(t('Импорт из CONNECT','Import from CONNECT'),()=>importConnectProfile().catch(ui.report));tools.append(search,importConnect);connect.type='checkbox';connect.setAttribute('aria-label','VPN');
  connect.onchange=()=>toggle().catch(ui.report);
  const bar=el('div',undefined,'row'),info=el('span'),expand=el('details');
  info.append(status,summary);bar.append(window.aruniSettingsIcons.create('vpn'),info,connect);
  expand.append(el('summary',t('Свернуть форму','Collapse form')),editor);
  editor.querySelector('h4')?.remove();host.append(bar,tools,list,expand,message);
  const config=()=>ui.current.vpn;
  const rows=()=>config().profiles||[];
  function select(id){const c=config(),row=rows().find(x=>x.id===id);c.defaultProfileId=row?.id||'';c.lastProfileId=c.defaultProfileId;for(const field of ['link','protocol','address','region'])c[field]=row?.[field]||(field==='protocol'?'vless':'');}
  async function commit(change){if(busy)return;busy=true;disable();try{await ui.flush();change();const signature=c=>JSON.stringify({id:c.defaultProfileId,rows:(c.profiles||[]).map(r=>[r.id,r.link,r.name])}),expected=signature(config());await ui.changed();if(signature(ui.persisted.vpn)!==expected)throw Error(document.querySelector('#dataMessage').textContent||t('Подключения не сохранены.','Connections could not be saved.'));draw();}finally{busy=false;disable();}}
  function disable(){const locked=busy||['connecting','disconnecting','reconnecting'].includes(connection.state);for(const control of host.querySelectorAll('button,input,textarea'))control.disabled=locked;connect.disabled=locked||(!rows().length&&connection.state!=='connected');}
  function drawList(){list.replaceChildren();const all=rows(),shown=all.filter(r=>(r.name+' '+r.protocol+' '+r.address).toLocaleLowerCase().includes(filter));for(const row of shown.slice(0,limit)){
    const line=el('div',undefined,'vpn-profile-row'),radio=el('input'),label=el('label',undefined,'vpn-profile-choice'),copy=el('span'),meta=el('small',row.protocol.toUpperCase()+' · '+row.address),actions=el('div',undefined,'vpn-profile-row-actions');radio.type='radio';radio.name='vpn-default-profile';radio.value=row.id;radio.checked=row.id===config().defaultProfileId;radio.setAttribute('aria-label',t('По умолчанию: ','Default: ')+row.name);radio.onchange=()=>commit(()=>select(row.id)).catch(ui.report);copy.append(el('strong',row.name),meta);label.append(radio,copy);
    const edit=button(t('Изменить','Edit'),()=>{expand.open=true;editing=row.id;name.value=row.name;key.value=row.link;key.oninput();add.textContent=t('Сохранить','Save');cancel.hidden=false;key.focus();}),remove=button(t('Удалить','Delete'),()=>commit(()=>{const c=config();c.profiles=rows().filter(r=>r.id!==row.id);if(c.defaultProfileId===row.id)select(c.profiles[0]?.id);if(editing===row.id)reset();}));remove.setAttribute('aria-label',t('Удалить ','Delete ')+row.name);edit.setAttribute('aria-label',t('Изменить ','Edit ')+row.name);for(const [btn,id] of [[edit,'edit'],[remove,'remove']]){
      btn.title=btn.getAttribute('aria-label');btn.replaceChildren(window.aruniSettingsIcons.create(id));
    }
    actions.append(edit,remove);line.dataset.vpnProfile=row.id;line.classList.toggle('is-default',radio.checked);line.append(label,actions);list.append(line);
   }if(shown.length>limit)list.append(button(t('Показать ещё','Show more'),()=>{limit+=50;drawList()}));if(!shown.length)list.append(el('p',t(all.length?'Подключения не найдены.':'Добавьте VLESS- или TSudoku-ключ.',all.length?'No matching connections.':'Add a VLESS or TSudoku key.'),'note'));}
  function draw(){const selected=rows().find(r=>r.id===config().defaultProfileId);summary.textContent=selected?.name||t('Подключение не выбрано','No connection selected');drawList();update(connection);}
  function reset(){expand.open=false;editing='';name.value='';key.value='';preview.textContent='';cancel.hidden=true;add.textContent=t('Добавить ключ','Add key');}
  async function save(){const links=key.value.split(/\r?\n/).map(x=>x.trim()).filter(Boolean);if(!links.length)throw Error(t('Вставьте VLESS- или TSudoku-ключ.','Paste a VLESS or TSudoku key.'));if(editing&&links.length!==1)throw Error(t('Для изменения подключения нужен один ключ.','Editing requires one key.'));const parsed=links.map(x=>window.aruniParseVpnKey(x));await commit(()=>{const c=config();c.profiles=[...rows()];for(const p of parsed){const same=c.profiles.find(r=>r.link===p.link&&r.id!==editing);if(same){if(editing)throw Error(t('Такой ключ уже сохранён.','This key is already saved.'));continue;}const prior=editing?c.profiles.find(r=>r.id===editing):null;const row={...p,id:prior?.id||crypto.randomUUID(),name:name.value.trim()||(p.region&&p.region!=='Не указан'?p.region:p.address)};if(prior)c.profiles=c.profiles.map(r=>r.id===editing?row:r);else c.profiles.push(row);}select(c.defaultProfileId||c.profiles[0]?.id);});reset();message.textContent=t('Сохранено. Выбранный ключ используется при следующем подключении.','Saved. The selected key is used on the next connection.');}
  async function importConnectProfile(){
    importConnect.disabled=true;
    try{
      const result=await window.vpn.send('import_connect');
      if(!result.ok)throw Error(result.error);
      const profile=window.aruniParseVpnKey(result.link);
      await commit(()=>{
        const existing=rows().find(row=>row.link===profile.link);
        const id=existing?.id||crypto.randomUUID();
        if(!existing)config().profiles=[...rows(),{...profile,id,name:'CONNECT'}];
        select(id);
      });
      reset();
      message.textContent=t('Профиль CONNECT выбран. Включите VPN для подключения.','CONNECT profile selected. Turn VPN on to connect.');
    }finally{disable();}
  }
  function update(value){connection=value||{state:'disconnected'};status.textContent=connection.error||(['connecting','disconnecting','reconnecting'].includes(connection.state)?t('Переключение VPN…','Switching VPN…'):connection.state==='connected'?t('Подключён','Connected'):t('Отключён','Disconnected'));connect.checked=connection.state==='connected';connect.title=connection.state==='connected'?t('Отключить VPN','Disconnect VPN'):t('Подключить VPN','Connect VPN');disable();}
  async function toggle(){if(busy)return;const disconnect=connection.state==='connected';update({state:disconnect?'disconnecting':'connecting'});try{const result=await window.vpn.send(disconnect?'disconnect':'connect');if(result.ok===false)throw Error(result.error);update(result);}catch(error){update({state:'error',error:error.message});throw error;}}
  stop=window.vpn.onState(value=>{if(!host.isConnected){stop();return;}update(value)});window.vpn.send('status').then(value=>{if(host.isConnected&&ui.current)update(value)}).catch(ui.report);draw();
 }
 window.aruniVpnSettings={render};
})();
