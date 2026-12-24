'use strict';
// The pieces of the quest window (misiones.rcss), which export.js draws with its own: `kit` holds its helpers. The line
// drawings are white: the style sheet gives them their color.
module.exports = ({ GOLD, GOLD_HI, glow, wide, line }) => ({
  // What stands at the head of a quest's page: a scroll with its seal.
  'mision-emblema': [40, 40, wide(40, 40, '<path d="M11.5 8.5h18.2a3.8 3.8 0 0 1 3.8 3.8v1.9h-6.6"/><path d="M26.9 14.2v-1.9a3.8 3.8 0 0 1 3.4-3.8"/><path d="M11.5 8.5a3.6 3.6 0 0 0-3.6 3.6v2.1h4.6v14.7a3.8 3.8 0 0 0 3.8 3.8h8.2"/><path d="M12.5 14.2V12a3.4 3.4 0 0 0-1-3.5"/><path d="M26.9 14.2V22"/><path d="M16.6 14.6h6.4M16.6 18.6h6.4M16.6 22.6h3.6"/><circle cx="27.4" cy="26.6" r="4.3"/><path d="M24.6 30.2l-1.4 6 4.2-2 4.2 2-1.4-6"/>', 1.15)],
  // The character window's button.
  'mision-boton': [11, 11, line(11, 11, '<path d="M7 4h11a2.6 2.6 0 0 1 2.6 2.6V9h-4.4"/><path d="M7 4a2.8 2.8 0 0 0-2.8 2.8V9h3.4v8.2A2.8 2.8 0 0 0 10.4 20h3"/><path d="M16.2 9v2.6"/><path d="M10.8 9.4h2.6M10.8 13h1.8"/><circle cx="17" cy="16.8" r="3.4"/>', 1.9)],
  // An item that is there and one that is missing.
  'mision-tiene': [11, 11, line(11, 11, '<circle cx="12" cy="12" r="9"/><path d="M7.8 12.4l3 3 5.4-6"/>', 2)],
  'mision-falta': [11, 11, line(11, 11, '<circle cx="12" cy="12" r="9"/><path d="M8.8 8.8l6.4 6.4M15.2 8.8l-6.4 6.4"/>', 2)],
  // The button that ends the quest: a filled piece of gold is only what can be used.
  'mision-cumplir': [62, 28, glow(52, 18, 5, `border-radius:3px;background:linear-gradient(180deg,${GOLD_HI},${GOLD} 50%,#b58c3c);border:.75px solid #fbe6ae;box-shadow:0 0 5px rgba(240,211,138,.5)`)],
  'mision-cumplir-apretado': [62, 28, glow(52, 18, 5, `border-radius:3px;background:linear-gradient(180deg,#8a6a2c,#b58c3c);border:.75px solid ${GOLD_HI};box-shadow:0 0 4px rgba(240,211,138,.6),inset 0 1.5px 2.5px rgba(0,0,0,.55)`)],
});
