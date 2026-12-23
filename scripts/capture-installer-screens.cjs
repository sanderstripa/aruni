const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const { chromium } = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

const core = path.resolve(process.env.INSTALLER_CORE || path.join(__dirname, '../.connect-installer-source/installer-core'));
const out = path.resolve(process.env.INSTALLER_REVIEW_DIR || path.join(__dirname, '../.tmp/installer-review'));
fs.mkdirSync(out, { recursive: true });

const config = {
  ...JSON.parse(fs.readFileSync(path.join(core, 'products/aruni.json'), 'utf8')),
  path: 'C:\\Users\\me\\AppData\\Local\\Programs\\Aruni',
};

const server = http.createServer((req, res) => {
  const parts = req.url.split('/').filter(Boolean);
  const uninstall = parts[0] === 'uninstall';
  const name = uninstall ? parts.slice(1).join('/') : parts.join('/');
  if (!name) {
    res.setHeader('Content-Type', 'text/html;charset=utf-8');
    let html = fs.readFileSync(path.join(core, 'core/web/index.html'), 'utf8')
      .replaceAll('__TOKEN__', 'review')
      .replaceAll('__MODE__', String(uninstall))
      .replaceAll('__CONFIG__', JSON.stringify(config));
    if (config.stylesheet) html = html.replace('</head>', `<link rel="stylesheet" href="${config.stylesheet}"></head>`);
    return res.end(html);
  }
  let file = path.join(core, 'core/web', name);
  if (name === 'assets/mobius.png') file = path.join(core, 'adapters/aruni/ribbon.png');
  if (name === 'wails/runtime.js') {
    res.setHeader('Content-Type', 'text/javascript');
    return res.end('');
  }
  if (!fs.existsSync(file)) {
    res.writeHead(404).end();
    return;
  }
  res.setHeader('Content-Type', name.endsWith('.js') ? 'text/javascript' : name.endsWith('.css') ? 'text/css' : name.endsWith('.png') ? 'image/png' : name.endsWith('.ttf') ? 'font/ttf' : 'application/octet-stream');
  res.end(fs.readFileSync(file));
});

(async () => {
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = server.address().port;
  const launch = { headless: true };
  if (process.env.CHROME_PATH) launch.executablePath = process.env.CHROME_PATH;
  const browser = await chromium.launch(launch);
  const screens = [];
  try {
    for (const theme of ['light', 'dark']) {
      const context = await browser.newContext({ viewport: { width: 840, height: 540 }, deviceScaleFactor: 1, colorScheme: theme });
      const page = await context.newPage();
      await page.route('**/api/**', (route) => route.fulfill({ status: 200, json: { ok: true, progress: 50 } }));
      await page.goto(`http://127.0.0.1:${port}/`);
      await page.evaluate(() => document.fonts.ready);
      await page.emulateMedia({ colorScheme: theme });
      await page.waitForFunction((value) => document.documentElement.dataset.theme === value, theme);

      const capture = async (name) => {
        const file = path.join(out, `aruni-${name}-${theme}.png`);
        await page.screenshot({ path: file });
        screens.push(path.basename(file));
      };

      await page.locator('#languageStep').waitFor({ state: 'visible' });
      await capture('language');
      await page.locator('#next').click();
      await page.locator('#settings').waitFor({ state: 'visible' });
      await capture('options');
      await page.evaluate((theme) => {
        light = theme === 'light';
        lang = 'ru';
        stage = 'installing';
        busy = true;
        installed = false;
        window.progressStage = 'copy';
        document.getElementById('progress').value = 50;
        render();
      }, theme);
      await capture('progress');
      await page.evaluate((theme) => {
        light = theme === 'light';
        lang = 'ru';
        stage = 'finish';
        busy = false;
        installed = true;
        render();
      }, theme);
      await capture('done');
      await context.close();

      const removal = await browser.newContext({ viewport: { width: 840, height: 540 }, deviceScaleFactor: 1, colorScheme: theme });
      const removalPage = await removal.newPage();
      await removalPage.route('**/api/**', (route) => route.fulfill({ status: 200, json: { ok: true, progress: 50 } }));
      await removalPage.goto(`http://127.0.0.1:${port}/uninstall`);
      await removalPage.evaluate(() => document.fonts.ready);
      await removalPage.emulateMedia({ colorScheme: theme });
      await removalPage.waitForFunction((value) => document.documentElement.dataset.theme === value, theme);
      const uninstallFile = path.join(out, `aruni-uninstall-${theme}.png`);
      await removalPage.screenshot({ path: uninstallFile });
      screens.push(path.basename(uninstallFile));
      await removal.close();
    }
    fs.writeFileSync(path.join(out, 'aruni-screens.json'), JSON.stringify({ screens, source: core }, null, 2));
    console.log(JSON.stringify({ screenshots: screens.length, screens }));
  } finally {
    await browser.close();
    server.close();
  }
})().catch((error) => {
  console.error(error);
  server.close();
  process.exitCode = 1;
});
