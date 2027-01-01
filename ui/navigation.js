(() => {
  'use strict';
  const api=window.browserShell;
  if(!api) return;
  const nativeBookmarks=Boolean(api.changeBookmark);
  const aruniRuntime=document.documentElement.classList.contains('aruni-runtime');
  let barSignature='',overviewSignature=[],state={}, rows=[], parent=0, query='', drag=0, busy=false, manage=false, pane='list';
  const el=(tag,cls,text)=>{const n=document.createElement(tag);n.className=cls||'';if(text)n.textContent=text;return n;};
  const button=(text,fn)=>{const b=el('button','nav-action',text);b.type='button';b.onclick=()=>Promise.resolve(fn()).catch(error=>alert(error.message));return b;};
  const bar=el('nav','bookmarks-bar');bar.setAttribute('aria-label','Панель закладок');document.body.append(bar);
  const menu=el('section','bookmarks-menu');menu.hidden=true;document.body.append(menu);
  const shield=el('div','navigation-shield');shield.hidden=true;document.body.append(shield);
  const overview=el('section','tab-overview');overview.hidden=true;document.body.append(overview);let overviewPrewarm=false,menuPrewarm=false;
  const head=el('div','overview-head'), search=el('input','navigation-search');search.placeholder='Поиск вкладок';search.setAttribute('aria-label','Поиск вкладок');
  const closeOverview=button('×',()=>api.setOverview(false));closeOverview.classList.add('overview-close','aruni-close');closeOverview.setAttribute('aria-label','Закрыть обзор вкладок');head.append(el('h1','','Обзор вкладок'),search);if(!nativeBookmarks)head.append(closeOverview);overview.append(head);
  const grid=el('div','overview-grid');overview.append(grid);search.oninput=renderOverview;
  const menuSearch=el('input','navigation-search');menuSearch.placeholder='Поиск закладок';menuSearch.setAttribute('aria-label','Поиск закладок');menuSearch.oninput=()=>{pane='list';query=menuSearch.value;renderMenu();};
  const contents=el('div','bookmark-tree'), actions=el('div','bookmark-actions');
  const menuHeading=el('div','bookmarks-heading');menuHeading.append(el('strong','','Закладки'));
  const scrollArea = el('div', 'bookmark-scroll-area');
  const thumb = el('div', 'bookmark-scroll-thumb');
  thumb.setAttribute('aria-hidden', 'true');
  scrollArea.append(contents, thumb);
  menu.append(menuHeading, menuSearch, scrollArea, actions);

  function updateThumb() {
    const height = contents.clientHeight;
    const range = contents.scrollHeight - height;
    thumb.hidden = range <= 0 || height === 0;
    scrollArea.toggleAttribute('data-overflow', !thumb.hidden);
    if (thumb.hidden) return;
    const size = Math.min(height, Math.max(24, height * height / contents.scrollHeight));
    thumb.style.height = size + 'px';
    thumb.style.transform = 'translateY(' + (height - size) * contents.scrollTop / range + 'px)';
  }
  new ResizeObserver(updateThumb).observe(contents);
  new MutationObserver(updateThumb).observe(contents, { childList: true, subtree: true });
  contents.addEventListener('scroll', updateThumb, { passive: true });
  let dragOffset = 0;
  thumb.onpointerdown = event => {
    if (event.button !== 0) return;
    dragOffset = event.clientY - thumb.getBoundingClientRect().top;
    thumb.setPointerCapture(event.pointerId);
    event.preventDefault();
  };
  thumb.onpointermove = event => {
    if (!thumb.hasPointerCapture(event.pointerId)) return;
    const travel = contents.clientHeight - thumb.offsetHeight;
    if (travel > 0) contents.scrollTop = (event.clientY - scrollArea.getBoundingClientRect().top - dragOffset)
      * (contents.scrollHeight - contents.clientHeight) / travel;
  };
  if(nativeBookmarks){
    document.body.classList.add('aruni-bookmarks-layout');
    menu.classList.add('aruni-bookmarks-sidebar');
    contents.tabIndex=-1;
    actions.hidden=true;
  }
  const nextId=()=>rows.reduce((n,r)=>Math.max(n,Number(r.id)||0),0)+1;
  const children=id=>rows.filter(r=>(r.parentId||0)===id).sort((a,b)=>(a.order||0)-(b.order||0));
  const descendants=id=>{const found=new Set([id]);let changed=true;while(changed){changed=false;for(const r of rows)if(found.has(r.parentId)&&!found.has(r.id)){found.add(r.id);changed=true;}}return found;};
  const bookmarkProfile=()=>state.incognito?'__incognito__':state.activeProfileId;
  async function persist(next,profile=bookmarkProfile()){if(busy)throw Error('Дождитесь сохранения');busy=true;try{const saved=await api.replaceBookmarks(next,profile);if(bookmarkProfile()===profile){rows=saved;render();}return saved;}finally{busy=false;}}
  const updatePopover=()=>{const open=Boolean(document.querySelector('.bookmark-context'));shield.hidden=!(open||editor);return api.setPopover(open,'bookmarks');};
  async function change(payload){
    const result=await api.changeBookmark(payload);
    rows=result.rows;
    render();
    return result.id;
  }
  let menuEpoch=0, aruniSidebarRequest=null;
  async function requestAruniSidebar(open,epoch){
    aruniSidebarRequest=open;
    try{await api.setBookmarksSidebar(open);}
    finally{if(epoch===menuEpoch)aruniSidebarRequest=null;}
  }
  async function closeMenu(){
    const epoch=++menuEpoch;
    if(!nativeBookmarks&&!menu.hidden){
      const motion=menu.animate([{opacity:1,transform:'translateX(0)'},{opacity:0,transform:'translateX(-10px)'}],{duration:matchMedia('(prefers-reduced-motion:reduce)').matches?0:150,easing:'ease-out'});
      await motion.finished.catch(()=>{});
      if(epoch!==menuEpoch)return;
    }
    if(nativeBookmarks){
      closeActions(false);
      if(menu.contains(document.activeElement)){
        [...document.querySelectorAll('#sidebarButton,#compactSidebarButton')].find(b=>b.getClientRects().length)?.focus({preventScroll:true});
      }
    }else menu.hidden=true;
    pane='list';
    if(aruniRuntime)return requestAruniSidebar(false,epoch);
    const current=await api.setBookmarksSidebar(false);
    if(nativeBookmarks&&epoch===menuEpoch)setSidebar(false,current?.bookmarksSidebarMotion);
    if(!nativeBookmarks){updatePopover();api.setSuggestionsHeight(0);}
  }
  async function openMenu(id=0,editor=false){
    const epoch=++menuEpoch;
    if(state.overviewVisible)await api.setOverview(false);
    if(epoch!==menuEpoch)return;
    parent=id;manage=editor;pane='list';query='';menuSearch.value='';
    if(nativeBookmarks){
      section='bookmarks';
      if(aruniRuntime)return requestAruniSidebar(true,epoch);
      const current=await api.setBookmarksSidebar(true);
      if(epoch===menuEpoch)setSidebar(Boolean(current?.bookmarksSidebarVisible),current?.bookmarksSidebarMotion);
      renderMenu();
      return;
    }
    rows=await api.getBookmarks();
    if(epoch!==menuEpoch)return;
    menu.hidden=false;
    menu.animate([{opacity:0,transform:'translateX(-10px)'},{opacity:1,transform:'translateX(0)'}],{duration:matchMedia('(prefers-reduced-motion:reduce)').matches?0:180,easing:'cubic-bezier(.22,1,.36,1)'});
    await api.setBookmarksSidebar(true);
    await updatePopover();
    renderMenu();
    menuSearch.focus();
  }
  function icon(row,open=false){
    const n=el('span','bookmark-icon',nativeBookmarks?'':row.type==='folder'?'▱':(row.title||row.url||'•').trim().slice(0,1).toLocaleUpperCase());
    if(nativeBookmarks){
      n.setAttribute('aria-hidden','true');
      n.innerHTML=row.type==='folder'
        ? open
          ? '<svg viewBox="0 0 16 16" class="bookmark-folder-open"><path d="M2 12.5V4.8A1.3 1.3 0 0 1 3.3 3.5h3l1.6 1.7h4A1.3 1.3 0 0 1 13.2 6.5v.7M2 12.5l1.7-5.3h10.8l-1.6 4.7a1 1 0 0 1-1 .6Z"/></svg>'
          : '<svg viewBox="0 0 16 16"><path d="M2 4.8A1.3 1.3 0 0 1 3.3 3.5h3l1.6 1.7h4.8A1.3 1.3 0 0 1 14 6.5v4.7a1.3 1.3 0 0 1-1.3 1.3H3.3A1.3 1.3 0 0 1 2 11.2Z"/></svg>'
        : '<svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="6"/><path d="M2 8h12M8 2a9 9 0 0 1 0 12 9 9 0 0 1 0-12z"/></svg>';
    }
    if(row.type==='folder')return n;
    let source=row.favicon;if(!source&&/^https?:/.test(row.url||''))source='chrome://favicon2/?size=16&scaleFactor=2x&allowGoogleServerFallback=0&pageUrl='+encodeURIComponent(row.url);
    if(source){const im=el('img');im.src=source;im.alt='';im.referrerPolicy='no-referrer';im.onerror=()=>im.remove();n.append(im);}
    return n;
  }
  function item(row,compact=false){const b=button('',()=>row.type==='folder'?openMenu(row.id,manage):api.openBookmark(row.url));b.classList.add('bookmark-item');b.title=row.title||row.url;b.setAttribute('aria-label',b.title);b.append(icon(row),el('span','bookmark-label',row.title||row.url));if(compact&&(state.settings?.bookmarksIconsOnly||row.hideTitle))b.classList.add('icons-only');b.dataset.bookmarkId=String(row.id);b.draggable=!nativeBookmarks&&!!window.aruniQuery&&location.protocol==='file:';b.onpointerdown=e=>{if(!b.draggable&&e.button===0){gesture={id:row.id,x:e.clientX,y:e.clientY,pointer:e.pointerId,node:b,active:false};b.setPointerCapture(e.pointerId);}};b.ondragstart=e=>{drag=row.id;e.dataTransfer.setData('application/x-aruni-bookmark',String(row.id));e.dataTransfer.setData('text/plain',String(row.id));};b.ondragend=()=>{drag=0;};b.ondragover=e=>{if(drag)e.preventDefault();};b.ondrop=e=>{e.preventDefault();e.stopPropagation();move(drag,row).catch(err=>alert(err.message));};b.oncontextmenu=e=>{e.preventDefault();context(row,e);};return b;}
  // Internal pointer dragging also works in the native OSR shell, which does
  // not implement the operating system's HTML drag/drop protocol.
  let gesture=null, ghost=null, consumeClick=false, dropTarget=null;
  function dropPosition(node,y){
    if(!nativeBookmarks)return 'inside';
    const rect=node.getBoundingClientRect();
    const fraction=(y-rect.top)/rect.height;
    const folder=rows.find(row=>row.id===Number(node.dataset.bookmarkId))?.type==='folder';
    if(folder&&fraction>.22&&fraction<.78)return 'inside';
    return fraction<.5?'before':'after';
  }
  async function moveToFolder(id,folder){
    if(!id||descendants(id).has(folder))return;
    if(nativeBookmarks){sort='manual';await change({kind:'move',id,parentId:folder});return;}
    await persist(rows.map(r=>r.id===id?{...r,parentId:folder,order:rows.length}:r));
  }
  const finishDrag=()=>{
    if(nativeBookmarks&&!gesture)return;
    dropTarget?.removeAttribute('data-drop');
    dropTarget=null;
    ghost?.remove();
    ghost=null;
    gesture=null;
    drag=0;
    if(nativeBookmarks)requestAnimationFrame(render);
    else api.setSuggestionsHeight(0);
  };
  document.addEventListener('pointermove',e=>{
    if(!gesture||e.pointerId!==gesture.pointer)return;
    if(!gesture.active&&Math.hypot(e.clientX-gesture.x,e.clientY-gesture.y)>6){
      gesture.active=true;drag=gesture.id;ghost=gesture.node.cloneNode(true);ghost.classList.add('bookmark-drag-ghost');ghost.removeAttribute('data-bookmark-id');document.body.append(ghost);if(!nativeBookmarks)api.setSuggestionsHeight(innerHeight);
    }
    if(ghost){
      if(nativeBookmarks){
        dropTarget?.removeAttribute('data-drop');
        dropTarget=document.elementFromPoint(e.clientX,e.clientY)?.closest('[data-bookmark-id]')||null;
        if(dropTarget)dropTarget.dataset.drop=dropPosition(dropTarget,e.clientY);
      }
      ghost.style.left=(e.clientX+12)+'px';ghost.style.top=(e.clientY+12)+'px';e.preventDefault();}
  });
  document.addEventListener('pointerup',e=>{
    if(!gesture||e.pointerId!==gesture.pointer)return;
    if(gesture.active){
      consumeClick=true;const target=document.elementFromPoint(e.clientX,e.clientY)?.closest('[data-bookmark-id]');const id=gesture.id;
      if(target){const row=rows.find(r=>r.id===Number(target.dataset.bookmarkId));if(row)move(id,row,dropPosition(target,e.clientY)).catch(report);}
      else {
        const landing=document.elementFromPoint(e.clientX,e.clientY);
        if(landing?.closest('.bookmarks-bar'))moveToFolder(id,0).catch(report);
        else if(nativeBookmarks&&landing?.closest('.bookmark-tree'))moveToFolder(id,parent).catch(report);
      }
      setTimeout(()=>{consumeClick=false;},0);
    }
    finishDrag();
  });
  document.addEventListener('pointercancel',finishDrag);
  document.addEventListener('click',e=>{if(consumeClick){e.preventDefault();e.stopImmediatePropagation();}},true);
  async function move(id,target,position='inside'){if(!id||id===target.id)return;
    if(nativeBookmarks){
      if(descendants(id).has(target.id))return;
      if(position==='inside'&&target.type==='folder')return moveToFolder(id,target.id);
      sort='manual';
      await change({kind:'move',id,parentId:target.parentId||0,[position==='after'?'afterId':'beforeId']:target.id});
      return;
    }const moving=rows.find(r=>r.id===id);if(!moving||descendants(id).has(target.id))return;const next=rows.map(r=>({...r})), copy=next.find(r=>r.id===id);copy.parentId=target.type==='folder'?target.id:(target.parentId||0);const siblings=next.filter(r=>r.id!==id&&(r.parentId||0)===copy.parentId).sort((a,b)=>(a.order||0)-(b.order||0));const index=target.type==='folder'?siblings.length:siblings.findIndex(r=>r.id===target.id);siblings.splice(index,0,copy);siblings.forEach((r,i)=>r.order=i);await persist(next);}
  async function context(row,event){
    const en=state.settings?.language==='en',commands=[],items=[];
    const add=(ru,english,run)=>{commands.push(run);items.push({command:commands.length,label:en?english:ru});};
    add(row.type==='folder'?'Перейти в папку':'Открыть',row.type==='folder'?'Open folder':'Open',()=>row.type==='folder'?openMenu(row.id):api.openBookmark(row.url));
    if(row.type!=='folder'){
      add('Открыть в новой вкладке','Open in new tab',()=>api.openTab(row.url));
      add('Открыть в фоновой вкладке','Open in background tab',()=>api.openTab(row.url,true));
    }
    add('Редактировать','Edit',()=>edit(row));
    if(!nativeBookmarks)add(row.hideTitle?'Показать подпись':'Скрыть подпись',row.hideTitle?'Show label':'Hide label',()=>persist(rows.map(r=>r.id===row.id?{...r,hideTitle:!r.hideTitle}:r)));
    add('Переместить в корень','Move to root',()=>moveToFolder(row.id,0));
    add('Удалить','Delete',async()=>{
      const ids=descendants(row.id);
      if(row.type==='folder'&&ids.size>1){
        // window.confirm() returns false at once in the browser shell; ask with a native menu.
        const accepted=window.aruniConfirmBookmarkDelete
          ? await window.aruniConfirmBookmarkDelete(row.title)
          : await api.showMenu([{command:1,label:en?`Delete folder and ${ids.size-1} item(s)`:`Удалить папку и всё содержимое (${ids.size-1})`},{command:2,label:en?'Cancel':'Отмена'}],event.clientX||rect?.left||0,event.clientY||rect?.bottom||0,keyboard)===1;
        if(!accepted)return;
      }
      return nativeBookmarks?change({kind:'remove',id:row.id}):persist(rows.filter(r=>!ids.has(r.id)));
    });
    const rect=event.currentTarget?.getBoundingClientRect();
    const keyboard=event.keyboard===true;
    const command=await api.showMenu(items,event.clientX||rect?.left||0,event.clientY||rect?.bottom||document.querySelector(".browser-toolbar:not([hidden])")?.getBoundingClientRect().bottom||0,keyboard);
    if(command>0&&commands[command-1])await commands[command-1]();
  }

  let editor=null, editorReturn=null, editorGeneration=0;
  const profileKey=()=>String(state.activeProfileId)+':'+String(state.incognito);
  function closeEditor(restore=true){++editorGeneration;if(!editor)return;editor.remove();editor=null;api.setPopover(false,'bookmark-editor');updatePopover();if(restore&&editorReturn?.isConnected)editorReturn.focus();editorReturn=null;}
  async function edit(row=null,newFolder=false){
    closeEditor(false);
    const requestGeneration=editorGeneration,current=await api.getState();if(requestGeneration!==editorGeneration)return;state=current;
    const key=profileKey(),profile=state.incognito?'__incognito__':state.activeProfileId,generation=editorGeneration;
    rows=await api.getBookmarks();
    if(profileKey()!==key||generation!==editorGeneration)return;
    const page={...state.page};
    if(!row&&!newFolder){
      if(!/^https?:\/\//i.test(page.url||'')){if(!nativeBookmarks)await openMenu();return;}
      row=rows.find(mark=>mark.type!=='folder'&&mark.url===page.url)||null;
    }
    const isFolder=newFolder||row?.type==='folder';let existing=row;
    const en=state.settings?.language==='en',t=(ru,english)=>en?english:ru;
    editorReturn=document.activeElement;
    const box=el('form','bookmark-editor');editor=box;
    box.setAttribute('role','dialog');box.setAttribute('aria-label',t(existing?'Изменить закладку':isFolder?'Новая папка':'Сохранить закладку',existing?'Edit bookmark':isFolder?'New folder':'Save bookmark'));
    const top=el('div','bookmark-editor-head');top.append(el('strong','',box.getAttribute('aria-label')),button('×',()=>closeEditor()));top.lastChild.classList.add('aruni-close');top.lastChild.setAttribute('aria-label',t('Закрыть','Close'));box.append(top);
    function field(label,id,value){const wrap=el('label','bookmark-editor-field',label),input=el('input');input.id=id;input.value=value||'';input.required=true;wrap.append(input);box.append(wrap);return input;}
    const title=field(t('Название','Name'),'bookmarkTitle',existing?.title||(isFolder?'':page.title));
    const url=isFolder?null:field(t('Адрес','Address'),'bookmarkUrl',existing?.url||page.url);
    const place=el('label','bookmark-editor-field',t('Сохранить в','Save in')),select=el('select');select.id='bookmarkFolder';
    select.append(new Option(t('Панель закладок','Bookmarks bar'),'0'));
    const excluded=existing?descendants(existing.id):new Set();
    const path=mark=>{const names=[mark.title];let id=mark.parentId,depth=0;while(id&&depth++<64){const folder=rows.find(r=>r.id===id);if(!folder)break;names.unshift(folder.title);id=folder.parentId;}return names.join(' / ');};
    for(const mark of rows.filter(r=>r.type==='folder'&&!excluded.has(r.id)))select.append(new Option(path(mark),String(mark.id)));
    select.value=String(existing?.parentId??parent??0);if(select.selectedIndex<0)select.value='0';place.append(select);box.append(place);
    const error=el('p','bookmark-editor-error');error.setAttribute('role','alert');error.hidden=true;box.append(error);
    const footer=el('div','bookmark-editor-footer'),cancel=button(t('Отмена','Cancel'),()=>closeEditor()),save=button(t('Сохранить','Save'),()=>{});save.type='submit';footer.append(cancel,save);box.append(footer);
    box.onsubmit=async e=>{e.preventDefault();if(save.disabled)return;error.hidden=true;let address=url?.value.trim();
      if(url&&(!nativeBookmarks||address!==existing?.url)){try{const parsed=new URL(address);if(!['http:','https:'].includes(parsed.protocol)||!parsed.hostname||parsed.username||parsed.password)throw Error();address=parsed.href;}catch{error.textContent=t('Введите адрес HTTP или HTTPS.','Enter an HTTP or HTTPS address.');error.hidden=false;url.focus();return;}}
      if(!title.value.trim()){title.focus();return;}save.disabled=true;cancel.disabled=true;
      try{
        if(profileKey()!==key)throw Error(t('Профиль изменился. Откройте редактор заново.','The profile changed. Open the editor again.'));
        rows=await api.getBookmarks();
        if(profileKey()!==key)throw Error(t('Профиль изменился. Откройте редактор заново.','The profile changed. Open the editor again.'));
        const mark=existing?rows.find(r=>r.id===existing.id):null;
        if(existing&&!mark)throw Error(t('Закладка уже удалена.','This bookmark was deleted.'));
        const next=mark?{...mark}:{id:nextId(),type:isFolder?'folder':'url',createdAt:Date.now(),order:rows.length};
        Object.assign(next,{title:title.value.trim(),parentId:Number(select.value),updatedAt:Date.now()});if(url){if(mark&&address!==mark.url)next.favicon="";next.url=address;if(!mark&&address===page.url)next.favicon=page.favicon;}
        if(nativeBookmarks){
          if(Number(select.value)&&!rows.some(r=>r.id===Number(select.value)&&r.type==='folder'))throw Error(t('Папка была удалена. Выберите другую.','This folder was deleted. Choose another folder.'));
          next.id=await change({kind:'save',id:mark?.id,parentId:next.parentId,title:next.title,url:next.url,folder:isFolder});
        }else await persist(mark?rows.map(r=>r.id===mark.id?next:r):[...rows,next],profile);
        existing=next;
        if(nativeBookmarks&&isFolder&&next.parentId)expanded.add(next.parentId);
        if(profileKey()!==key)throw Error(t('Профиль изменился.','The profile changed.'));
        if(editor===box){closeEditor();if(nativeBookmarks){menuSignature='';renderMenu();}}
      }catch(reason){error.textContent=reason.message;error.hidden=false;save.disabled=false;cancel.disabled=false;}
    };
    document.body.append(box);await api.setPopover(true,'bookmark-editor');updatePopover();
    if(editor!==box)return;
    const anchor=(nativeBookmarks&&menu.contains(editorReturn)?menuHeading:document.querySelector(['classic','adaptive'].includes(state.settings?.layout)?'#favoritesButton':'.compact-toolbar [data-favorites]'))?.getBoundingClientRect();
    const toolbar=document.querySelector(['classic','adaptive'].includes(state.settings?.layout)?'.classic-toolbar':'.compact-toolbar');
    const width=box.getBoundingClientRect().width;box.style.left=Math.max(12,Math.min(innerWidth-width-12,(anchor?.right||innerWidth)-width))+'px';box.style.top=(anchor?.bottom||toolbar?.getBoundingClientRect().bottom||0)+10+'px';title.focus();title.select();
    box.onkeydown=e=>{if(e.key==='Escape'){e.preventDefault();e.stopPropagation();closeEditor();}else if(e.key==='Tab'){const focusable=[...box.querySelectorAll('button,input,select')].filter(n=>!n.disabled);if(e.shiftKey&&document.activeElement===focusable[0]){e.preventDefault();focusable.at(-1).focus();}else if(!e.shiftKey&&document.activeElement===focusable.at(-1)){e.preventDefault();focusable[0].focus();}}};
  }
  async function folder(){await edit(null,true);}
  async function add(){await edit();}
  function setupLegacyActions(){
    actions.append(button('Все закладки',()=>{pane='list';parent=0;query='';menuSearch.value='';manage=false;renderMenu();}),button('Управление закладками',()=>{pane='list';manage=true;renderMenu();}),button('Добавить текущую страницу',add),button('Создать папку',folder),button('Импортировать закладки…',openBookmarkImport));
  const options=el('div','bookmark-options');
  const settingsAction=button('Настройки закладок',openBookmarkSettings);
  settingsAction.id='bookmarkSettingsAction';options.append(settingsAction);menu.append(options);
  }
  function renderLegacyMenu(){if(pane==='import')return;contents.replaceChildren();if(parent){const current=rows.find(r=>r.id===parent);if(!current){parent=0;return renderLegacyMenu();}contents.append(button('‹ '+current.title,()=>{parent=current.parentId||0;renderMenu();}));}const matches=query?rows.filter(r=>(r.title+' '+(r.url||'')).toLocaleLowerCase().includes(query.toLocaleLowerCase())):children(parent);for(const r of matches){const line=el('div','bookmark-line');line.append(item(r));if(manage){line.append(button('Изменить',()=>edit(r)));}contents.append(line);}if(!matches.length)contents.append(el('p','','Закладок пока нет'));}
  let section='bookmarks',sort='manual',menuSignature='',reading=[],readingEpoch=0;
  const expanded=new Set(), t=(ru,en)=>state.settings?.language==='en'?en:ru;
  let more, plus, popup, tabs, bookmarkTab, readingTab, settingsAction, status;
  function report(error){
    if(status&&!menu.inert)status.textContent=error.message;
    else alert(error.message);
  }
  let sidebarAnimations=[], lastMotion=-1;
  function clearSidebarMotion(){
    const previous=sidebarAnimations;
    sidebarAnimations=[];
    for(const animation of previous)animation.cancel();
    document.body.removeAttribute('data-bookmarks-moving');
  }
  function setSidebar(open,motion){
    if(motion&&motion.startAt<lastMotion)return;
    if(!motion)clearSidebarMotion();
    const body=document.body;
    const moving=motion&&motion.startAt!==lastMotion;
    if(moving){
      lastMotion=motion.startAt;
      clearSidebarMotion();
    }
    body.toggleAttribute('data-bookmarks-sidebar',open);
    if(!open&&menu.contains(document.activeElement)){
      [...document.querySelectorAll('#sidebarButton,#compactSidebarButton')]
        .find(button=>button.getClientRects().length)?.focus({preventScroll:true});
    }
    menu.inert=!open;
    menu.setAttribute('aria-hidden',String(!open));
    menu.hidden=!open&&!menuPrewarm&&!sidebarAnimations.length&&!(moving&&motion.duration&&motion.open===open);
    if(!open)closeActions(false);
    if(!moving||!motion.duration||motion.open!==open){
      if(moving)requestAnimationFrame(updateBarOverflow);
      return;
    }
    const to=getComputedStyle(body).getPropertyValue('--aruni-bookmarks-width').trim();
    const animation=body.animate([{'--aruni-bookmarks-width':motion.from},{'--aruni-bookmarks-width':to}],
      {duration:motion.duration,easing:'cubic-bezier(.22,1,.36,1)',fill:'backwards'});
    animation.startTime=motion.startAt-performance.timeOrigin;
    const animations=sidebarAnimations=[animation];
    body.setAttribute('data-bookmarks-moving','');
    function finish(){
      if(sidebarAnimations!==animations)return;
      clearSidebarMotion();
      menu.hidden=menu.inert;
      updateBarOverflow();
    }
    animation.finished.then(finish,finish);
  }
  async function refreshReading(kind='get',payload){
    const epoch=++readingEpoch;
    const result=await api.readingList(kind,payload);
    if(epoch!==readingEpoch)return;
    reading=result;
    renderMenu();
  }
  function selectSection(value){
    section=value;
    pane='list';
    parent=0;
    query=menuSearch.value='';
    status.textContent='';
    renderMenu();
    if(value==='reading')refreshReading().catch(report);
  }
  function showAllBookmarks(){
    expanded.clear();
    selectSection('bookmarks');
  }
  async function openBookmarkSettings(){
    await closeMenu();
    if(window.aruniOpenSettingsSurface)return window.aruniOpenSettingsSurface('interface','bookmarkSettings');
    return api.openSettingsWindow('interface');
  }
  function closeActions(focus=true){
    if(!popup||popup.hidden)return;
    popup.hidden=true;
    more.setAttribute('aria-expanded','false');
    if(focus)more.focus({preventScroll:true});
  }
  function action(ru,en,run){
    return button(t(ru,en),async()=>{closeActions();await run();});
  }
  function showActions(sorting=false){
    const sortAction=action('Сортировка ›','Sort ›',()=>showActions(true));
    const list=sorting?[
      action('‹ Все действия','‹ All actions',()=>showActions()),
      ...[['manual','Вручную','Manually'],['title','По названию','By title'],['date','По дате добавления','By date added']].map(([value,ru,en])=>{
        const b=action(ru,en,()=>{sort=value;renderMenu();});
        b.setAttribute('aria-pressed',String(sort===value));
        return b;
      })
    ]:[
      action('Создать папку','New folder',()=>{section='bookmarks';pane='list';renderMenu();return folder();}),
      action('Управление закладками','Manage bookmarks',()=>api.manageBookmarks()),
      action('Все закладки','All bookmarks',showAllBookmarks),
      action('Импортировать закладки…','Import bookmarks…',()=>openBookmarkImport()),
      action('Экспортировать закладки…','Export bookmarks…',()=>api.exportBookmarks()),
      sortAction,
      settingsAction=action('Настройки закладок','Bookmark settings',openBookmarkSettings)
    ];
    if(!sorting)settingsAction.id='bookmarkSettingsAction';
    popup.replaceChildren(...list);
    popup.hidden=false;
    more.setAttribute('aria-expanded','true');
    list[0].focus();
  }
  function openBookmarkImport(){
    // Import 3.0: bookmarks files go through the native import dialog.
    closeMenu();
    const open=window.aruniOpenSettingsSurface;
    return open?open('profiles','importHtml'):api.openSettingsWindow('import');
  }
  function setupSidebar(){
    menuHeading.classList.add('bookmarks-heading-compact');
    plus=button('+',async()=>{
      status.textContent='';
      try{
        if(section==='reading')await refreshReading('add');
        else await add();
      }catch(error){report(error);}
    });
    plus.classList.add('bookmark-header-button');
    plus.innerHTML='<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3 8h10M8 3v10"/></svg>';
    more=button('⋯',()=>popup.hidden?showActions():closeActions());
    more.classList.add('bookmark-header-button');
    more.innerHTML='<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3 8h.01M8 8h.01M13 8h.01" stroke-width="2.4"/></svg>';
    more.setAttribute('aria-expanded','false');
    popup=el('div','bookmark-action-menu');
    popup.hidden=true;
    popup.onkeydown=e=>{
      if(e.key==='Escape'){e.preventDefault();e.stopPropagation();closeActions();return;}
      if(!['ArrowDown','ArrowUp','Home','End'].includes(e.key))return;
      e.preventDefault();
      const items=[...popup.children],index=items.indexOf(document.activeElement);
      const next=e.key==='Home'?0:e.key==='End'?items.length-1:(index+(e.key==='ArrowDown'?1:items.length-1))%items.length;
      items[next].focus();
    };
    menuHeading.append(plus,more,popup);
    status=el('p','bookmark-status');
    status.setAttribute('role','status');
    tabs=el('nav','bookmark-sections');
    bookmarkTab=button('',()=>selectSection('bookmarks'));
    readingTab=button('',()=>selectSection('reading'));
    bookmarkTab.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 4h12v16l-6-4-6 4Z"/></svg>';
    readingTab.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 6v13m0-13C9 4 5 4 3 5v13c3-1 6-1 9 1 3-2 6-2 9-1V5c-2-1-6-1-9 1Z"/></svg>';
    tabs.append(bookmarkTab,readingTab);
    menu.append(status,tabs);
    setSidebar(false);
    if(!aruniRuntime)api.onBookmarksMotion(motion=>{
      setSidebar(motion.open,motion);
      if(motion.open)renderMenu();
    });
    api.onReadingListChanged(()=>{if(section==='reading'&&!menu.inert)refreshReading().catch(report);});
    document.addEventListener('pointerdown',e=>{if(!menuHeading.contains(e.target))closeActions(false);});
    menu.addEventListener('focusout',e=>{
      if(!menuHeading.contains(e.relatedTarget))closeActions(false);
    });
    contents.onkeydown=e=>{
      const row=e.target.closest('.bookmark-item');
      if(!row)return;
      if(e.key==='ContextMenu'||e.shiftKey&&e.key==='F10'){
        e.preventDefault();
        const entry=rows.find(mark=>mark.id===Number(row.dataset.bookmarkId));
        if(entry)context(entry,{currentTarget:row,keyboard:true}).catch(report);
        return;
      }
      if(!['ArrowDown','ArrowUp','Home','End','ArrowLeft','ArrowRight'].includes(e.key))return;
      const id=Number(row.dataset.bookmarkId);
      const entry=rows.find(mark=>mark.id===id);
      if(e.key==='ArrowLeft'||e.key==='ArrowRight'){
        if(entry?.type==='folder'&&!query){
          e.preventDefault();
          if(e.key==='ArrowLeft'&&expanded.has(id))expanded.delete(id);
          else if(e.key==='ArrowRight'&&!expanded.has(id))expanded.add(id);
          else if(e.key==='ArrowRight')row.closest('li')?.querySelector('ul .bookmark-item')?.focus();
          else contents.querySelector('[data-bookmark-id="'+entry.parentId+'"]')?.focus();
          renderMenu();
        }else if(e.key==='ArrowLeft'&&entry?.parentId){
          e.preventDefault();
          contents.querySelector('[data-bookmark-id="'+entry.parentId+'"]')?.focus();
        }
        return;
      }
      e.preventDefault();
      const items=[...contents.querySelectorAll('.bookmark-item')],index=items.indexOf(row);
      const next=e.key==='Home'?0:e.key==='End'?items.length-1:Math.max(0,Math.min(items.length-1,index+(e.key==='ArrowDown'?1:-1)));
      items[next]?.focus();
    };
  }

  function readingItems(term){
    const scroll=el('ul','bookmark-branches');
    for(const entry of reading){
      if(!(entry.title+' '+entry.url).toLocaleLowerCase().includes(term))continue;
      const label=entry.title||entry.url;
      const open=button('',async()=>{
        await api.openBookmark(entry.url);
        if(!entry.read)await refreshReading('mark',{url:entry.url,read:true});
      });
      open.classList.add('bookmark-item');
      open.dataset.focusKey='reading:'+entry.url;
      open.title=entry.url;
      open.append(icon(entry),el('span','bookmark-label',label));
      const line=el('li','bookmark-line');
      line.toggleAttribute('data-unread',!entry.read);
      const toggle=button(entry.read?'○':'●',()=>refreshReading('mark',{url:entry.url,read:!entry.read}));
      toggle.dataset.focusKey='mark:'+entry.url;
      toggle.title=t(entry.read?'Отметить как непрочитанное':'Отметить как прочитанное',entry.read?'Mark as unread':'Mark as read');
      toggle.setAttribute('aria-label',toggle.title+' — '+label);
      const remove=button('×',()=>refreshReading('remove',{url:entry.url}));
      remove.title=t('Удалить','Remove');
      remove.setAttribute('aria-label',remove.title+' — '+label);
      line.append(open,toggle,remove);
      scroll.append(line);
    }
    return scroll;
  }

  function bookmarkBranch(items,byParent,nested=true){
    const branch=el('ul','bookmark-branches');
    for(const row of items){
      const entry=el('li');
      const line=el('div','bookmark-line');
      const control=item(row);
      control.dataset.focusKey='bookmark:'+row.id;
      if(row.type==='folder'){
        const open=expanded.has(row.id)&&nested;
        control.setAttribute('aria-expanded',String(open));
        const disclosure=el('span','bookmark-disclosure');
        disclosure.setAttribute('aria-hidden','true');
        const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
        const chevron=document.createElementNS(svg.namespaceURI,'path');
        svg.setAttribute('viewBox','0 0 12 12');
        chevron.setAttribute('d','m4.5 2.5 3.5 3.5-3.5 3.5');
        svg.append(chevron);
        disclosure.append(svg);
        if(open)control.querySelector('.bookmark-icon').replaceWith(icon(row,true));
        control.prepend(disclosure);
        control.onclick=()=>{
          if(!nested)return openMenu(row.id);
          if(open)expanded.delete(row.id);else expanded.add(row.id);
          renderMenu();
        };
      }else{
        control.onclick=e=>e.ctrlKey||e.metaKey?api.openTab(row.url).catch(report):api.openBookmark(row.url).catch(report);
        control.onauxclick=e=>{if(e.button===1)api.openTab(row.url,true).catch(report);};
        if(row.url===state.page?.url)control.setAttribute('aria-current','page');
      }
      control.oncontextmenu=e=>{e.preventDefault();context(row,e).catch(report);};
      line.append(control);
      entry.append(line);
      if(nested&&row.type==='folder'&&expanded.has(row.id))
        entry.append(bookmarkBranch(byParent.get(row.id)||[],byParent));
      branch.append(entry);
    }
    return branch;
  }

  function renderMenu(){
    if(!nativeBookmarks)return renderLegacyMenu();
    if(menu.inert||pane==='import'||gesture)return;
    const lang=state.settings?.language;
    const readingView=section==='reading';
    const signature=JSON.stringify([section,query,rows,reading,parent,[...expanded],sort,lang,state.page?.url,state.incognito]);
    plus.disabled=!(state.page?.url||'').match(/^https?:\/\//i)||readingView&&state.incognito;
    if(signature===menuSignature)return;
    menuSignature=signature;
    menuHeading.firstChild.textContent=readingView?t('Список для чтения','Reading list'):t('Закладки','Bookmarks');
    plus.title=readingView?t('Добавить в список для чтения','Add to Reading List'):t('Добавить текущую страницу','Add current page');
    plus.setAttribute('aria-label',plus.title);
    more.title=t('Действия с закладками','Bookmark actions');
    more.setAttribute('aria-label',more.title);
    menuSearch.placeholder=readingView?t('Поиск в списке','Search reading list'):t('Поиск закладок','Search bookmarks');
    menuSearch.setAttribute('aria-label',menuSearch.placeholder);
    bookmarkTab.title=t('Закладки','Bookmarks');
    readingTab.title=t('Список для чтения','Reading list');
    bookmarkTab.setAttribute('aria-label',bookmarkTab.title);
    readingTab.setAttribute('aria-label',readingTab.title);
    bookmarkTab.setAttribute('aria-pressed',String(!readingView));
    readingTab.setAttribute('aria-pressed',String(readingView));

    const active=document.activeElement;
    const focused=contents.contains(active),focusKey=focused&&active.dataset.focusKey;
    const scroll=contents.scrollTop;
    const term=query.trim().toLocaleLowerCase();
    contents.replaceChildren();
    if(readingView){
      const list=readingItems(term);
      if(list.childElementCount)contents.append(list);
      else contents.append(el('p','bookmark-empty',state.incognito?t('Откройте обычное окно','Open a regular window'):term?t('Ничего не найдено','No results'):t('Список пока пуст','Your reading list is empty')));
    }else{
      const ordered=rows.slice().sort((a,b)=>sort==='title'
        ? a.title.localeCompare(b.title,lang==='en'?'en':'ru')
        : sort==='date'?b.createdAt-a.createdAt:(a.order||0)-(b.order||0));
      const byParent=new Map(), byId=new Map(rows.map(row=>[row.id,row]));
      for(const row of ordered){
        const key=row.parentId||0;
        if(!byParent.has(key))byParent.set(key,[]);
        byParent.get(key).push(row);
      }
      const current=byId.get(parent);
      if(parent&&!current)parent=0;
      if(current&&!term)contents.append(button('‹ '+current.title,()=>{parent=current.parentId||0;renderMenu();contents.querySelector('.bookmark-item')?.focus();}));
      if(!term&&!parent){
        contents.append(el('h2','bookmark-group-label',t('Все закладки','All bookmarks')));
      }
      const matches=term?ordered.filter(row=>(row.title+' '+row.url).toLocaleLowerCase().includes(term)):byParent.get(parent)||[];
      if(matches.length)contents.append(bookmarkBranch(matches,byParent,!term));
      else contents.append(el('p','bookmark-empty',term?t('Ничего не найдено','No results'):t('Закладок пока нет','No bookmarks yet')));
    }
    contents.scrollTop=scroll;
    if(focused){
      const target=[...contents.querySelectorAll('[data-focus-key]')].find(node=>node.dataset.focusKey===focusKey);
      (target||contents.querySelector('button')||menuSearch).focus({preventScroll:true});
    }
  }
  if(nativeBookmarks)setupSidebar();else setupLegacyActions();
  function updateBarOverflow(){
    if(bar.hidden||!bar.lastElementChild)return;
    const more=bar.lastElementChild;
    const limit=bar.clientWidth-42;
    let used=12, hidden=false;
    for(const node of [...bar.children].slice(0,-1)){
      node.hidden=false;
      used+=node.getBoundingClientRect().width+4;
      node.hidden=used>limit;
      hidden||=node.hidden;
    }
    more.hidden=!hidden;
  }
  function renderBar(){if(nativeBookmarks&&gesture)return;const signature=JSON.stringify([state.settings?.layout,state.settings?.bookmarksIconsOnly,state.settings?.bookmarksBarPosition,state.bookmarksBarVisible,innerWidth,rows]);if(signature===barSignature)return;barSignature=signature;const host=document.querySelector(['classic','adaptive'].includes(state.settings?.layout)?'.classic-toolbar':'.compact-toolbar');if(host&&bar.parentElement!==host)host.append(bar);bar.replaceChildren();bar.hidden=!state.bookmarksBarVisible;document.body.dataset.bookmarksBar=String(!bar.hidden);document.body.dataset.bookmarksPosition=state.settings?.bookmarksBarPosition||'above';if(bar.hidden)return;const list=children(0);for(const row of list)bar.append(item(row,true));const more=button('»',()=>openMenu());more.classList.add('bookmarks-overflow');bar.append(more);requestAnimationFrame(updateBarOverflow);bar.ondragover=e=>{if(drag)e.preventDefault();};bar.ondrop=e=>{e.preventDefault();if(drag)persist(rows.map(r=>r.id===drag?{...r,parentId:0,order:rows.length}:r)).catch(err=>alert(err.message));};}
function renderOverview(){
 if(overview.hidden)return;const q=search.value.toLocaleLowerCase(),tabs=(state.tabs||[]).filter(t=>(t.title+' '+t.url).toLocaleLowerCase().includes(q));
 const signature=tabs.flatMap(t=>[t.id,t.title,t.url,t.favicon,t.active,t.thumbnail]);
 if(signature.length===overviewSignature.length&&signature.every((value,i)=>value===overviewSignature[i])&&grid.lastElementChild)return;
 overviewSignature=signature;
 const existing=new Map([...grid.querySelectorAll('[data-overview-id]')].map(n=>[Number(n.dataset.overviewId),n]));let index=0;
 for(const tab of tabs){let card=existing.get(tab.id);if(!card){card=el('article','overview-card');card.dataset.overviewId=tab.id;const preview=button('',async()=>{await api.switchTab(tab.id);await api.setOverview(false);});preview.classList.add('overview-preview');const caption=el('div','overview-caption'),title=el('span','overview-title'),close=button('×',()=>api.closeTab(tab.id));close.classList.add('aruni-close');caption.append(icon(tab),title,close);card.append(preview,caption);}
  existing.delete(tab.id);card.classList.toggle('active',!!tab.active);const preview=card.firstElementChild,caption=card.lastElementChild,title=tab.title||'Новая вкладка';preview.setAttribute('aria-label',title);caption.querySelector('.overview-title').textContent=title;caption.lastElementChild.setAttribute('aria-label',t('Закрыть ','Close ')+title);
  const imageKey=String(tab.favicon||'')+'|'+title;if(card.iconKey!==imageKey){caption.firstElementChild.replaceWith(icon(tab));card.iconKey=imageKey;}
  if(card.thumbnail!==tab.thumbnail){card.thumbnail=tab.thumbnail;preview.replaceChildren();if(tab.thumbnail){const image=el('img');image.decoding='async';image.src=tab.thumbnail;image.alt='';preview.append(image);}else preview.append(el('span','preview-placeholder','Превью появится после просмотра вкладки'));}
  if(grid.children[index]!==card)grid.insertBefore(card,grid.children[index]||null);index++;
 }
 for(const node of existing.values())node.remove();let add=grid.querySelector('.overview-new');if(!add){add=button('+ Новая вкладка',async()=>{await api.newTab();await api.setOverview(false);});add.classList.add('overview-new');grid.append(add);}if(grid.lastElementChild!==add)grid.append(add);
}
  let overviewMotion=null, overviewClosing=false;
  function stopOverviewMotion(){const old=overviewMotion;overviewMotion=null;old?.cancel();overviewClosing=false;}
  function render(){renderBar();if(!menu.hidden)renderMenu();overview.hidden=!state.overviewVisible&&!overviewPrewarm;if(overview.hidden&&overviewMotion)stopOverviewMotion();renderOverview();}
  for(const [selector,before] of [['.classic-main-row','#newTabButton'],['.compact-center-cluster','#compactNewTabButton']]){const host=document.querySelector(selector);if(!host)continue;const tabs=button('',async()=>{closeMenu();await api.setOverview(!state.overviewVisible);});tabs.classList.add('navigation-toolbar-button',selector==='.classic-main-row'?'toolbar-button':'compact-control');tabs.title='Обзор вкладок';tabs.setAttribute('aria-label','Обзор вкладок');tabs.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M17 7V6a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h2"/><rect x="7" y="7" width="14" height="14" rx="1.8"/></svg>';tabs.id=before==='#compactNewTabButton'?'compactTabOverviewButton':'tabOverviewButton';host.querySelector(before)?.before(tabs);}
  document.addEventListener('click',e=>{if(e.target.closest('#favoritesButton,[data-favorites]')){e.preventDefault();e.stopImmediatePropagation();edit();}else if(e.target.closest('#sidebarButton,#compactSidebarButton')){e.preventDefault();e.stopImmediatePropagation();closeEditor(false);if(aruniRuntime?!(aruniSidebarRequest??!menu.inert):nativeBookmarks?menu.inert:menu.hidden)openMenu();else closeMenu();}},true);
  document.addEventListener('pointerdown',e=>{if(!e.target.closest('.bookmark-context')){document.querySelector('.bookmark-context')?.remove();updatePopover();}});
  shield.addEventListener('pointerdown',()=>closeEditor());
  document.addEventListener('keydown',e=>{if(e.defaultPrevented)return;if(e.key==='Escape'){if(editor){closeEditor();return;}if(!nativeBookmarks||menu.contains(e.target))closeMenu();if(state.overviewVisible)api.setOverview(false);}if(e.ctrlKey&&e.shiftKey&&e.key.toLowerCase()==='b'){e.preventDefault();api.setBookmarksAuto(!state.bookmarksBarVisible);}});
  let autoTimer=0;
  for(const header of document.querySelectorAll('.browser-toolbar')){header.addEventListener('pointerenter',()=>{clearTimeout(autoTimer);if(state.settings?.bookmarksBarMode==='auto'&&!state.bookmarksBarVisible)api.setBookmarksAuto(true);});header.addEventListener('pointerleave',()=>{autoTimer=setTimeout(()=>{if(state.settings?.bookmarksBarMode==='auto'&&(nativeBookmarks?menu.inert:menu.hidden)&&!bar.matches(':hover'))api.setBookmarksAuto(false);},500);});}
  bar.addEventListener('pointerenter',()=>clearTimeout(autoTimer));bar.addEventListener('pointerleave',()=>{if(state.settings?.bookmarksBarMode==='auto'&&(nativeBookmarks?menu.inert:menu.hidden))api.setBookmarksAuto(false);});
  window.addEventListener('resize',renderBar);
  if(nativeBookmarks)new ResizeObserver(()=>{barSignature='';renderBar();}).observe(document.querySelector('.classic-toolbar'));
  // Aruni: prewarm the tab overview once while it is invisible (opacity ~0, inert) so its DOM,
  // style, raster and GPU pipelines are ready before the first real open.
  // Aruni: prewarm the tab overview and the bookmarks panel once while invisible (filter opacity ~0,
  // inert): real thumbnails, the real open/close animations and the menu layout, so the first real
  // open is already warm (fresh-profile GPU pipelines, thumbnail capture, first layout).
  const prewarmFrames=n=>new Promise(r=>{const step=()=>--n<=0?r():requestAnimationFrame(step);requestAnimationFrame(step);});
  const prewarmMenu=async()=>{
    if(!menu.hidden||state.bookmarksSidebarVisible||document.visibilityState==='hidden')return;
    const inert=menu.inert;menuPrewarm=true;menu.inert=true;menu.classList.add('aruni-prewarm-menu');menu.hidden=false;
    try{renderMenu();menu.getBoundingClientRect();await prewarmFrames(4);}
    finally{menuPrewarm=false;menu.classList.remove('aruni-prewarm-menu');
      if(!state.bookmarksSidebarVisible){menu.inert=inert;menu.hidden=true;}}
  };
  const prewarmOverview=async()=>{
    if(!overview.hidden||state.overviewVisible||document.visibilityState==='hidden')return;
    const inert=overview.inert,live=()=>!state.overviewVisible&&document.visibilityState!=='hidden';
    // Invisible via a composited opacity animation (0.01), not a filter: the first real open/close then
    // reuses the same render surface, viz/raster GPU pipelines as this prewarm.
    const P=0.01;
    overviewPrewarm=true;overview.inert=true;overview.classList.add('aruni-prewarm-overview');
    const motions=[overview.animate([{opacity:P},{opacity:P}],{duration:60000,fill:'both'})];overview.hidden=false;
    try{renderOverview();overview.getBoundingClientRect();
      await api.prewarmOverviewThumbnails?.().catch(()=>{});
      const until=performance.now()+1500;
      while(live()&&performance.now()<until&&!overview.querySelector('img[src^="data:"]'))await new Promise(r=>setTimeout(r,50));
      await prewarmFrames(3);
      if(live()){const open=overview.animate([{opacity:0,transform:'translateY(8px)'},{opacity:P,transform:'none'}],{duration:240,easing:'cubic-bezier(.22,1,.36,1)'});motions.push(open);await open.finished.catch(()=>{});}
      if(live())await prewarmFrames(3);
      if(live()){const close=overview.animate([{opacity:P,transform:'none'},{opacity:0,transform:'translateY(6px)'}],{duration:180,easing:'cubic-bezier(.4,0,.6,1)',fill:'forwards'});motions.push(close);await close.finished.catch(()=>{});await prewarmFrames(2);}
    }finally{for(const m of motions)m.cancel();overviewPrewarm=false;overview.classList.remove('aruni-prewarm-overview');
      if(!state.overviewVisible){overview.inert=inert;overview.hidden=true;}}
    await prewarmMenu().catch(()=>{});
  };
  window.aruniNavigation={openBookmarks:openMenu,prewarmOverview,cancelOverviewClose:()=>{
    if(overviewClosing)stopOverviewMotion();
  },animateOverviewClose:async()=>{
    if(overview.hidden)return;
    if(overviewClosing&&overviewMotion)return overviewMotion.finished.catch(()=>{});
    const current=getComputedStyle(overview),opacity=current.opacity,transform=current.transform;
    stopOverviewMotion();overviewClosing=true;
    const reduced=matchMedia('(prefers-reduced-motion:reduce)').matches;
    const animation=overview.animate([{opacity,transform},{opacity:0,transform:reduced?'none':'translateY(6px)'}],{duration:reduced?60:180,easing:'cubic-bezier(.4,0,.6,1)',fill:'forwards'});
    overviewMotion=animation;
    await animation.finished.catch(()=>{});
  }};
  api.onEditBookmark?.(async id=>{rows=await api.getBookmarks();const row=rows.find(r=>r.id===id);if(row)edit(row);});
  const apply=s=>{const changed=profileKey()!==String(s.activeProfileId)+':'+String(s.incognito),entered=s.overviewVisible&&!state.overviewVisible;state=s;if(changed)closeEditor(false);if(changed){reading=[];++readingEpoch;clearSidebarMotion();lastMotion=-1;if(section==='reading'&&s.bookmarksSidebarVisible)refreshReading().catch(report);}rows=s.bookmarks||rows;if(nativeBookmarks)setSidebar(!!s.bookmarksSidebarVisible&&!s.fullscreen,s.fullscreen?null:s.bookmarksSidebarMotion);else menu.hidden=!s.bookmarksSidebarVisible;if(entered){closeEditor(false);closeMenu();}render();document.querySelectorAll('#sidebarButton,#compactSidebarButton').forEach(n=>{n.title=s.settings?.language==='en'?'Bookmarks':'Закладки';n.setAttribute('aria-label',n.title);n.setAttribute('aria-expanded',String(!!s.bookmarksSidebarVisible&&!s.fullscreen));});document.querySelectorAll('#favoritesButton,[data-favorites]').forEach(n=>{n.title=s.settings?.language==='en'?'Save bookmark':'Сохранить закладку';const saved=rows.some(r=>r.url===s.page?.url);n.classList.toggle('bookmark-saved',saved);n.setAttribute('aria-pressed',String(saved));});if(entered){search.value='';renderOverview();search.focus();const reduced=matchMedia('(prefers-reduced-motion:reduce)').matches;stopOverviewMotion();const animation=overview.animate([{opacity:0,transform:reduced?'none':'translateY(8px)'},{opacity:1,transform:'none'}],{duration:reduced?60:240,easing:'cubic-bezier(.22,1,.36,1)'});overviewMotion=animation;animation.finished.then(()=>{if(overviewMotion===animation)stopOverviewMotion();},()=>{});}};api.onState(apply);api.getState().then(apply);
})();
