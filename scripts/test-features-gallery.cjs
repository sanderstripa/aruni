// Dependency-free contract test. Native Windows navigation requires a built browser.
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const vm=require('node:vm');
const root=path.resolve(__dirname,'..');
class Element {
  constructor(tag){this.tagName=tag;this.children=[];this.attrs={};this.hidden=false;this.textContent='';this.className='';this.classList={add:name=>this.className+=' '+name};}
  append(...nodes){this.children.push(...nodes);}
  setAttribute(name,value){this.attrs[name]=String(value);}
}
const context={document:{createElement:tag=>new Element(tag)},window:{aruniSettingsIcons:{create:()=>new Element('svg')}},console};
vm.runInNewContext(fs.readFileSync(path.join(root,'ui/features-gallery.js'),'utf8'),context);
const gallery=context.window.aruniFeatureGallery;
const all=node=>[node,...node.children.flatMap(all)];
async function verify(){
  assert.equal(gallery.entries.length,15);
  assert.equal(new Set(gallery.entries.map(f=>f.id)).size,15);
  const routes=[],errors=[];let overview=0;
  const render=(english,standalone=false)=>{
    const node=new Element('main');
    gallery.render(node,{t:(ru,en)=>english?en:ru,openSection:(...args)=>routes.push(args),openOverview:standalone?undefined:()=>overview++,report:e=>errors.push(e),settings:{adblock:true}});
    return all(node);
  };
  const nodes=render(false),byId=id=>nodes.find(n=>n.id===id);
  assert.equal(nodes.filter(n=>n.tagName==='article').length,15);
  const vpn=all(byId('control-features-vpn')).find(n=>n.tagName==='button');
  await vpn.onclick();assert.deepEqual(routes.pop(),['vpn',undefined]);
  const cleanup=all(byId('control-features-cleanup')).find(n=>n.tagName==='button');
  await cleanup.onclick();assert.deepEqual(routes.pop(),['history','features-cleanup']);
  const qr=byId('feature-detail-qr'),toggle=nodes.find(n=>n.attrs['aria-controls']==='feature-detail-qr');
  assert.equal(qr.hidden,true);await toggle.onclick();assert.equal(qr.hidden,false);assert.equal(toggle.attrs['aria-expanded'],'true');await toggle.onclick();assert.equal(qr.hidden,true);
  const view=all(byId('control-features-overview')).find(n=>n.tagName==='button'&&n.textContent==='Открыть обзор');await view.onclick();assert.equal(overview,1);
  const en=render(true,true);assert.equal(en.filter(n=>n.tagName==='article').length,15);
  assert.ok(en.some(n=>n.textContent==='Reader mode'));assert.ok(!en.some(n=>n.textContent==='Open overview'));
  assert.ok(en.some(n=>n.textContent==='Manage extensions'));assert.deepEqual(errors,[]);
  for(const [file,pattern] of [
    ['ui/settings.html',/features-gallery\.js/],
    ['ui/settings.js',/window\.aruniFeatureGallery\.entries/],
    ['ui/onboarding.js',/finish\(false,true\)/],
    ['ui/features-page.js',/openSection\('features'\)/],
    ['chromium/prepare_source.py',/"features.html", "features-page.js"/],
    ['chromium/native/aruni_message_handler.cc',/chrome:\/\/new-tab-page\/aruni\/features.html/],
    ['chromium/native/aruni_home_handler.cc',/home\.features\.settings/],
    ['chromium/ui/settings-surface.js',/browser\.features\.consumeSettings/]
  ])assert.match(fs.readFileSync(path.join(root,file),'utf8'),pattern);
  console.log('PASS: 15 shared bilingual cards, settings routes, disclosure, overview and first-run integration contract');
}
verify().catch(e=>{console.error(e);process.exitCode=1;});
