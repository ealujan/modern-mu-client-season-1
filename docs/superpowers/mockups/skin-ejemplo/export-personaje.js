'use strict';
// The pieces of the character window (personaje.rcss), which export.js draws with its own: `kit` holds its helpers.
module.exports = ({ GOLD, GOLD_HI, GOLD_LO, box, abs, glow }) => {
  // The round gold button that gives a point: a disc of 20 in a margin of 3 for its glow, and its plus in ink.
  const plus = (color) => `<svg width="26" height="26" viewBox="0 0 26 26" style="position:absolute;left:0;top:0;display:block"><path d="M13 8.2v9.6M8.2 13h9.6" fill="none" stroke="${color}" stroke-width="2.3" stroke-linecap="round"/></svg>`;
  const disc = (css, color) => box(26, 26, '', abs(3, 3, 20, 20, `border-radius:50%;${css}`) + plus(color));
  return {
    'personaje-mas': [26, 26, disc(`background:linear-gradient(180deg,${GOLD_HI},${GOLD} 45%,#a47f35);border:.75px solid #fbe6ae;box-shadow:0 0 3px rgba(240,211,138,.45),inset 0 -1px 1.5px rgba(80,56,10,.55)`, '#1a1408')],
    'personaje-mas-apretado': [26, 26, disc(`background:linear-gradient(180deg,#6d5423,#94722f);border:1px solid ${GOLD_HI};box-shadow:0 0 3px rgba(240,211,138,.8),inset 0 1.5px 2.5px rgba(0,0,0,.65)`, '#fff1cc')],
    // The points left: the one filled piece of gold of the window.
    'personaje-puntos': [78, 24, glow(70, 16, 4, `border-radius:8px;background:linear-gradient(180deg,${GOLD_HI},${GOLD} 50%,#b58c3c);border:.75px solid #fbe6ae;box-shadow:0 0 4px rgba(240,211,138,.55)`)],
    // Where the game draws the quest's and the pet's buttons (24 x 24), one unit in.
    'personaje-zocalo': [28, 28, box(28, 28, `border-radius:3px;background:#08090a;border:1px solid ${GOLD_LO};box-shadow:inset 0 0 3px rgba(0,0,0,.9)`)],
  };
};
