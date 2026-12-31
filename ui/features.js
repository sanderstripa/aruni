'use strict';

const options = new URLSearchParams(location.search);
const english = options.get('language') === 'en';
const theme = options.get('theme');
document.documentElement.lang = english ? 'en' : 'ru';
if (theme === 'light' || theme === 'dark') document.documentElement.dataset.theme = theme;
document.title = english ? 'Aruni features' : 'Возможности Aruni';
document.querySelector('#title').textContent = document.title;

const features = english ? [
  ['VPN and routing', 'Use VLESS with Xray or TSudoku 2.0. Add sites under VPN settings to connect to them directly.'],
  ['Keyboard and toolbar', 'Press Ctrl+H for history and Ctrl+Shift+Delete to clear browsing data. Right-click a free part of the toolbar for browser commands and drag it to move the window.'],
  ['Cookies and site data', 'Aruni rejects optional cookies on supported banners. Manage this preference and site exceptions in Privacy and security.'],
  ['QR codes', 'Create QR codes from pages, links and selections or scan an image from its context menu. Copy or save generated codes as PNG.'],
  ['Automatic cleanup', 'Choose what to clear on a schedule or when the browser closes. Keep data from specific domains or start cleanup manually in History settings.'],
  ['Text recognition', 'Recognize Russian and English text locally from an image or a selected region of the visible page. Edit or copy the result.'],
  ['Image preview', 'Hover over a picture and hold Alt to enlarge it. Release Alt to close the preview.'],
  ['Reading and translation', 'Open Reading mode for a simplified article view or translate supported languages on your device.'],
] : [
  ['VPN и маршрутизация', 'Подключайтесь через VLESS с Xray или через TSudoku 2.0. В настройках VPN можно указать сайты, которые будут открываться напрямую.'],
  ['Горячие клавиши и панель', 'Ctrl+H открывает историю, Ctrl+Shift+Delete открывает очистку данных. Нажмите правой кнопкой на свободной части панели для доступа к командам или перетащите её, чтобы переместить окно.'],
  ['Cookies и данные сайтов', 'Aruni отклоняет необязательные cookies в поддерживаемых баннерах. Управление и исключения для сайтов доступны в разделе «Конфиденциальность и защита».'],
  ['QR-коды', 'Создавайте QR-коды из страниц, ссылок и выделенного текста или распознавайте коды через меню изображения. Готовый код можно скопировать или сохранить в PNG.'],
  ['Автоматическая очистка', 'В разделе «История» выберите данные для очистки по расписанию или при закрытии браузера. Там же можно указать исключения и запустить очистку вручную.'],
  ['Распознавание текста', 'Aruni распознаёт русский и английский текст на изображениях и в выбранной области видимой страницы. Результат можно отредактировать и скопировать.'],
  ['Предпросмотр изображений', 'Наведите курсор на изображение и удерживайте Alt для увеличения. Отпустите Alt, чтобы закрыть предпросмотр.'],
  ['Чтение и перевод', 'Откройте режим чтения для упрощённого просмотра статьи или переведите текст на устройстве для поддерживаемых языков.'],
];
const list = document.querySelector('#features');
for (const [title, description] of features) {
  const section = document.createElement('section');
  const heading = document.createElement('h2');
  const text = document.createElement('p');
  heading.textContent = title;
  text.textContent = description;
  section.append(heading,text);
  list.append(section);
}
