(()=>{
  if(globalThis.__aruniConsent)return;
  const rejectButtons=[
    '#onetrust-banner-sdk button#onetrust-reject-all-handler',
    '#CybotCookiebotDialog button#CybotCookiebotDialogBodyButtonDecline',
    '#didomi-host button#didomi-notice-disagree-button',
  ];
  let timer=0, stopped=false;
  const observer=new MutationObserver(()=>{
    if(!timer)timer=setTimeout(scan,150);
  });
  const stop=()=>{
    stopped=true;
    clearTimeout(timer);
    clearTimeout(deadline);
    observer.disconnect();
    removeEventListener('pagehide',stop);
    document.removeEventListener('visibilitychange',onVisibility);
  };
  function scan(){
    timer=0;
    if(stopped||document.hidden)return;
    const buttons=Array.from(document.querySelectorAll(rejectButtons.join(','))).filter(button=>{
      if(button.disabled||button.getAttribute('aria-disabled')==='true'||
          button.closest('[hidden],[inert],[aria-hidden="true"]'))return false;
      const style=getComputedStyle(button);
      if(style.visibility!=='visible'||style.display==='none')return false;
      const {x,y,width,height}=button.getBoundingClientRect();
      return width>0&&height>0&&x+width>0&&y+height>0&&x<innerWidth&&y<innerHeight;
    });
    if(buttons.length===1){
      stop();
      buttons[0].click();
    }
  }
  function onVisibility(){
    if(!document.hidden&&!stopped&&!timer)timer=setTimeout(scan,150);
  }
  globalThis.__aruniConsent={stop};
  const deadline=setTimeout(stop,15000);
  addEventListener('pagehide',stop,{once:true});
  document.addEventListener('visibilitychange',onVisibility);
  observer.observe(document,{
    childList:true,subtree:true,attributes:true,
    attributeFilter:['class','style','hidden','aria-hidden','disabled','aria-disabled','inert']
  });
  scan();
})();
