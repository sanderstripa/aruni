import {sendWithPromise} from 'chrome://resources/js/cr.js';
const $=id=>document.getElementById(id);
const request=(action,payload=null)=>sendWithPromise('aruniHome',action,payload);
const report=e=>{$('featurePageMessage').textContent=String(e?.message??e);};
const openSection=async section=>{await request('home.features.settings',section);$('featurePageMessage').textContent='';};
const cfg=await request('home.get').catch(()=>({}));
const t=(ru,en)=>cfg.language==='en'?en:ru;
document.documentElement.lang=t('ru','en');
document.body.dataset.theme=cfg.theme||'system';
document.title=$('featurePageTitle').textContent=t('Возможности Aruni','Aruni features');
$('featurePageHint').textContent=t('Вы всегда можете посмотреть эти возможности ещё раз в настройках браузера.','You can revisit these features anytime in browser settings.');
$('featurePageSettings').textContent=t('Настройки → Возможности Aruni','Settings → Aruni features');
$('featurePageSettings').onclick=()=>openSection('features').catch(report);
// Wait for deferred classic scripts when a cached module executes first.
if(!window.aruniFeatureGallery)await new Promise(resolve=>window.addEventListener('DOMContentLoaded',resolve,{once:true}));
window.aruniFeatureGallery.render($('featurePageContent'),{t,openSection,report,settings:{adblock:cfg.adblock?.enabled}});
