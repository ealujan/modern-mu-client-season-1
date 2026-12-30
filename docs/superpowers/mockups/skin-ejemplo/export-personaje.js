'use strict';
// The pieces of the character window (personaje.rcss), which export.js draws with its own: `kit` holds its helpers.
module.exports = ({ GOLD, GOLD_HI, box, abs }) => {
  // The square button that gives a point: 20 in a margin of 3 for its glow, with its plus.
  const svg = (inner) => `<svg width="26" height="26" viewBox="0 0 26 26" style="position:absolute;left:0;top:0;display:block" fill="none" stroke-linecap="round" stroke-linejoin="round">${inner}</svg>`;
  const plus = (color, width) => svg(`<path d="M13 8.8v8.4M8.8 13h8.4" stroke="${color}" stroke-width="${width}"/>`);
  const square = (css, inner) => box(26, 26, '', abs(3, 3, 20, 20, `border-radius:3px;${css}`) + inner);
  // Dark with its gold edge, as the other buttons, and a corner of a thinner line in each of its own.
  const corners = svg('<path d="M5.6 8.6V5.6H8.6M17.4 5.6h3v3M20.4 17.4v3h-3M8.6 20.4h-3v-3" stroke="rgba(240,211,138,.5)" stroke-width=".7"/>');
  // A line of the points' strip, which goes out toward the left.
  const line = (side) => `<div style="position:absolute;left:0;right:0;${side}:0;height:.75px;background:linear-gradient(90deg,rgba(240,211,138,0),${GOLD})"></div>`;
  return {
    'personaje-mas': [26, 26, square(`background:linear-gradient(180deg,#2c281d,#14130f);border:1px solid ${GOLD};box-shadow:0 0 3px rgba(240,211,138,.28)`, plus(GOLD_HI, 1.8) + corners)],
    'personaje-mas-apretado': [26, 26, square(`background:linear-gradient(180deg,#8a6a2c,#c39a48);border:1px solid ${GOLD_HI};box-shadow:0 0 3px rgba(240,211,138,.6),inset 0 1.5px 2.5px rgba(0,0,0,.45)`, plus('#1a1408', 2))],
    // The points left: gold that comes up toward the number, between two lines.
    'personaje-puntos': [174, 22, box(174, 22, 'background:linear-gradient(90deg,rgba(217,176,98,0),rgba(217,176,98,.08) 45%,rgba(217,176,98,.30))', line('top') + line('bottom'))],
  };
};
