// Shared by ordinary Settings and first-run; native helper validates on save.
(() => {
  'use strict';
  window.aruniParseVpnKey = (value, selectedProtocol) => {
    const link=value.trim();
    if(!link||link.length>16384)throw Error('Вставь ключ подключения');
    const tsudoku=/^(?:tsudoku|sudoku):\/\//.test(link);
    const protocol=selectedProtocol==='sudoku'?'tsudoku':(selectedProtocol||(tsudoku?'tsudoku':'vless'));
    let address='',region='';
    if(protocol==='vless') {
      if(!link.startsWith('vless://'))throw Error('Поддерживаются ссылки vless:// и tsudoku://');
      const url=new URL(link);
      if(!url.hostname||!url.username)throw Error('В ключе отсутствует сервер или идентификатор');
      address=url.hostname+(url.port?':'+url.port:'');
      region=decodeURIComponent(url.hash.slice(1))||url.searchParams.get('sni')||'Не указан';
    } else {
      if(!tsudoku)throw Error('Ожидается ссылка TSudoku 2.0');
      const url=new URL(link);
      if(!url.hostname||!url.port||!url.username||!url.password)throw Error('Нужен новый ключ TSudoku 2.0 и совместимый сервер');
      address=url.host;
      region=decodeURIComponent(url.hash.slice(1))||'Не указан';
    }
    return {protocol,link,address,region};
  };
})();
