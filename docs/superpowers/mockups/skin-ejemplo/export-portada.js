'use strict';
// node export-portada.js OUT_DIR: the pieces of the servers' list (servidores.rml), at 2.5 px a dp, as the front end's
// sheet reads them. Copy them to Client/assets/Interface/skins/ejemplo. The buttons are export.js's.
const fs = require('fs');
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));
const out = process.argv[2];
const SCALE = 2.5;

const box = (w, h, css) => [w, h, `<div style="box-sizing:border-box;width:${w}px;height:${h}px;${css}"></div>`];
const tab = (colors) => box(150, 40, `background:linear-gradient(90deg,rgba(255,255,255,.09),rgba(255,255,255,.03)) 0 100%/100% .8px no-repeat,linear-gradient(90deg,${colors})`);

const pieces = {
  // The load: the original's green, amber and red in one smooth line, with a light on its upper half. The document cuts it.
  'servidor-carga': box(292, 5, 'border-radius:2.5px;background:linear-gradient(180deg,rgba(255,255,255,.42),rgba(255,255,255,.05) 45%,rgba(0,0,0,.28)),linear-gradient(90deg,#2fbf71 0%,#7ccf5a 26%,#f0c23f 52%,#f0893a 74%,#e23b33 100%)'),
  // A group's tab: a hairline under it, a light under the mouse and gold when it is the chosen one.
  pestana: tab('rgba(255,255,255,0),rgba(255,255,255,0)'),
  'pestana-encima': tab('rgba(255,255,255,.09),rgba(255,255,255,.02)'),
  'pestana-elegida': tab('rgba(217,176,98,.34),rgba(217,176,98,.08)'),
  // The foot's line, which goes out at both ends and takes its color from the sheet.
  'raya-centro': box(160, 1.6, 'background:linear-gradient(90deg,rgba(255,255,255,0),#fff 30%,#fff 70%,rgba(255,255,255,0))'),
};

(async () => {
  fs.mkdirSync(out, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage();
  for (const [name, [w, h, html]] of Object.entries(pieces)) {
    await page.setViewportSize({ width: Math.ceil(w * SCALE), height: Math.ceil(h * SCALE) });
    await page.setContent(`<!doctype html><body style="margin:0"><div style="zoom:${SCALE}">${html}</div></body>`);
    await page.screenshot({ path: `${out}/${name}.png`, omitBackground: true });
  }
  await browser.close();
})();
