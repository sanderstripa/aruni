// Aruni: hover preview of an inactive tab. Native side feeds the same ThumbnailTabHelper image that
// Chromium's built-in tab hover card (TabHoverCardImages) uses; Webium has no Views tab strip, so this
// small card is the WebUI counterpart. Active tabs keep the normal text tooltip.
(()=>{
  const bridge=()=>window.browserShell;
  const TAB='[role="tab"][data-tab-id]';
  const tabOf=node=>node?.closest?.(TAB)||null;
  const handles=node=>{
    const tab=tabOf(node);
    return !!tab&&!!bridge()?.tabPreview&&!tab.classList.contains('active')&&tab.getAttribute('aria-selected')!=='true';
  };
  window.aruniTabHoverCard={handles};
  const card=document.createElement('div');
  card.id='tabHoverCard';card.className='tab-hover-card';card.hidden=true;card.setAttribute('role','presentation');
  const frame=document.createElement('div'),image=document.createElement('img'),title=document.createElement('strong'),host=document.createElement('small');
  frame.className='tab-hover-image';image.alt='';image.decoding='async';frame.append(image);
  card.append(frame,title,host);document.body.append(card);
  let owner=null,timer=0,poll=0,epoch=0,expanded=false;
  const place=()=>{
    if(!owner||card.hidden)return;
    const r=owner.getBoundingClientRect(),size=card.getBoundingClientRect();
    card.style.left=Math.max(8,Math.min(r.left,innerWidth-size.width-8))+'px';
    const below=r.bottom+8,toolbar=!!owner.closest('.browser-toolbar');
    card.style.top=(toolbar?below:(below+size.height+8<=innerHeight?below:Math.max(8,r.top-size.height-8)))+'px';
    if(toolbar){expanded=true;bridge()?.setSuggestionsHeight(Math.ceil(below+size.height+8));}
  };
  const hide=()=>{
    clearTimeout(timer);clearTimeout(poll);epoch++;
    if(owner){owner=null;bridge()?.tabPreview?.('').catch(()=>{});}
    card.hidden=true;
    if(expanded){expanded=false;if(!document.querySelector('.suggestions.visible'))bridge()?.setSuggestionsHeight(0);}
  };
  const load=async(tab,mine,attempt)=>{
    let data;
    try{data=await bridge().tabPreview(String(tab.dataset.tabId));}catch{return;}
    if(mine!==epoch||owner!==tab||!tab.isConnected)return;
    const strong=tab.querySelector('strong');
    title.textContent=data?.title||strong?.textContent||tab.getAttribute('aria-label')||'';
    host.textContent=data?.host||'';host.hidden=!host.textContent;
    if(data?.image){if(image.src!==data.image)image.src=data.image;frame.hidden=false;frame.classList.remove('loading');}
    else if(attempt<6){frame.hidden=false;frame.classList.add('loading');image.removeAttribute('src');poll=setTimeout(()=>load(tab,mine,attempt+1),250);}
    else frame.hidden=true;
    card.hidden=false;place();
  };
  const show=tab=>{
    if(tab===owner)return;
    const visible=!card.hidden;
    clearTimeout(timer);clearTimeout(poll);epoch++;
    const mine=epoch;owner=tab;
    timer=setTimeout(()=>load(tab,mine,0),visible?0:450);
  };
  document.addEventListener('pointerover',event=>{if(event.pointerType==='touch')return;const tab=tabOf(event.target);if(handles(tab))show(tab);else if(owner&&!tabOf(event.target))hide();});
  document.addEventListener('pointerout',event=>{if(owner&&!owner.contains(event.relatedTarget))hide();});
  for(const name of ['pointerdown','keydown','dragstart','wheel','contextmenu'])document.addEventListener(name,hide,true);
  document.addEventListener('scroll',hide,true);
  window.addEventListener('blur',hide);
  window.addEventListener('resize',hide);
})();
