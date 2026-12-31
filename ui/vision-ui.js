(()=>{
  'use strict';
  const api=window.browserShell;
  if(!api)return;
  let state={};
  const words={
    ru:{qr:'QR-код',close:'Закрыть'},
    en:{qr:'QR code',close:'Close'},
  };
  const tr=key=>words[state.settings?.language==='en'?'en':'ru'][key];
  function element(tag,text){
    const node=document.createElement(tag);
    if(text!==undefined)node.textContent=text;
    return node;
  }
  function button(text,action){
    const node=element('button',text);
    node.type='button';
    node.addEventListener('click',action);
    return node;
  }
  const panel=element('section');
  panel.className='aruni-translation aruni-vision-panel';
  panel.hidden=true;
  panel.setAttribute('role','dialog');
  document.body.append(panel);
  function close(){
    if(panel.hidden)return;
    panel.hidden=true;
    panel.replaceChildren();
    panel.classList.remove('aruni-vision','aruni-qr');
    api.setPopover(false,'vision');
    api.setSuggestionsHeight(0);
  }
  function position(){
    if(panel.hidden)return;
    const toolbar=document.querySelector('.browser-toolbar:not([hidden])');
    const top=Math.max(8,Math.min((toolbar?.getBoundingClientRect().bottom||48)+8,innerHeight-120));
    panel.style.top=top+'px';
    panel.style.maxHeight=Math.max(100,innerHeight-top-12)+'px';
  }
  api.onState(value=>{state=value;});
  api.getState().then(value=>{state=value;});
  window.addEventListener('resize',position);
  api.onQRRequest(snapshot=>{
    close();
    const text=snapshot.text??snapshot.url;
    if(typeof text!=='string'||!text||typeof window.qrcode!=='function')return;
    const english=state.settings?.language==='en';
    const result=element('p');
    result.setAttribute('role','status');
    const qr=window.qrcode(0,'M');
    try{
      qr.addData(text,'Byte');
      qr.make();
    }catch{
      result.textContent=english?'This address is too long for a QR code.':'Адрес слишком длинный для QR-кода.';
    }
    const canvas=element('canvas');
    const actions=[];
    if(!result.textContent){
      const count=qr.getModuleCount(),scale=Math.max(2,Math.floor(240/(count+8)));
      canvas.setAttribute('role','img');
      canvas.setAttribute('aria-label',tr('qr')+': '+text);
      canvas.width=canvas.height=(count+8)*scale;
      const dc=canvas.getContext('2d');
      dc.fillStyle='#fff';
      dc.fillRect(0,0,canvas.width,canvas.height);
      dc.fillStyle='#000';
      for(let y=0;y<count;y++)for(let x=0;x<count;x++)if(qr.isDark(y,x))dc.fillRect((x+4)*scale,(y+4)*scale,scale,scale);
      const png=()=>new Promise((resolve,reject)=>{
        canvas.toBlob(blob=>blob?resolve(blob):reject(new Error('PNG encoding failed')),'image/png');
      });
      actions.push(canvas,element('p',text),button(english?'Copy PNG':'Копировать PNG',async()=>{
        try{
          await navigator.clipboard.write([new ClipboardItem({'image/png':png()})]);
          result.textContent=english?'QR code copied.':'QR-код скопирован.';
        }catch{
          result.textContent=english?'Could not copy the QR code.':'Не удалось скопировать QR-код.';
        }
      }),button(english?'Save PNG':'Сохранить PNG',async()=>{
        try{
          const url=URL.createObjectURL(await png());
          const link=element('a');
          link.href=url;
          link.download='aruni-qr.png';
          link.click();
          setTimeout(()=>URL.revokeObjectURL(url),60000);
        }catch{
          result.textContent=english?'Could not save the QR code.':'Не удалось сохранить QR-код.';
        }
      }));
    }
    panel.setAttribute('aria-label',tr('qr'));
    panel.replaceChildren(element('h2',tr('qr')),...actions,button(tr('close'),close),result);
    panel.classList.add('aruni-qr');
    panel.hidden=false;
    position();
    api.setPopover(true,'vision');
    api.setSuggestionsHeight(innerHeight);
  });
  api.onVisionRequest(async snapshot=>{
    close();
    const english=state.settings?.language==='en';
    const label=(ru,en)=>english?en:ru;
    const mode=snapshot?.mode;
    const title=mode==='qr'?label('QR-коды на изображении','QR codes in image'):
      label('Распознавание текста','Recognize text');
    const status=element('p');
    status.setAttribute('role','status');
    const body=element('div');
    panel.setAttribute('aria-label',title);
    panel.replaceChildren(element('h2',title),body,status,button(tr('close'),close));
    panel.classList.toggle('aruni-vision',mode==='region');
    panel.classList.remove('aruni-qr');
    panel.hidden=false;
    position();
    api.setPopover(true,'vision');
    api.setSuggestionsHeight(innerHeight);
    const current=()=>!panel.hidden&&panel.contains(body);
    const error=()=>{if(current())status.textContent=label('Не удалось обработать изображение.','Could not process the image.');};
    const copyText=text=>navigator.clipboard.writeText(text).then(()=>{
      if(current())status.textContent=label('Скопировано.','Copied.');
    }).catch(error);
    async function recognize(image){
      status.textContent=label('Распознавание…','Recognizing…');
      try{
        const {recognizeText}=await import('./local-vision.mjs');
        const text=(await recognizeText(image)).trim();
        if(!current())return;
        if(!text){
          status.textContent=label('Текст не найден.','No text found.');
          return;
        }
        const field=element('textarea');
        field.value=text;
        field.rows=8;
        field.setAttribute('aria-label',label('Распознанный текст','Recognized text'));
        body.replaceChildren(field,button(label('Копировать','Copy'),()=>copyText(field.value)));
        status.textContent='';
        field.focus();
      }catch{error();}
    }
    try{
      if(!snapshot?.image){error();return;}
      const prefix='data:image/png;base64,';
      if(!snapshot.image.startsWith(prefix)){error();return;}
      const image=new Blob([Uint8Array.fromBase64(snapshot.image.slice(prefix.length))],{type:'image/png'});
      if(!current())return;
      if(mode==='qr'){
        status.textContent=label('Поиск QR-кодов…','Scanning QR codes…');
        const {readQRCodes}=await import('./local-vision.mjs');
        const codes=await readQRCodes(image);
        if(!current())return;
        status.textContent=codes.length?'':label('QR-коды не найдены.','No QR codes found.');
        for(const code of codes){
          const row=element('div');
          row.append(element('p',code),button(label('Копировать','Copy'),()=>copyText(code)));
          let url;
          try{url=new URL(code);}catch{}
          if(url&&['http:','https:'].includes(url.protocol)&&!url.username&&!url.password){
            row.append(button(label('Открыть ссылку…','Open link…'),()=>{
              const confirm=button(label('Подтвердить открытие','Confirm opening'),async()=>{
                try{await api.openTab(url.href);close();}catch{error();}
              });
              row.querySelector('button:last-child').replaceWith(confirm);
              confirm.focus();
            }));
          }
          body.append(row);
        }
        return;
      }
      if(mode!=='region'){await recognize(image);return;}
      const bitmap=await createImageBitmap(image);
      if(!current()){bitmap.close();return;}
      const canvas=element('canvas');
      canvas.width=bitmap.width;
      canvas.height=bitmap.height;
      canvas.setAttribute('aria-label',label('Выбор области снимка','Screenshot region selection'));
      const dc=canvas.getContext('2d');
      let start=null, selection=null;
      function draw(){
        dc.drawImage(bitmap,0,0);
        if(selection){
          const [x,y,w,h]=selection;
          dc.strokeStyle='#287cf0';dc.lineWidth=Math.max(2,canvas.width/300);
          dc.strokeRect(x,y,w,h);
        }
      }
      function point(event){
        const bounds=canvas.getBoundingClientRect();
        return [
          Math.max(0,Math.min(canvas.width,Math.round((event.clientX-bounds.left)*canvas.width/bounds.width))),
          Math.max(0,Math.min(canvas.height,Math.round((event.clientY-bounds.top)*canvas.height/bounds.height))),
        ];
      }
      const run=button(label('Распознать','Recognize'),async()=>{
        if(run.disabled)return;
        run.disabled=true;
        const [x,y,w,h]=selection??[0,0,canvas.width,canvas.height];
        const crop=element('canvas');crop.width=w;crop.height=h;
        draw();
        crop.getContext('2d').drawImage(bitmap,x,y,w,h,0,0,w,h);
        const blob=await new Promise(resolve=>crop.toBlob(resolve,'image/png'));
        if(blob){await recognize(blob);}else error();
        if(current())run.disabled=false;
      });
      const full=button(label('Весь снимок','Full screenshot'),()=>{selection=null;draw();});
      canvas.onpointerdown=event=>{
        if(event.button!==0)return;
        start=point(event);
        canvas.setPointerCapture(event.pointerId);
      };
      canvas.onpointermove=event=>{
        if(!start)return;
        const [x,y]=point(event);
        selection=[Math.min(start[0],x),Math.min(start[1],y),Math.abs(start[0]-x),Math.abs(start[1]-y)];
        draw();
      };
      canvas.onpointerup=canvas.onpointercancel=()=>{
        start=null;
        if(selection&&(selection[2]<3||selection[3]<3)){selection=null;draw();}
      };
      draw();
      body.append(element('p',label('Выделите область на снимке или распознайте его целиком.',
        'Select a region on the screenshot or recognize the entire image.')),canvas,run,full);
    }catch{error();}
  });
  document.addEventListener('keydown',event=>{
    if(event.key==='Escape'&&!panel.hidden){event.preventDefault();close();}
  });
  document.addEventListener('pointerdown',event=>{
    if(!panel.hidden&&!panel.contains(event.target))close();
  });
})();
