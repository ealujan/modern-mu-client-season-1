'use strict';
// The pieces of the options panel (opciones.rcss), which export.js draws with its own: `kit` holds its helpers.
module.exports = ({ GOLD, GOLD_HI, GOLD_LO, box, abs }) => ({
  // A switch, off and on: its light is gold only when it is on.
  interruptor: [22, 12, box(22, 12, `border-radius:6px;background:#060708;border:.75px solid #3a3b41;box-shadow:inset 0 1px 2px rgba(0,0,0,.9)`,
    abs(1.25, 1.25, 8, 8, 'border-radius:50%;background:radial-gradient(circle at 50% 30%,#8a857a,#5a564d)'))],
  'interruptor-encendido': [22, 12, box(22, 12, `border-radius:6px;background:linear-gradient(180deg,#5b4a22,#7d6636);border:.75px solid ${GOLD}`,
    abs(11.25, 1.25, 8, 8, `border-radius:50%;background:radial-gradient(circle at 50% 30%,#fbe6ae,${GOLD_HI} 45%,${GOLD})`))],
  // The knob of a slider, and the mark of the size that the screen allows.
  perilla: [10, 10, box(10, 10, `border-radius:50%;background:radial-gradient(circle at 50% 28%,#fbe6ae,${GOLD_HI} 40%,${GOLD} 80%);border:1px solid #0b0a07;box-shadow:inset 0 0 0 .5px ${GOLD_LO}`)],
  'perilla-tope': [6, 4, `<svg width="6" height="4" viewBox="0 0 6 4" style="display:block"><path d="M3 .4L5.6 3.6H.4z" fill="${GOLD}"/></svg>`],
});
