'use strict';
// node export.js OUT_DIR: the example skin's PNGs, drawn as the approved mockups' CSS and SVG (bar.js), at 4 px a dp.
// Copy OUT_DIR's PNGs to Client/assets/Interface/skins/ejemplo.
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));
const out = process.argv[2];
const GOLD = '#d9b062', GOLD_HI = '#f0d38a', GOLD_LO = '#7d6636';

const svg = (w, h, inner) => `<svg width="${w}" height="${h}" viewBox="0 0 24 24" style="display:block" fill="none" stroke="#fff" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">${inner}</svg>`;
const box = (w, h, css, inner = '') => `<div style="box-sizing:border-box;width:${w}px;height:${h}px;position:relative;${css}">${inner}</div>`;
const abs = (l, t, w, h, css) => `<div style="box-sizing:border-box;position:absolute;left:${l}px;top:${t}px;width:${w}px;height:${h}px;${css}"></div>`;

const trough = (w, border = '#2d2e33', radius = 2.5) => (h) => box(w, h, `border-radius:${radius}px;background:#060708;border:1px solid ${border};box-shadow:inset 0 1.5px 2.5px rgba(0,0,0,.9)`);
const fill = (a, b, c, h) => box(4, h, `background:linear-gradient(180deg,${c} 0%,${b} 35%,${a} 100%)`, abs(0, 1, 4, 2.5, 'background:rgba(255,255,255,.28)'));
const ticks = (w, h, parts, color) => {
  let lines = '';
  for (let i = 1; i <= parts; i++) lines += abs((w * i) / parts - 1, 0, 1, h, `background:${color}`);
  return box(w, h, '', lines);
};
// The glow lies in a margin around the piece.
const glow = (w, h, m, css) => box(w + 2 * m, h + 2 * m, '', abs(m, m, w, h, css));
const disc = 'border-radius:50%;background:radial-gradient(circle at 50% 30%,#25262b,#0d0e10 75%);';
const button = 'border-radius:3px;background:linear-gradient(180deg,#1f2024,#101114);';

const separators = [205, 301, 341, 469, 578]
  .map((x) => abs(x, 6, 1, 38, `background:linear-gradient(180deg,transparent,${GOLD_LO},transparent);opacity:.55`)).join('');

const pieces = {
  panel: [640, 48, box(640, 48, `background:linear-gradient(180deg,#1b1c20 0%,#121316 38%,#0c0d0f 100%);border-top:1px solid ${GOLD_LO}`,
    abs(0, 0, 640, 1, `background:linear-gradient(90deg,transparent 0,${GOLD} 8%,transparent 22%,transparent 78%,${GOLD} 92%,transparent 100%);opacity:.9`)
    + separators.replace(/top:6px/g, 'top:5px'))],
  hueco: [192, 12, trough(192)(12)],
  'hueco-ag': [120, 12, trough(120)(12)],
  'hueco-xp': [556, 5, trough(556, '#3a2f17', 2)(5)],
  marco: [196, 16, glow(192, 12, 2, `border-radius:2.5px;border:1px solid ${GOLD_HI};box-shadow:0 0 0 1px rgba(240,211,138,.35)`)],
  'marco-ag': [124, 16, glow(120, 12, 2, `border-radius:2.5px;border:1px solid ${GOLD_HI};box-shadow:0 0 0 1px rgba(240,211,138,.35)`)],
  'relleno-vida': [4, 10, fill('#7d1511', '#d4463a', '#ff8a74', 10)],
  'relleno-mana': [4, 10, fill('#163f8f', '#3f82e6', '#9cc4ff', 10)],
  'relleno-ag': [4, 10, fill('#4a2d8f', '#8a60d8', '#c8aaff', 10)],
  'relleno-veneno': [4, 10, fill('#1c5e26', '#3f9e48', '#93e08c', 10)],
  'relleno-xp': [4, 3, box(4, 3, `background:linear-gradient(180deg,${GOLD_HI},${GOLD} 55%,#a47f35)`)],
  marcas: [190, 10, ticks(190, 10, 10, 'rgba(0,0,0,.38)')],
  'marcas-ag': [118, 10, ticks(118, 10, 10, 'rgba(0,0,0,.38)')],
  'marcas-xp': [554, 3, ticks(554, 3, 20, 'rgba(0,0,0,.45)')],
  casillero: [20, 20, box(20, 20, `border-radius:3px;background:radial-gradient(circle at 50% 35%,#1d1e22,#0a0b0d);border:1px solid ${GOLD_LO};box-shadow:inset 0 0 4px rgba(0,0,0,.9)`)],
  plinto: [32, 36, box(32, 36, `border-radius:3px 3px 0 0;background:linear-gradient(180deg,#17181c,#0c0d0f);border:1px solid ${GOLD_LO};border-bottom:none;box-shadow:inset 0 0 5px rgba(0,0,0,.9)`)],
  celda: [26, 34, box(26, 34, 'border-radius:3px;background:rgba(12,13,15,.88);border:.75px solid #4a3f24')],
  'celda-elegida': [32, 40, glow(26, 34, 3, `border-radius:3px;background:rgba(12,13,15,.88);border:1px solid ${GOLD_HI};box-shadow:0 0 3px rgba(240,211,138,.6)`)],
  disco: [22, 22, box(22, 22, `${disc}border:1px solid #4a3f24`)],
  'disco-abierto': [32, 32, glow(22, 22, 5, `border-radius:50%;border:1.5px solid ${GOLD_HI};box-shadow:0 0 5px rgba(240,211,138,.55),inset 0 0 4px rgba(217,176,98,.3)`)],
  grupo: [13, 13, svg(13, 13, '<circle cx="8.5" cy="8" r="3"/><circle cx="16.5" cy="9" r="2.6"/><path d="M3 20c0-4 2.5-6 5.5-6s5.5 2 5.5 6M14 14.5c.8-.3 1.6-.5 2.5-.5 2.6 0 4.5 1.8 4.5 5.5"/>')],
  personaje: [13, 13, svg(13, 13, '<path d="M5.5 14V10a6.5 6.5 0 0 1 13 0v4l-2 6h-9z"/><path d="M8.5 11.5h7M12 3.5v3.5"/>')],
  inventario: [13, 13, svg(13, 13, '<path d="M7 9V7a5 5 0 0 1 10 0v2"/><rect x="4.5" y="9" width="15" height="11" rx="3"/><path d="M4.5 14h15M12 12.5v3"/>')],
  comandos: [13, 13, svg(13, 13, '<path d="M4 5h16v11H11l-4.5 4v-4H4z"/><path d="M13.5 8l-3 5.5"/>')],
  posicion: [7, 7, svg(7, 7, '<circle cx="12" cy="12" r="6"/><path d="M12 2v5M12 17v5M2 12h5M17 12h5"/>').replace('stroke="#fff"', `stroke="${GOLD}"`).replace('stroke-width="1.5"', 'stroke-width="2.6"')],
  // Empty: the game draws its envelope here when there is a letter.
  carta: [15, 9, box(15, 9, 'border-radius:2px;background:#08090a;border:.75px solid #3a3b41')],
  boton: [52, 18, box(52, 18, `${button}border:1px solid #4a3f24`)],
  'boton-abierto': [62, 28, glow(52, 18, 5, `${button}border:1px solid ${GOLD_HI};box-shadow:0 0 5px rgba(240,211,138,.45)`)],
  cuenta: [14, 9, box(14, 9, `border-radius:4.5px;background:#0b0a07;border:.75px solid ${GOLD}`)],
  fase: [11, 8, box(11, 8, `border-radius:4px;background:#1a150a;border:.75px solid ${GOLD}`)],
  punta: [8, 5, `<svg width="8" height="5" viewBox="0 0 8 5" style="display:block"><path d="M0 0H8L4 4.2z" fill="rgb(11,12,14)"/><path d="M.3 0L4 4L7.7 0" fill="none" stroke="${GOLD}" stroke-width=".75"/></svg>`],
};

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ deviceScaleFactor: 4, viewport: { width: 700, height: 100 } });
  for (const [name, [w, h, html]] of Object.entries(pieces)) {
    await page.setContent(`<!doctype html><body style="margin:0">${html}</body>`);
    await page.screenshot({ path: `${out}/${name}.png`, omitBackground: true, clip: { x: 0, y: 0, width: w, height: h } });
  }
  await browser.close();
})();
