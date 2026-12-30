'use strict';
// node export-portada.js OUT_DIR: the pieces of the servers' list (servidores.rml), at 2.5 px a dp, as the front end's
// sheet reads them. Copy them to Client/assets/Interface/skins/ejemplo. The buttons are export.js's.
const fs = require('fs');
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));
const out = process.argv[2];
const SCALE = 2.5;
const GOLD_HI = '#f0d38a';

const box = (w, h, css) => [w, h, `<div style="box-sizing:border-box;width:${w}px;height:${h}px;${css}"></div>`];

const pieces = {
  // The load: the original's green, amber and red in one smooth line, with a light on its upper half. The document cuts it.
  'servidor-carga': box(292, 5, 'border-radius:2.5px;background:linear-gradient(180deg,rgba(255,255,255,.42),rgba(255,255,255,.05) 45%,rgba(0,0,0,.28)),linear-gradient(90deg,#2fbf71 0%,#7ccf5a 26%,#f0c23f 52%,#f0893a 74%,#e23b33 100%)'),
  // The chosen group, for a ninepatch with corners of 4 dp, and the mark on its bracket.
  'grupo-elegido': box(52, 18, `border-radius:3px;background:linear-gradient(180deg,#4a3b1c,#241d10);border:1px solid ${GOLD_HI}`),
  'grupo-marca': [12, 12, `<svg width="12" height="12" viewBox="0 0 12 12" style="display:block"><path d="M6 1.6 10.4 6 6 10.4 1.6 6Z" fill="#17130a" stroke="${GOLD_HI}" stroke-width="1.1"/><path d="M6 4 8 6 6 8 4 6Z" fill="${GOLD_HI}"/></svg>`],
  // The description's ground and its lines, which go out at both ends; the line takes its color from the sheet.
  'descripcion-fondo': box(280, 8, 'background:linear-gradient(90deg,rgba(11,12,15,0),rgba(11,12,15,.82) 22%,rgba(11,12,15,.82) 78%,rgba(11,12,15,0))'),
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
