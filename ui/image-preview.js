(()=>{
  if(globalThis.__aruniImagePreviewInstalled)return;
  globalThis.__aruniImagePreviewInstalled=true;
  let hovered=null;
  let source=null;
  let overlay=null;

  function close(){
    overlay?.remove();
    overlay=null;
    source=null;
  }

  function original(image){
    const href=image.closest('a[href]')?.href;
    if(href){
      const url=new URL(href);
      if(url.origin===location.origin&&/^https?:$/.test(url.protocol)&&
          /\.(?:avif|gif|jpe?g|png|webp|bmp)$/i.test(url.pathname))return url.href;
    }
    return image.currentSrc||image.src;
  }

  function imageUnderPointer(event){
    return event.composedPath().find(node=>node instanceof HTMLImageElement)||null;
  }

  function show(image){
    if(source===image)return;
    close();
    if(!image?.isConnected||!image.naturalWidth)return;
    const url=original(image);
    if(!url||!(/^(?:https?:|blob:|data:image\/)/i.test(url)))return;

    source=image;
    const host=document.createElement('span');
    const shadow=host.attachShadow({mode:'closed'});
    const frame=document.createElement('span');
    const preview=new Image();
    const viewport=window.visualViewport;
    const width=viewport?.width||innerWidth;
    const height=viewport?.height||innerHeight;
    host.setAttribute('aria-hidden','true');
    host.popover='manual';
    for(const [name,value] of Object.entries({
      all:'initial',position:'fixed',inset:'0',width:'100%',height:'100%',
      display:'grid','place-items':'center','pointer-events':'none',
      background:'transparent',overflow:'hidden','z-index':'2147483647'
    }))host.style.setProperty(name,value,'important');
    Object.assign(frame.style,{
      display:'block',padding:'4px',borderRadius:'8px',background:'Canvas',
      boxShadow:'0 4px 26px rgb(0 0 0 / 35%)',visibility:'hidden'
    });
    Object.assign(preview.style,{
      display:'block',width:'auto',height:'auto',maxWidth:Math.max(1,width-32)+'px',
      maxHeight:Math.max(1,height-32)+'px',objectFit:'contain',borderRadius:'5px'
    });
    preview.referrerPolicy='no-referrer';
    preview.decoding='async';
    preview.addEventListener('load',()=>{
      if(overlay===host)frame.style.visibility='visible';
    });
    preview.addEventListener('error',()=>{
      if(overlay!==host)return;
      const fallback=image.currentSrc||image.src;
      if(fallback&&preview.src!==fallback)preview.src=fallback;
      else close();
    });
    frame.append(preview);
    shadow.append(frame);
    document.documentElement.append(host);
    overlay=host;
    try{host.showPopover();}catch{}
    preview.src=url;
  }

  addEventListener('pointermove',event=>{
    if(!event.isTrusted||event.pointerType!=='mouse')return;
    hovered=imageUnderPointer(event);
    if(event.altKey&&!event.ctrlKey&&!event.metaKey)show(hovered);
    else close();
  },{capture:true,passive:true});
  addEventListener('keydown',event=>{
    if(!event.isTrusted)return;
    if(event.key==='Alt'&&!event.ctrlKey&&!event.metaKey){
      show(hovered);
      if(overlay)event.preventDefault();
    }else if(event.key==='Escape')close();
  },true);
  addEventListener('keyup',event=>{
    if(event.isTrusted&&!event.altKey){
      if(event.key==='Alt'&&overlay)event.preventDefault();
      close();
    }
  },true);
  document.addEventListener('pointerleave',()=>{hovered=null;close();});
  addEventListener('blur',()=>{hovered=null;close();});
  addEventListener('pagehide',()=>{hovered=null;close();});
  addEventListener('resize',close,{passive:true});
  addEventListener('scroll',()=>{hovered=null;close();},{capture:true,passive:true});
})();
