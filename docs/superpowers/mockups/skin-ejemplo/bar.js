'use strict';
// The example skin's bottom bar as HTML, in dp (one reference unit = one CSS pixel here, scaled by the caller).
// Every place is Task 4's table (the bar's zones); the art is drawn for the skin.

const GOLD = '#d9b062';
const GOLD_HI = '#f0d38a';
const GOLD_LO = '#7d6636';
const INK = '#0b0c0e';
const CREAM = '#ece6d6';
const MUTED = '#a9a291';

const FILL = {
  life: ['#7d1511', '#d4463a', '#ff8a74'],
  mana: ['#163f8f', '#3f82e6', '#9cc4ff'],
  ag: ['#4a2d8f', '#8a60d8', '#c8aaff'],
};

const css = `
@font-face { font-family: 'Lato'; src: url('assets/LatoLatin-Regular.ttf'); font-weight: 400; }
@font-face { font-family: 'Lato'; src: url('assets/LatoLatin-Bold.ttf'); font-weight: 700; }
.hud, .hud * { box-sizing: border-box; }
.hud { position: absolute; width: 640px; height: 480px; transform-origin: 0 0; font-family: 'Lato', sans-serif;
  color: ${CREAM}; pointer-events: none; }
.hud .a { position: absolute; }
.plate { left: 0; top: 432px; width: 640px; height: 48px;
  background: linear-gradient(180deg, #1b1c20 0%, #121316 38%, #0c0d0f 100%);
  border-top: 1px solid ${GOLD_LO}; box-shadow: 0 -3px 8px rgba(0,0,0,.55); }
.plate:before { content: ''; position: absolute; left: 0; right: 0; top: 0; height: 1px;
  background: linear-gradient(90deg, transparent 0, ${GOLD} 8%, transparent 22%, transparent 78%, ${GOLD} 92%, transparent 100%);
  opacity: .9; }
.sep { top: 438px; width: 1px; height: 38px; background: linear-gradient(180deg, transparent, ${GOLD_LO}, transparent); opacity: .55; }
.trough { height: 12px; border-radius: 2.5px; background: #060708; border: 1px solid #2d2e33;
  box-shadow: inset 0 1.5px 2.5px rgba(0,0,0,.9); overflow: hidden; }
.trough.hover { border-color: ${GOLD_HI}; box-shadow: 0 0 0 1px rgba(240,211,138,.35), inset 0 1.5px 2.5px rgba(0,0,0,.9); }
.fill { position: absolute; left: 0; top: 0; bottom: 0; }
.fill:after { content: ''; position: absolute; left: 0; right: 0; top: 1px; height: 2.5px; background: rgba(255,255,255,.28); border-radius: 2px; }
.ticks { position: absolute; inset: 0; background: repeating-linear-gradient(90deg, transparent 0, transparent calc(10% - 1px),
  rgba(0,0,0,.38) calc(10% - 1px), rgba(0,0,0,.38) 10%); }
.tx { position: absolute; top: 0; bottom: 0; line-height: 10px; font-size: 7.4px; font-weight: 700;
  text-shadow: 0 0.6px 0 rgba(0,0,0,.9), 0 0 2px rgba(0,0,0,.8); }
.tx.l { left: 4px; color: ${GOLD_HI}; letter-spacing: .02em; }
.tx.r { right: 4px; color: ${CREAM}; font-feature-settings: 'tnum' 1, 'lnum' 1; }
.xp { left: 8px; top: 434px; height: 5px; border-radius: 2px; background: #060708; border: 1px solid #3a2f17; overflow: hidden; }
.xp .fill { background: linear-gradient(180deg, ${GOLD_HI}, ${GOLD} 55%, #a47f35); }
.xp .ticks { background: repeating-linear-gradient(90deg, transparent 0, transparent calc(5% - 1px), rgba(0,0,0,.45) calc(5% - 1px), rgba(0,0,0,.45) 5%); }
.phase { left: 562px; top: 433px; width: 11px; height: 8px; border-radius: 4px; background: #1a150a; border: .75px solid ${GOLD};
  font-size: 6px; line-height: 6.5px; text-align: center; font-weight: 700; color: ${GOLD_HI}; }
.slot { width: 20px; height: 20px; border-radius: 3px; background: radial-gradient(circle at 50% 35%, #1d1e22, #0a0b0d);
  border: 1px solid ${GOLD_LO}; box-shadow: inset 0 0 4px rgba(0,0,0,.9); }
.slot .k { position: absolute; left: 0; right: 0; bottom: -8px; text-align: center; font-size: 6px; font-weight: 700; color: ${GOLD}; line-height: 6px; }
.count { width: 10px; height: 9px; border-radius: 4.5px; background: #0b0a07; border: .75px solid ${GOLD}; display: flex; align-items: center; justify-content: center; }
.count img { height: 6.5px; image-rendering: auto; }
.disc { width: 22px; height: 22px; border-radius: 50%; background: radial-gradient(circle at 50% 30%, #25262b, #0d0e10 75%);
  border: 1px solid #4a3f24; display: flex; align-items: center; justify-content: center; color: ${CREAM}; }
.disc.open { border: 1.5px solid ${GOLD_HI}; box-shadow: 0 0 5px rgba(240,211,138,.55), inset 0 0 4px rgba(217,176,98,.3); color: ${GOLD_HI}; }
.disc svg { width: 13px; height: 13px; fill: none; stroke: currentColor; stroke-width: 1.5; stroke-linecap: round; stroke-linejoin: round; }
.btn { width: 52px; height: 18px; border-radius: 3px; background: linear-gradient(180deg, #1f2024, #101114); border: 1px solid #4a3f24;
  font-size: 7.6px; font-weight: 700; line-height: 16px; padding-left: 6px; letter-spacing: .02em; color: ${CREAM}; }
.btn.open { border-color: ${GOLD_HI}; color: ${GOLD_HI}; box-shadow: 0 0 5px rgba(240,211,138,.45); }
.btn .sock { position: absolute; right: 3px; top: 2.5px; width: 12px; height: 11px; border-radius: 2px; background: #08090a; border: .75px solid #3a3b41;
  display: flex; align-items: center; justify-content: center; }
.btn .sock svg { width: 8px; height: 8px; fill: none; stroke: ${MUTED}; stroke-width: 1.3; stroke-linecap: round; stroke-linejoin: round; }
.plinth { left: 304px; top: 444px; width: 32px; height: 36px; border-radius: 3px 3px 0 0; background: linear-gradient(180deg, #17181c, #0c0d0f);
  border: 1px solid ${GOLD_LO}; border-bottom: none; box-shadow: inset 0 0 5px rgba(0,0,0,.9); }
.tile { width: 20px; height: 28px; background-repeat: no-repeat; border-radius: 1.5px; box-shadow: 0 0 0 .75px rgba(0,0,0,.8); }
.cellplate { width: 26px; height: 34px; border-radius: 3px; background: rgba(12,13,15,.88); border: .75px solid #4a3f24; }
.cellplate.chosen { border: 1px solid ${GOLD_HI}; box-shadow: 0 0 6px rgba(240,211,138,.6); }
.num { position: absolute; font-size: 6px; font-weight: 700; line-height: 6px; color: ${CREAM}; text-shadow: 0 .5px 0 #000, 0 0 2px #000; }
.delay { position: absolute; left: 0; right: 0; bottom: 0; background: rgba(214,70,58,.45); }
.help { position: absolute; transform: translateX(-50%); padding: 2.5px 6px 3px; border-radius: 3px; background: rgba(11,12,14,.96);
  border: .75px solid ${GOLD}; font-size: 8px; font-weight: 700; line-height: 9px; white-space: nowrap; color: ${CREAM}; letter-spacing: .01em;
  font-feature-settings: 'tnum' 1, 'lnum' 1; box-shadow: 0 2px 6px rgba(0,0,0,.6); }
.help:after { content: ''; position: absolute; left: 50%; bottom: -3.2px; width: 5px; height: 5px; background: rgba(11,12,14,.96);
  border-right: .75px solid ${GOLD}; border-bottom: .75px solid ${GOLD}; transform: translateX(-50%) rotate(45deg); }
.coord { font-size: 7.2px; font-weight: 700; color: ${MUTED}; line-height: 9px; font-feature-settings: 'tnum' 1, 'lnum' 1; display: flex; align-items: center; gap: 2.5px; }
.coord svg { width: 7px; height: 7px; fill: none; stroke: ${GOLD}; stroke-width: 1.3; stroke-linecap: round; }
`;

const ICONS = {
  party: '<svg viewBox="0 0 24 24"><circle cx="8.5" cy="8" r="3"/><circle cx="16.5" cy="9" r="2.6"/><path d="M3 20c0-4 2.5-6 5.5-6s5.5 2 5.5 6M14 14.5c.8-.3 1.6-.5 2.5-.5 2.6 0 4.5 1.8 4.5 5.5"/></svg>',
  character: '<svg viewBox="0 0 24 24"><path d="M5.5 14V10a6.5 6.5 0 0 1 13 0v4l-2 6h-9z"/><path d="M8.5 11.5h7M12 3.5v3.5"/></svg>',
  inventory: '<svg viewBox="0 0 24 24"><path d="M7 9V7a5 5 0 0 1 10 0v2"/><rect x="4.5" y="9" width="15" height="11" rx="3"/><path d="M4.5 14h15M12 12.5v3"/></svg>',
  commands: '<svg viewBox="0 0 24 24"><path d="M4 5h16v11H11l-4.5 4v-4H4z"/><path d="M13.5 8l-3 5.5"/></svg>',
  letter: '<svg viewBox="0 0 24 24"><rect x="3" y="6" width="18" height="13" rx="2"/><path d="M3.5 7.5l8.5 6 8.5-6"/></svg>',
  pin: '<svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="6"/><path d="M12 2v5M12 17v5M2 12h5M17 12h5"/></svg>',
};
const POTION = {
  red: '<svg viewBox="0 0 12 20" width="11" height="18" style="position:absolute;left:4px;top:1px"><rect x="4" y="0.5" width="4" height="3" rx="1" fill="#cfd3d8"/><rect x="2.5" y="3" width="7" height="1.5" fill="#8f979f"/><rect x="1" y="5" width="10" height="13" rx="1.5" fill="#b3201a"/><rect x="1" y="6.5" width="10" height="1.2" fill="#e0b25e"/><rect x="1" y="14.5" width="10" height="1.2" fill="#e0b25e"/><rect x="2" y="5.5" width="2" height="12" fill="rgba(255,255,255,.18)"/></svg>',
  blue: '<svg viewBox="0 0 12 20" width="11" height="18" style="position:absolute;left:4px;top:1px"><rect x="4" y="0.5" width="4" height="3" rx="1" fill="#cfd3d8"/><rect x="2.5" y="3" width="7" height="1.5" fill="#8f979f"/><rect x="1" y="5" width="10" height="13" rx="1.5" fill="#1e46b8"/><rect x="1" y="6.5" width="10" height="1.2" fill="#e0b25e"/><rect x="1" y="14.5" width="10" height="1.2" fill="#e0b25e"/><rect x="2" y="5.5" width="2" height="12" fill="rgba(255,255,255,.18)"/></svg>',
  green: '<svg viewBox="0 0 12 20" width="11" height="18" style="position:absolute;left:4px;top:1px"><rect x="5" y="0.5" width="2" height="4" fill="#cfd3d8"/><path d="M3 7.5h6l2 3v6a1.5 1.5 0 0 1-1.5 1.5h-7A1.5 1.5 0 0 1 1 16.5v-6z" fill="#2f8a3a"/><rect x="1" y="12.5" width="10" height="1.2" fill="#e0b25e"/><rect x="4.5" y="4" width="3" height="3.5" fill="#9aa3ab"/></svg>',
};

function gauge(kind, x, y, w, label, value, maximum, hover) {
  const f = maximum > 0 ? Math.max(0, Math.min(1, value / maximum)) : 0;
  const c = FILL[kind];
  return `<div class="a trough${hover ? ' hover' : ''}" style="left:${x}px;top:${y}px;width:${w}px">
    <div class="fill" style="width:${(f * 100).toFixed(2)}%;background:linear-gradient(180deg,${c[2]} 0%,${c[1]} 35%,${c[0]} 100%)"></div>
    <div class="ticks"></div>
    <div class="tx l">${label}</div><div class="tx r">${value} / ${maximum}</div></div>`;
}

function tile(atlas, cell, extra = '') {
  const col = cell % 8;
  const row = Math.floor(cell / 8);
  return `<div class="tile" style="background-image:url('assets/${atlas}.jpg');background-position:${-(col * 32 + 6)}px ${-(row * 36 + 3)}px;${extra}"></div>`;
}

function skillCell(left, top, s) {
  const tint = s.unusable ? 'filter:sepia(1) saturate(4) hue-rotate(-35deg) brightness(.85);' : (s.chosen ? '' : 'filter:brightness(.78);');
  return `<div class="a" style="left:${left}px;top:${top}px;width:32px;height:36px">
    <div class="a cellplate${s.chosen ? ' chosen' : ''}" style="left:3px;top:1px"></div>
    <div class="a" style="left:6px;top:4px">${tile(s.atlas || 'Skill', s.cell, tint)}</div>
    ${s.delay ? `<div class="a" style="left:6px;top:4px;width:20px;height:28px;overflow:hidden"><div class="delay" style="height:${s.delay * 100}%"></div></div>` : ''}
    ${s.number ? `<div class="num" style="left:7px;top:26px">${s.number}</div>` : ''}</div>`;
}

function helpAt(x, text) {
  return `<div class="help" style="left:${x}px;bottom:50px">${text}</div>`;
}

const defaults = {
  life: [30, 100], mana: [50, 100], ag: [20, 36], xp: 0.62, phase: 6, cell: [170, 128], open: { character: true },
  counts: [3, 3, 3], skill: { cell: 2, number: 2, chosen: true }, helps: {}, hover: null, list: null,
};

// The bar over a 640 x 480 canvas: the plate and its fixed art (barra-fondo), then what changes (barra-frente).
function bar(options = {}) {
  const st = { ...defaults, ...options };
  const parts = [];
  const add = (html) => parts.push(html);
  add('<div class="a plate"></div>');
  for (const x of [205, 301, 341, 469, 578]) add(`<div class="a sep" style="left:${x}px"></div>`);
  // experience
  add(`<div class="a xp" style="width:556px"><div class="fill" style="width:${(st.xp * 100).toFixed(2)}%"></div><div class="ticks"></div></div>`);
  add(`<div class="a phase">${st.phase}</div>`);
  // life, mana, ag
  add(gauge('life', 8, 443, 192, 'Vida', st.life[0], st.life[1], st.hover === 'life'));
  add(gauge('mana', 8, 459, 192, 'Maná', st.mana[0], st.mana[1], st.hover === 'mana'));
  add(gauge('ag', 344, 459, 120, 'AG', st.ag[0], st.ag[1], st.hover === 'ag'));
  add(`<div class="a coord" style="left:344px;top:446px">${ICONS.pin}${st.cell[0]}, ${st.cell[1]}</div>`);
  // quick slots
  const keys = ['Q', 'W', 'E'];
  const bottles = [POTION.red, POTION.blue, POTION.green];
  for (let i = 0; i < 3; i++) {
    const x = 208 + 31 * i;
    add(`<div class="a slot" style="left:${x}px;top:452px">${bottles[i]}<div class="k">${keys[i]}</div></div>`);
    if (st.counts[i] > 0) add(`<div class="a count" style="left:${x + 13}px;top:446px"><img src="assets/digito-3.png"></div>`);
  }
  // skill
  add('<div class="a plinth"></div>');
  if (st.skill) {
    add(`<div class="a" style="left:304px;top:444px">${skillCell(0, 0, st.skill).replace('width:32px;height:36px', 'width:32px;height:36px')}</div>`);
  }
  // round buttons and the two plates
  const discs = [['party', 474], ['character', 500], ['inventory', 526], ['commands', 552]];
  for (const [name, x] of discs) {
    add(`<div class="a disc${st.open[name] ? ' open' : ''}" style="left:${x}px;top:447px">${ICONS[name]}</div>`);
  }
  add(`<div class="a btn${st.open.friends ? ' open' : ''}" style="left:582px;top:435px">Amigos<div class="sock">${ICONS.letter}</div></div>`);
  add(`<div class="a btn${st.open.guild ? ' open' : ''}" style="left:582px;top:459px">Clan</div>`);
  // the list and the raven
  if (st.list) {
    st.list.skills.forEach((s, i) => add(skillCell((i % 20) * 32, 370 - Math.floor(i / 20) * 46, s)));
    (st.list.raven || []).forEach((s, i) => add(skillCell(256 + i * 32, 330, s)));
  }
  // helps
  const where = { life: 104, mana: 104, experience: 290, ag: 404, party: 485, character: 511, inventory: 537, commands: 563 };
  for (const [k, text] of Object.entries(st.helps)) add(helpAt(where[k], text));
  return parts.join('\n');
}

function hud(scale, left, top, options) {
  return `<div class="hud" style="left:${left}px;top:${top}px;transform:scale(${scale})">${bar(options)}</div>`;
}

module.exports = { css, hud, bar, ICONS, defaults, GOLD, GOLD_HI, GOLD_LO, CREAM, MUTED };
