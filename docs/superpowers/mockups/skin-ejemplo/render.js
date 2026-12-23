'use strict';
// node render.js PAGES_DIR(with assets/) OUT_DIR [only]   (Playwright from /opt/node-tools; pages are written beside the PNGs)
const path = require('path');
const fs = require('fs');
const { css, hud, bar, defaults, GOLD, GOLD_HI, GOLD_LO, CREAM, MUTED } = require('./bar.js');
const pages = process.argv[2];
const out = process.argv[3];
const only = process.argv[4];
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));

const PAGE = 'rgb(17,18,20)';
const base = `
html, body { margin: 0; background: ${PAGE}; color: ${CREAM}; font-family: 'Lato', sans-serif; }
.title { font-weight: 700; letter-spacing: .01em; }
.sub { color: ${MUTED}; }
.screen { position: relative; overflow: hidden; background: #000 url('assets/mundo.png') center bottom / cover no-repeat; }
.screen:after { content: ''; position: absolute; inset: 0; background: linear-gradient(180deg, transparent 70%, rgba(0,0,0,.35)); pointer-events: none; }
.screen .hud { z-index: 2; }
`;

function page(body, w, h) {
  return { html: `<!doctype html><meta charset="utf-8"><style>${css}${base}</style><body style="width:${w}px;height:${h}px;position:relative">${body}</body>`, w, h };
}

// A screen of w x h pixels at an interface size: the Hud canvas is 640 x 480 units at `scale`, centered and on the bottom.
function screen(w, h, scale, options, extra = '', style = '') {
  const left = (w - 640 * scale) / 2;
  const top = h - 480 * scale;
  return `<div class="screen" style="width:${w}px;height:${h}px;${style}">${hud(scale, left, top, options)}${extra}</div>`;
}
const hudScale = (w, h, percent) => Math.min(Math.min(w / 640, h / 480), 2 * percent / 100);

const skills = [];
for (let i = 0; i < 25; i++) {
  const cells = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 25];
  skills.push({ cell: cells[i], number: [1, 2, 3, 4, 5, 6, 7, 8][i] || 0, chosen: i === 2, unusable: i === 6, delay: i === 10 ? 0.45 : 0 });
}
const raven = [10, 11, 12, 13].map((c, i) => ({ atlas: 'skill2', cell: c, number: i + 1, chosen: i === 2 }));

const pictures = {};

pictures['ejemplo-1-pantalla'] = () => {
  const W = 1920, H = 1080, s = hudScale(W, H, 100);
  const X = (dp) => 320 + dp * s;
  const Y = (dp) => H - 480 * s + dp * s;
  // label and the piece's anchor (dp), left to right; the labels' places follow the anchors, 54 units apart, on two tiers.
  const labels = [
    ['Vida', 120, 449], ['Maná', 120, 465], ['Pociones', 239, 462], ['Experiencia', 290, 435], ['Habilidad', 320, 462], ['AG', 410, 465],
    ['Grupo', 485, 458], ['Personaje', 511, 458], ['Inventario', 537, 458], ['Comandos', 563, 458], ['Amigos', 608, 435], ['Clan', 626, 468],
  ];
  const gap = 58;
  const lx = labels.map((l) => l[1]);
  for (let i = 1; i < lx.length; i++) lx[i] = Math.max(lx[i], lx[i - 1] + gap);
  const shift = lx.reduce((t, v, i) => t + v - labels[i][1], 0) / lx.length;
  for (let i = 0; i < lx.length; i++) lx[i] -= shift;
  const tierY = [905, 835];
  let svg = '';
  let pills = '';
  labels.forEach(([name, ax, ay], i) => {
    const px = X(ax), py = Y(ay);
    const cx = X(lx[i]), cy = tierY[i % 2];
    svg += `<line x1="${cx}" y1="${cy + 15}" x2="${px}" y2="${py}" stroke="${GOLD_HI}" stroke-width="1.5" opacity=".85"/><circle cx="${px}" cy="${py}" r="3.5" fill="${GOLD_HI}" stroke="#000" stroke-width="1"/>`;
    pills += `<div style="position:absolute;left:${cx}px;top:${cy - 15}px;transform:translateX(-50%);padding:4px 11px 5px;border-radius:4px;background:rgba(11,12,14,.92);border:1px solid ${GOLD};font-weight:700;font-size:19px;line-height:22px;color:${CREAM};white-space:nowrap">${name}</div>`;
  });
  const extra = `<svg style="position:absolute;left:0;top:0;z-index:5" width="${W}" height="${H}">${svg}</svg><div style="position:absolute;left:0;top:0;width:100%;height:100%;z-index:6">${pills}</div>`;
  const body = `<div style="position:absolute;left:40px;top:28px"><div class="title" style="font-size:34px">La barra de abajo, en la piel ejemplo</div>
    <div class="sub" style="font-size:20px;margin-top:4px">1920 × 1080, interfaz al 100 %. Cada pieza, en el lugar que le toca.</div></div>
    <div style="position:absolute;left:40px;top:110px">${screen(W, H, s, {}, extra)}</div>`;
  return page(body, W + 80, H + 150);
};

pictures['ejemplo-2-detalle'] = () => {
  const s = 3;
  const opts = { life: [30, 100], mana: [50, 100], ag: [20, 36], hover: 'mana', helps: { mana: 'Maná: 50 / 100' }, list: { skills, raven } };
  const w = 640 * s, h = 270 * s; // dp y 210 .. 480
  const clip = `<div class="screen" style="width:${w}px;height:${h}px;background-position:center bottom">
    <div class="hud" style="left:0;top:${-210 * s}px;transform:scale(${s})">${bar(opts)}</div></div>`;
  const body = `<div style="position:absolute;left:40px;top:28px"><div class="title" style="font-size:34px">La barra de cerca</div>
    <div class="sub" style="font-size:20px;margin-top:4px">La ayuda de Maná, la lista con 25 habilidades (una con rojo porque no se puede usar, una elegida) y las cuatro órdenes del cuervo.</div></div>
    <div style="position:absolute;left:40px;top:110px">${clip}</div>`;
  return page(body, w + 80, h + 150);
};


const season1State = { life: [2610, 2610], mana: [410, 600], ag: [2100, 2600], xp: 0.2, phase: 6, cell: [170, 128], skill: null, open: {} };

pictures['ejemplo-3-season1-y-ejemplo'] = () => {
  const w = 1280, h = 190, s = 2;
  const season = `<div style="position:relative;width:${w}px;height:${h}px;overflow:hidden;background:url('assets/season1-captura.png') -320px ${-(1080 - h)}px;image-rendering:pixelated"></div>`;
  const left = (1920 - 640 * s) / 2;
  const mine = `<div class="screen" style="width:${w}px;height:${h}px;background-position:${-320}px ${-(1080 - h)}px;background-size:1920px 1080px;background-repeat:no-repeat">
    <div class="hud" style="left:0;top:${-(480 * s - h)}px;transform:scale(${s})">${bar(season1State)}</div></div>`;
  const cap = (t, d) => `<div style="margin:30px 0 10px"><span class="title" style="font-size:26px">${t}</span> <span class="sub" style="font-size:19px;margin-left:10px">${d}</span></div>`;
  const body = `<div style="position:absolute;left:40px;top:28px"><div class="title" style="font-size:38px">La misma barra, otra piel</div>
    <div class="sub" style="font-size:20px;margin-top:4px">El mismo estado en las dos, a tamaño real (1920 × 1080, 100 %). Vida llena, Maná a 410, AG a 2100, experiencia al 20 %.</div></div>
    <div style="position:absolute;left:40px;top:100px">${cap('season1', 'la barra del juego hoy')}${season}${cap('ejemplo', 'la maqueta')}${mine}</div>`;
  return page(body, w + 80, 2 * h + 250);
};

pictures['ejemplo-4-tamanos'] = () => {
  const cases = [[1920, 1080, 75], [1920, 1080, 100], [1920, 1080, 150], [1024, 768, 100]];
  const z = 0.46;
  const cell = ([W, H, p]) => {
    const s = hudScale(W, H, p);
    const extra = '';
    return `<div style="width:${W * z}px"><div style="transform:scale(${z});transform-origin:0 0;width:${W}px;height:${H * z}px;position:relative"><div style="position:absolute;left:0;top:0">${screen(W, H, s, {}, extra, 'outline:2px solid #3a3b41')}</div></div>
      <div style="margin-top:${H * z - H * z + 8}px"><span class="title" style="font-size:24px">${p} %</span> <span class="sub" style="font-size:19px;margin-left:8px">${W} × ${H}</span></div></div>`;
  };
  const body = `<div style="position:absolute;left:40px;top:28px"><div class="title" style="font-size:34px">Los tres tamaños de la interfaz y otra pantalla</div>
    <div class="sub" style="font-size:20px;margin-top:4px">La barra sigue el tamaño que elegís en Opciones; las piezas se corren juntas y nada se corta.</div></div>
    <div style="position:absolute;left:40px;top:110px;display:grid;grid-template-columns:${1920 * z}px ${1920 * z}px;gap:30px 40px">${cases.map(cell).join('')}</div>`;
  return page(body, 40 * 3 + 2 * 1920 * z, 110 + 2 * (1080 * z + 60) + 40);
};

pictures['ejemplo-5-lo-que-no-se-mueve'] = () => {
  const s = 3, w = 640 * s, h = 70 * s; // dp y 410..480
  const box = (x, y, bw, bh, label, up) => `<div style="position:absolute;left:${x * s}px;top:${(y - 410) * s}px;width:${bw * s}px;height:${bh * s}px;border:2px solid ${GOLD_HI};border-radius:5px;box-shadow:0 0 0 1px #000, 0 0 10px rgba(240,211,138,.6);z-index:6"></div>`;
  const boxes = [[208, 452, 20, 20], [239, 452, 20, 20], [270, 452, 20, 20], [304, 444, 32, 36], [582, 435, 52, 18], [582, 459, 52, 18]]
    .map((b) => box(...b)).join('');
  const line432 = `<div style="position:absolute;left:0;right:0;top:${22 * s}px;border-top:2px dashed rgba(240,211,138,.75);z-index:6"></div>`;
  const clip = `<div class="screen" style="width:${w}px;height:${h}px;background-position:center bottom"><div class="hud" style="left:0;top:${-410 * s}px;transform:scale(${s})">${bar({})}</div>${boxes}${line432}</div>`;
  const tag = (x, t) => `<div style="position:absolute;left:${x * s}px;top:${h + 12}px;transform:translateX(-50%);font-weight:700;font-size:20px;color:${GOLD_HI};white-space:nowrap">${t}</div>`;
  const tags = tag(249, 'Pociones') + tag(320, 'Habilidad') + tag(608, 'Amigos y Clan');
  const body = `<div style="position:absolute;left:40px;top:28px"><div class="title" style="font-size:34px">Lo que no se mueve</div>
    <div class="sub" style="font-size:21px;margin-top:6px;max-width:1700px;line-height:1.35">Quedan en su lugar: el juego todavía dibuja ahí las pociones, los íconos de amigos y los carteles de las habilidades.<br>La raya de puntos marca el borde de arriba de la barra (y 432): un clic más arriba camina.</div></div>
    <div style="position:absolute;left:40px;top:150px;width:${w}px;height:${h + 50}px">${clip}${tags}</div>`;
  return page(body, w + 80, 150 + h + 90);
};

if (require.main === module) {
  (async () => {
    const browser = await chromium.launch();
    for (const [name, make] of Object.entries(pictures)) {
      if (only && !name.includes(only)) continue;
      const { html, w, h } = make();
      fs.writeFileSync(path.join(pages, name + '.html'), html);
      const ctx = await browser.newContext({ viewport: { width: Math.ceil(w), height: Math.ceil(h) }, deviceScaleFactor: 2 });
      const p = await ctx.newPage();
      await p.goto('file://' + path.resolve(pages, name + '.html'));
      await p.evaluate(() => document.fonts.ready);
      await p.waitForTimeout(300);
      await p.screenshot({ path: path.join(out, name + '.png') });
      await ctx.close();
      console.log(name, w * 2, h * 2);
    }
    await browser.close();
  })();
}
