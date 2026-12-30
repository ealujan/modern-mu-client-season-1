'use strict';
// node export-barra.js OUT_DIR: the PNGs of the example skin's bar, at 4 px a dp. Copy them to
// Client/assets/Interface/skins/ejemplo. Their places are in barra.rcss.
// The pages are drawn with CSS zoom and not with a device scale: with a scale, Chromium rounds the half dp of the lines.
const fs = require('fs');
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));
const out = process.argv[2];
const SCALE = 4;
const GOLD_HI = '#f0d38a', GOLD_LO = '#7d6636';

const svg = (w, h, inner) => [w, h, `<svg style="display:block;overflow:visible" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}">${inner}</svg>`];
const box = (w, h, css, inner = '') => [w, h, `<div style="box-sizing:border-box;position:relative;width:${w}px;height:${h}px;${css}">${inner}</div>`];

// The gauges' lines, for a ninepatch with corners of 1.75 dp. A fill is its 14 rows of pixels, from the dark top edge down:
// the painted glass the approved picture had.
const FILLS = {
  vida: '400708 53090b 7b1111 bd342d f56854 fc5143 e42424 d41b1e c4161b b51216 a70c13 9e0c12 a20c12 88090f',
  veneno: '082c0f 0c3b13 155c1e 48a045 93e47c 6fda66 2eb03b 239d34 1c8d2f 167f2b 107025 0d6923 0f6d24 0a5a1e',
  mana: '091d50 112d76 2754b2 69a1ec 65a5ff 2d6efc 205ceb 1c51dc 1948ce 123cc0 1036b2 1038b9 0d31a6 0c268c',
  ag: '381663 582795 925ad5 cb99ff b97aff 9042ef 8237de 762fd1 6c28c4 6020b7 581daa 5b1eaf 551ba2 411481',
};
const fill = (rows) => {
  const stops = rows.split(' ').map((color, i) => `#${color} ${i / SCALE}px ${(i + 1) / SCALE}px`).join(',');
  return box(12, 3.5, `border-radius:1.75px;background:linear-gradient(180deg,${stops})`);
};

// The lines' effects: what was just lost, the shine of a recovery with the light of its tip, the slow gleam of poison and
// the heartbeat of a low life (the line lit and, around it, a halo with 6 dp of margin).
const LINE = 'border-radius:1.75px';
const LOST = { vida: '#ffcfc2', veneno: '#d4f5cc', mana: '#cfe1ff', ag: '#e6d4ff' };
const TIP = { vida: '255,150,120', veneno: '150,240,130', mana: '140,190,255', ag: '205,160,255' };
const shine = (w, color) => box(w, 3.5, `background:linear-gradient(90deg,rgba(${color},0),rgb(${color}) 78%,rgba(${color},0))`);
const effects = {
  ...Object.fromEntries(Object.entries(LOST).map(([name, color]) => [`linea-rastro-${name}`, box(12, 3.5, `${LINE};background:${color}`)])),
  ...Object.fromEntries(Object.entries(TIP).map(([name, color]) => [`linea-punta-${name}`,
    box(18, 10, `background:radial-gradient(ellipse 50% 50% at 50% 50%,rgba(255,250,235,.95),rgba(${color},.55) 35%,rgba(${color},0))`)])),
  'linea-brillo': shine(46, '255,250,235'),
  'linea-reflejo': shine(38, '214,255,196'),
  'linea-latido': box(12, 3.5, `${LINE};background:#ff9a80`),
  'linea-halo': box(24, 15.5, '', `<div style="position:absolute;left:6px;top:6px;width:12px;height:3.5px;${LINE};box-shadow:0 0 5px 1px rgb(255,70,45)"></div>`),
};

// Choosing a skill: the one frame that slides over the list, the flash of the cell that was clicked, the shadow at both
// sides of the icon's window while it runs like a belt, the two lights that go down the plate's frame (16 pictures, 8 a
// row) and the pulse that the frame ends with.
const FRAME = 'position:absolute;box-sizing:border-box';
const LIGHT = 17, HALF_FRAME = 51.4, LIGHTS = 16, LIGHTS_ROW = 8, LIGHT_CELL = { w: 34, h: 42 };
const HALVES = [-1, 1].map((side) => `M17 4.9H${17 + side * 10.1}A2 2 0 0 ${side < 0 ? 0 : 1} ${17 + side * 12.1} 6.9V35.1A2 2 0 0 ${side < 0 ? 0 : 1} ${17 + side * 10.1} 37.1H17`);
const lights = (i) => {
  const t = (i + 0.5) / LIGHTS;
  const eased = t < 0.5 ? 2 * t * t : 1 - (2 - 2 * t) ** 2 / 2;
  const offset = LIGHT - eased * (HALF_FRAME + LIGHT);
  const half = (d, width, color, blur) => `<path d="${d}" fill="none" stroke="${color}" stroke-width="${width}" stroke-linecap="round" stroke-dasharray="${LIGHT} 200" stroke-dashoffset="${offset}" style="filter:blur(${blur}px)"/>`;
  const { w, h } = LIGHT_CELL;
  return `<svg style="position:absolute;left:${(i % LIGHTS_ROW) * w}px;top:${Math.floor(i / LIGHTS_ROW) * h}px;overflow:hidden;opacity:${Math.min(1, (1 - t) * 6)}" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}">${HALVES.map((d) => half(d, 3.4, '#ffd77a', 1.6) + half(d, 1.3, '#fffaf0', 0)).join('')}</svg>`;
};
const choosing = {
  'lista-marco': box(40, 46, '', `<div style="${FRAME};left:6.9px;top:5.9px;width:26.2px;height:34.2px;border-radius:2.4px;border:1.1px solid ${GOLD_HI};box-shadow:0 0 5px .8px rgba(240,211,138,.55)"></div>`),
  'lista-destello': box(48, 56, '', `<div style="${FRAME};left:11.4px;top:11.4px;width:25.2px;height:33.2px;border-radius:2px;box-shadow:0 0 8px 2px rgba(255,226,150,.8)"></div>`),
  'cinta-sombra': box(20, 28, 'box-shadow:inset 5px 0 5px -2px rgba(0,0,0,.85),inset -5px 0 5px -2px rgba(0,0,0,.85)'),
  'cinta-luces': box(LIGHT_CELL.w * LIGHTS_ROW, LIGHT_CELL.h * LIGHTS / LIGHTS_ROW, '', Array.from({ length: LIGHTS }, (_, i) => lights(i)).join('')),
  'cinta-pulso': box(48, 56, '', `<div style="${FRAME};left:11.4px;top:11.4px;width:25.2px;height:33.2px;border-radius:2px;box-shadow:0 0 7px 1.5px rgba(255,215,122,.6),inset 0 0 5px rgba(255,226,150,.45)"></div>`),
};

// The experience's ring: ten parts of 30 degrees, 3 of air at each side, on a square of 42 with its centre at 21.
const CENTRE = 21, RADIUS = 17.5, PART = 36, AIR = 3;
const at = (degrees) => [CENTRE + RADIUS * Math.cos(degrees * Math.PI / 180), CENTRE + RADIUS * Math.sin(degrees * Math.PI / 180)];
const arc = (from, to, stroke, width, more = '') => {
  const [a, b] = [at(from), at(to)];
  return `<path d="M${a[0]} ${a[1]}A${RADIUS} ${RADIUS} 0 0 1 ${b[0]} ${b[1]}" fill="none" stroke="${stroke}" stroke-width="${width}" ${more}/>`;
};
const part = (i, stroke, width) => arc(-90 + AIR + i * PART, -90 - AIR + (i + 1) * PART, stroke, width);
const parts = (stroke) => Array.from({ length: 10 }, (_, i) => part(i, stroke, 2.6)).join('');
const TAIL = 44, STEP = 2.7;
const tail = Array.from({ length: TAIL }, (_, i) => arc(-90 - i * STEP - 3.1, -90 - i * STEP, '#fff3cf', 3.2 - i * 0.018, `opacity="${0.95 * (1 - i / TAIL) ** 1.7}"`)).join('');
const glow = '<defs><radialGradient id="glow"><stop offset="0" stop-color="#ffe9ae" stop-opacity=".85"/><stop offset="1" stop-color="#ffd77a" stop-opacity="0"/></radialGradient></defs>';

// The menu's icons: filled shapes of 24 x 24 in one gold, whose cuts are holes.
const GOLD_FADE = `<linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe9b0"/><stop offset=".5" stop-color="#e2b862"/><stop offset="1" stop-color="#a9782f"/></linearGradient>`;
const cut = (full, cut) => `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs>${GOLD_FADE}<mask id="m"><rect width="24" height="24" fill="#000"/><g fill="#fff" stroke="none">${full}</g><g fill="#000" stroke="#000" stroke-width="0">${cut}</g></mask></defs><rect width="24" height="24" fill="url(#g)" mask="url(#m)"/></svg>`;
const icons = {
  grupo: `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs>${GOLD_FADE}<mask id="m"><rect width="24" height="24" fill="#000"/><g fill="#fff"><circle cx="16.3" cy="8.2" r="3.3"/><path d="M10 20v-1.2c0-3.6 2.7-5.8 6.3-5.8s6.2 2.2 6.2 5.8V20z"/></g><g fill="#000"><circle cx="9" cy="7.6" r="5.2"/><path d="M-.2 22v-3c0-5 4-7.9 9.2-7.9s9.2 2.9 9.2 7.9v3z"/></g><g fill="#fff"><circle cx="9" cy="7.6" r="3.9"/><path d="M1.2 20.5v-1.6c0-4.2 3.4-6.5 7.8-6.5s7.8 2.3 7.8 6.5v1.6z"/></g></mask></defs><rect width="24" height="24" fill="url(#g)" mask="url(#m)"/></svg>`,
  personaje: cut('<path d="M12 1.8c-5 0-8 3.6-8 8.6v6.2c0 .7.3 1.3.9 1.7L12 22.6l7.100-4.300c.6-.4.9-1 .9-1.700v-6.200c0-5-3-8.600-8-8.600z"/>', '<path d="M6.300 10.200c1.900.7 3.800 1 5.700 1s3.800-.3 5.700-1v2.700c-1.400.6-2.900.9-4.300 1v8.700h-2.800v-8.700c-1.400-.1-2.900-.4-4.300-1z"/>'),
  inventario: cut('<path d="M8.300 5.600V5c0-2 1.600-3.400 3.700-3.400S15.700 3 15.700 5v.6h-1.900V5c0-.9-.7-1.600-1.800-1.600S10.200 4.100 10.200 5v.6z"/><path d="M8 5.200h8c2.600 0 4.500 2 4.500 4.600v9.700c0 1.500-1.100 2.600-2.600 2.600H6.100c-1.500 0-2.600-1.100-2.600-2.600V9.800C3.500 7.200 5.400 5.200 8 5.200z"/>', '<path d="M3 12.300h6.900v1.500H3zM14.100 12.300H21v1.500h-6.900z"/><path d="M9.900 11h4.200v4.700H9.900z"/>') .replace('</g></mask>', '</g><rect x="11" y="12.1" width="2" height="2.500" rx=".5" fill="#fff"/></mask>'),
  comandos: cut('<path d="M5.200 3h13.600C20.900 3 22.500 4.600 22.500 6.700v7.600c0 2.100-1.600 3.700-3.700 3.700H12l-4.700 4.100c-.6.5-1.400.1-1.400-.7V18h-.7c-2.100 0-3.700-1.600-3.700-3.700V6.700C1.500 4.600 3.100 3 5.200 3z"/>', '<circle cx="7.300" cy="10.500" r="1.550"/><circle cx="12" cy="10.500" r="1.550"/><circle cx="16.700" cy="10.500" r="1.550"/>'),
  amigos: `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe9b0"/><stop offset=".5" stop-color="#e2b862"/><stop offset="1" stop-color="#a9782f"/></linearGradient></defs><g fill="url(#g)"><path d="M3 4.500h18c.9 0 1.500.7 1.500 1.500L12 13.800L1.500 6c0-.8.600-1.500 1.500-1.500zM1.500 8.300L12 16l10.500-7.700v9.700c0 .9-.7 1.500-1.500 1.500H3c-.8 0-1.500-.6-1.500-1.500z"/></g></svg>`,
  clan: `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe9b0"/><stop offset=".5" stop-color="#e2b862"/><stop offset="1" stop-color="#a9782f"/></linearGradient><mask id="m"><path d="M12 1.500l8.800 3.200v7c0 5.300-3.700 9.100-8.800 10.800c-5.100-1.700-8.800-5.500-8.800-10.800v-7z" fill="#fff"/><path d="M12.700 5v13.800c3.200-1.500 5.200-4 5.200-7.300V6.800z" fill="#000"/></mask></defs><rect width="24" height="24" fill="url(#g)" mask="url(#m)"/></svg>`,
};
const icon = (picture) => [12, 12, picture.replace('<svg ', '<svg style="display:block" width="12" height="12" ')];
// Hovered or open: every colour of the gold, three quarters of the way to a lighter one.
const LIT = [255, 240, 184], LIT_MIX = 0.75;
const lit = (picture) => icon(picture.replace(/stop-color="#(..)(..)(..)"/g, (_, ...parts) => {
  const mixed = parts.slice(0, 3).map((hex, i) => { const from = parseInt(hex, 16); return (from + (LIT[i] - from) * LIT_MIX).toFixed(2); });
  return `stop-color="rgb(${mixed.join(',')})"`;
}));

const separator = (x) => `<div style="position:absolute;left:${x}px;top:7px;width:1px;height:35px;background:linear-gradient(180deg,transparent,${GOLD_LO},transparent);opacity:.55"></div>`;
const pieces = {
  panel: box(640, 48, 'background:linear-gradient(180deg,#a5833f 0,#a5833f 1px,#17181c 1px,#121316 38%,#0a0b0c 100%)', separator(257) + separator(410)),
  'linea-canal': box(12, 3.5, 'border-radius:1.75px;background:#26272c;box-shadow:inset 0 .6px .8px rgba(0,0,0,.8)'),
  ...Object.fromEntries(Object.entries(FILLS).map(([name, rows]) => [`linea-${name}`, fill(rows)])),
  ...effects,
  ...choosing,
  'circulo-fondo': svg(42, 42, `<circle cx="21" cy="21" r="20.1" fill="#0b0c0e"/>${parts('#303138')}`),
  'circulo-oro': svg(42, 42, parts('#e3bd6e')),
  // A new level's: one part lit, the ring joined, the light that goes round, the ring that opens, the glow of the middle
  // and the light that leaves along the panel's edge.
  'circulo-tramo': svg(42, 42, part(0, '#fff3cf', 3)),
  'circulo-unido': svg(42, 42, `<circle cx="21" cy="21" r="${RADIUS}" fill="none" stroke="#f0cf86" stroke-width="2.6"/>`),
  'circulo-luz': svg(42, 42, `${glow}${tail}<circle cx="21" cy="3.5" r="5" fill="url(#glow)"/><circle cx="21" cy="3.5" r="1.7" fill="#fffaf0"/>`),
  'circulo-aro': svg(42, 42, '<circle cx="21" cy="21" r="18.8" fill="none" stroke="#f6dc98" stroke-width=".9"/>'),
  'circulo-centro': svg(42, 42, '<defs><radialGradient id="centre"><stop offset="0" stop-color="#f0cf86" stop-opacity=".75"/><stop offset="1" stop-color="#f0cf86" stop-opacity="0"/></radialGradient></defs><circle cx="21" cy="21" r="15.5" fill="url(#centre)"/>'),
  'borde-luz': svg(84, 6, `${glow}<defs><linearGradient id="tail"><stop offset="0" stop-color="#ffe9ae" stop-opacity="0"/><stop offset="1" stop-color="#fff3cf"/></linearGradient></defs><rect x="3" y="2.3" width="70" height="1.4" fill="url(#tail)"/><ellipse cx="73" cy="3" rx="10" ry="3" fill="url(#glow)"/><ellipse cx="73" cy="3" rx="2.6" ry=".9" fill="#fffaf0"/>`),
  casillero: box(25, 25, `border-radius:3px;background:radial-gradient(circle at 50% 35%,#1d1e22,#0a0b0d);border:1px solid ${GOLD_LO};box-shadow:inset 0 0 4px rgba(0,0,0,.9)`),
  'barra-disco': box(24, 24, 'border-radius:50%;background:radial-gradient(circle at 50% 30%,#25262b,#0d0e10 75%);border:1px solid #6d5930'),
  'barra-disco-abierto': box(34, 34, '', `<div style="box-sizing:border-box;position:absolute;left:5px;top:5px;width:24px;height:24px;border-radius:50%;border:1.5px solid ${GOLD_HI};box-shadow:0 0 5px rgba(240,211,138,.55),inset 0 0 4px rgba(217,176,98,.3)"></div>`),
  aviso: svg(8, 8, '<circle cx="4" cy="4" r="3.5" fill="#0b0c0e"/><circle cx="4" cy="4" r="2.5" fill="#ff6a4d"/><circle cx="3.4" cy="3.3" r=".8" fill="#ffd9c9"/>'),
  // menu-comandos.png is another picture, the chat log's.
  ...Object.fromEntries(Object.entries(icons).flatMap(([name, picture]) => {
    const file = name === 'comandos' ? 'barra-comandos' : `menu-${name}`;
    return [[file, icon(picture)], [`${file}-dorado`, lit(picture)]];
  })),
};

(async () => {
  fs.mkdirSync(out, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 640 * SCALE, height: 48 * SCALE } });
  for (const [name, [w, h, html]] of Object.entries(pieces)) {
    await page.setViewportSize({ width: 640 * SCALE, height: Math.max(48, h) * SCALE });
    await page.setContent(`<!doctype html><body style="margin:0"><div style="zoom:${SCALE}">${html}</div></body>`);
    await page.screenshot({ path: `${out}/${name}.png`, omitBackground: true, clip: { x: 0, y: 0, width: w * SCALE, height: h * SCALE } });
  }
  await browser.close();
})();
