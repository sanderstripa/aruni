(() => {
  document.documentElement.classList.add("aruni-runtime");
  // The native shell exposes aruniQuery for privileged requests.
  if (window.browserShell || typeof window.aruniQuery !== "function") return;

  const listeners = new Map();
  const emit = (name, value) => {
    for (const listener of listeners.get(name) || []) listener(value);
  };
  window.__aruniEmit = emit;

  const subscribe = (name, callback) => {
    if (!listeners.has(name)) listeners.set(name, new Set());
    listeners.get(name).add(callback);
    return () => listeners.get(name)?.delete(callback);
  };

  const invoke = (action, payload = null) => new Promise((resolve, reject) => {
    window.aruniQuery({
      request: JSON.stringify({ action, payload }),
      persistent: false,
      onSuccess: response => {
        if (!response) return resolve(null);
        try { resolve(JSON.parse(response)); }
        catch { resolve(response); }
      },
      onFailure: (_code, message) => reject(new Error(message || `Aruni action failed: ${action}`))
    });
  });

  // Independent surfaces may overlap during a transition. Closing one must
  // not shrink the OSR host while another still owns client-area content.
  const popovers = new Set();
  let overviewEpoch=0;
  window.browserShell = {
    showMenu: (items,x,y) => invoke("browser.menu.show",{items,x:Math.round(x),y:Math.round(y)}),
    translation: (action,payload) => invoke("browser.translate."+action,payload),
    translationCache: (operation,sha256) => invoke("browser.translate.cache."+operation,{sha256}),
    onTranslateRequest: callback => subscribe("translateRequest",callback),
    onQRRequest: callback => subscribe("qrRequest",callback),
    onVisionRequest: callback => subscribe("visionRequest",callback),
    loadVisionResource: name => invoke("browser.vision.resource",name),
    openHistory: (clear = false) => invoke("browser.history.open", clear),
    navigate: value => invoke("browser.navigate", value),
    home: () => invoke("browser.home"),
    back: () => invoke("browser.back"),
    settingsService: op => invoke("browser.settings.service",op),
    optimizeBackgroundTabs: () => invoke("browser.performance.optimize"),
    reload: () => invoke("browser.reload"),
    newTab: () => invoke("browser.newTab"),
    goHome: () => invoke("browser.home"),
    toggleTabAudio: id => invoke("browser.tab.audio",id),
    newIncognito: () => invoke("browser.newIncognito"),
    createProfile: name => invoke("browser.profile.create", name),
    switchProfile: id => invoke("browser.profile.switch", id),
    deleteProfile: id => invoke("browser.profile.delete", id),
    passwordSources: () => invoke("browser.import.sources"),
    passwordBrowsers: () => invoke("browser.import.browsers"),
    importPasswords: value => invoke("browser.import.passwords", value),
    adblockStatus: () => invoke("browser.adblock.status"),
    updateAdblockFilters: () => invoke("browser.adblock.update"),
    browserImport: (action, value) => invoke("browser.import." + action, value),
    getSiteRules: () => invoke("browser.sites.get"),
    setSiteRule: value => invoke("browser.sites.set", value),
    setContentBlocking: value => invoke("browser.sites.blocking", value),
    resetSiteRules: domain => invoke("browser.sites.reset", {domain}),
    checkUpdates: () => invoke("browser.update.check"),
    switchTab: id => invoke("browser.switchTab", id),
    closeTab: id => invoke("browser.closeTab", id),
    updateTabDropLayout: layout => invoke("browser.tabDrag.layout",layout),
    startWindowTabDrag: (id,layout) => invoke("browser.tabDrag.begin",{id,layout}),
    onTabDragMoved: callback => subscribe("tabDragMoved",callback),
    keepShellMotion: duration => invoke("browser.shell.motion",duration),
    reorderTab: (id,target) => invoke("browser.reorderTab",{id,target}),
    pinTab: id => invoke("browser.pinTab", id),
    setBookmarksSidebar: value => invoke("browser.bookmarks.sidebar", value),
    exportBookmarks: () => invoke("browser.bookmarks.export"),
    readingList: (kind, payload) => invoke("browser.readingList", {kind,...payload}),
    onReadingListChanged: callback => subscribe("readingListChanged", callback),
    manageBookmarks: () => invoke("browser.settings.openWindow", "bookmarks"),
    changeBookmark: async data => {
      const state=await invoke("browser.state.get");
      const profile=state.incognito?"__incognito__":state.activeProfileId;
      let rows=(await invoke("browser.bookmarks.get")).map(row=>({...row}));
      let id=data.id;
      const item=rows.find(row=>row.id===id);
      if(id&&!item)throw Error("Bookmark no longer exists");
      if(data.kind==="save"){
        id??=rows.reduce((max,row)=>Math.max(max,row.id),0)+1;
        const next={...item,id,title:data.title,parentId:data.parentId,
          type:data.folder?"folder":"url",order:item?.order??rows.length,
          createdAt:item?.createdAt??Date.now(),updatedAt:Date.now()};
        if(!data.folder)next.url=data.url;
        if(item)rows[rows.indexOf(item)]=next;else rows.push(next);
      }else if(data.kind==="remove"){
        const ids=new Set([id]);
        for(let pass=0;pass<65;pass++){
          const size=ids.size;
          for(const row of rows)if(ids.has(row.parentId))ids.add(row.id);
          if(ids.size===size)break;
        }
        rows=rows.filter(row=>!ids.has(row.id));
      }else if(data.kind==="move"){
        const siblings=rows.filter(row=>row.id!==id&&(row.parentId||0)===data.parentId).sort((a,b)=>a.order-b.order);
        const anchor=siblings.findIndex(row=>row.id===(data.beforeId||data.afterId));
        item.parentId=data.parentId;
        siblings.splice(anchor<0?siblings.length:anchor+Number(Boolean(data.afterId)),0,item);
        siblings.forEach((row,index)=>{row.order=index;});
      }else throw Error("Unknown bookmark action");
      return {id,rows:await invoke("browser.bookmarks.replace",{rows,profile})};
    },
    toggleSidebar: () => invoke("browser.toggleSidebar"),
    setRightPanel: width => invoke("browser.setRightPanel", width),
    setSuggestionsHeight: height => invoke("browser.setSuggestionsHeight", height),
    pageMenu: () => invoke("browser.pageMenu"),
    respondPermission: value => invoke("browser.permission.respond", value),
    getCurrentSite: () => invoke("browser.site.get"),
    siteAction: (action, value) => invoke("browser.site." + action, value),
    testFindShortcut: () => invoke("browser.test.findShortcut"),
    shareMenu: () => invoke("browser.shareMenu"),
    find: (value, forward = true) => invoke("browser.find", {text:value, forward}),
    suggestions: value => invoke("browser.suggestions", value),
    getDownloads: () => invoke("browser.downloads.get"),
    downloadAction: (id, operation) => invoke("browser.downloads.action", {id, operation}),
    setOverview: async value => {
      const epoch=++overviewEpoch;
      if(value)window.aruniNavigation?.cancelOverviewClose?.();
      else {
        await invoke("browser.shell.motion",300);
        if(epoch!==overviewEpoch)return;
        await window.aruniNavigation?.animateOverviewClose?.();
      }
      if(epoch!==overviewEpoch)return;
      try{return await invoke("browser.overview",value);}
      catch(error){if(epoch===overviewEpoch)window.aruniNavigation?.cancelOverviewClose?.();throw error;}
    },
    tabPreview: id => invoke("browser.tabPreview", id),
    onEditBookmark: callback => subscribe("editBookmark",callback),
    setPopover: (value, owner = 'default') => {
      if (value) popovers.add(owner); else popovers.delete(owner);
      return invoke("browser.popover", popovers.size > 0);
    },
    setBookmarksAuto: value => invoke("browser.bookmarks.auto", value),
    openTab: (url, background = false) => invoke("browser.openTab", {url, background}),
    replaceBookmarks: (rows, profile) => invoke("browser.bookmarks.replace", profile===undefined?rows:{rows,profile}),
    getBookmarks: () => invoke("browser.bookmarks.get"),
    addBookmark: () => invoke("browser.bookmarks.add"),
    removeBookmark: id => invoke("browser.bookmarks.remove", id),
    openBookmark: url => invoke("browser.bookmarks.open", url),
    getSettingsSite: tabId => invoke("browser.settings.siteSnapshot", {tabId}),
    clearSettingsSite: snapshot => invoke("browser.settings.clearSite", snapshot),
    openSettingsWindow: section => invoke("browser.settings.openWindow",section||null),
    getSettings: () => invoke("browser.settings.get"),
    setSettings: value => invoke("browser.settings.set", value),
    chooseDownloadFolder: () => invoke("browser.downloads.chooseFolder"),
    getPasswords: () => invoke("browser.passwords.get"),
    revealPassword: id => invoke("browser.passwords.reveal", id),
    addPassword: value => invoke("browser.passwords.add", value),
    removePassword: id => invoke("browser.passwords.remove", id),
    copyPassword: (id, field) => invoke("browser.passwords.copy", { id, field }),
    addGoogleAccount: () => invoke("browser.google.add"),
    manageGoogleAccounts: () => invoke("browser.google.manage"),
    minimize: () => invoke("window.minimize"),
    maximize: () => invoke("window.maximize"),
    setCaptionBounds: rect => invoke("window.captionBounds", rect),
    close: () => invoke("window.close"),
    dragStart: (clicks = 1) => invoke("window.beginDrag", clicks),
    toolbarMenu: () => invoke("window.toolbarMenu"),
    extensions: (op,payload) => invoke("browser.extensions."+op,payload),
    getState: () => invoke("browser.state.get"),
    onState: callback => subscribe("state", callback),
    onAdaptiveGeometry: callback => subscribe("adaptiveGeometry", callback),
    onSettings: callback => subscribe("settings", callback),
    onDownloads: callback => subscribe("downloads", callback),
    onFocusAddress: callback => subscribe("focusAddress", callback),
    onRequestFind: callback => subscribe("requestFind", callback),
    onOpenSettings: callback => subscribe("openSettings", callback),
    onOpenDownloads: callback => subscribe("openDownloads", callback),
    onOpenFavorites: callback => subscribe("openFavorites", callback),
    onOpenVpnSettings: callback => subscribe("openVpnSettings", callback)
  };

  window.vpn = {
    send: (action, payload = {}) => invoke("vpn.send", { action, payload }),
    resolve: host => invoke("vpn.resolve", host),
    settingsGet: () => invoke("vpn.settings.get"),
    settingsSet: value => invoke("vpn.settings.set", value),
    onState: callback => subscribe("vpnState", callback)
  };

})();
