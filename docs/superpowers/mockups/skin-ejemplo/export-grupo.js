'use strict';
// The emblems of the party's and the guild's windows with nobody in them (grupo.rcss, gremio.rcss), which export.js
// draws with its own: `kit` holds its helpers. The drawings are white and filled, as the bar's icons: the style sheet
// gives them their color.
const solid = (inner) => `<g fill="#fff" stroke="none">${inner}</g>`;
const side = '<circle cx="10.4" cy="20.4" r="4.5"/><path d="M2.4 35.6c0-5.2 3.2-8.8 8-8.8 1.4 0 2.7.3 3.8.9-2.4 2-3.8 4.7-4 7.9z"/>';
module.exports = ({ wide }) => ({
  // Three heads, the middle one in front.
  'grupo-emblema': [48, 48, wide(48, 48, solid(`<circle cx="24" cy="16.4" r="6.4"/><path d="M12.4 37.4c0-7.4 4.8-12 11.6-12s11.6 4.6 11.6 12z"/>${side}<g transform="translate(48 0) scale(-1 1)">${side}</g>`))],
  // A shield, half filled.
  'gremio-emblema': [48, 48, wide(48, 48, solid('<path fill-rule="evenodd" d="M24 4.5l16.5 5.2v13.6c0 9.9-6.6 16.7-16.5 20.5C14.1 40 7.500 33.200 7.500 23.300V9.700zM24 7.600v32.900c8.500-3.500 13.600-9.200 13.600-17.200V11.900z"/>'))],
});
