'use strict';
// The plates of the messages (mensajes.rcss), which export.js draws with its own: `kit` holds its helpers. A window
// stretches the middle of a plate (ninepatch), so what fades keeps its size and lies outside the middle.
const PLATE = '12,13,15';
// From full to nothing without a visible end: a straight ramp leaves one.
const fade = (from, to, alpha) => [0, .2, .4, .6, .8, 1]
  .map((step) => `rgba(255,255,255,${(alpha * (1 - step * step * (3 - 2 * step))).toFixed(3)}) ${from + (to - from) * step}px`).join(',');
module.exports = ({ GOLD, box, abs }) => ({
  // A row's, white (dark at rest, gold under the mouse): 28 of fade at its right end.
  'mensaje-placa': [40, 12, box(40, 12, `background:linear-gradient(90deg,${fade(12, 40, .84)})`)],
  // The light of its kind at the left, white: the style sheet gives it its color.
  'mensaje-luz': [48, 12, box(48, 12, 'background:linear-gradient(90deg,#fff,rgba(255,255,255,.42) 35%,rgba(255,255,255,.12) 70%,transparent)')],
  // The centred notices': 56 of fade at each end, and a gold line above and below.
  'aviso-placa': [124, 17, box(124, 17, '', `<div style="position:absolute;inset:0;-webkit-mask:linear-gradient(90deg,transparent,rgba(0,0,0,.28) 14px,rgba(0,0,0,.82) 38px,#000 56px,#000 68px,rgba(0,0,0,.82) 86px,rgba(0,0,0,.28) 110px,transparent)">
    ${abs(0, 0, 124, 17, `background:linear-gradient(180deg,rgba(33,29,20,.93),rgba(${PLATE},.9) 45%,rgba(${PLATE},.9))`)}
    ${abs(0, 0, 124, 1, `background:${GOLD}`)}${abs(0, 16, 124, 1, `background:${GOLD}`)}</div>`)],
  // The top edge of the strip over the bar: the bar's own line, with its two lights.
  'marquesina-borde': [640, 1, box(640, 1, 'background:#7d6636', abs(0, 0, 640, 1, `background:linear-gradient(90deg,transparent 0,${GOLD} 8%,transparent 22%,transparent 78%,${GOLD} 92%,transparent 100%)`))],
});
