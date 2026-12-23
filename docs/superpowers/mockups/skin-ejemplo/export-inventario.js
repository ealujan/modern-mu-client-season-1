'use strict';
// The inventory's pieces of the example skin (inventario.rcss), for export.js: the wells, what goes in each box of the
// equipment while it is empty, and the small icons. All white: the style sheet gives them their color.
module.exports = ({ svg, wide, box }) => {
  // What an empty box waits for, drawn in dp.
  const waits = (w, h, inner, width = 1.1) => [w, h, wide(w, h, inner, width)];
  const jewel = (inner) => waits(18, 18, `<g transform="scale(${18 / 14})">${inner}</g>`, 0.85);
  const icon = (inner) => [11, 11, svg(11, 11, inner).replace('stroke-width="1.5"', 'stroke-width="1.9"')];
  return {
    // A box: its dark hollow, the light in its middle, for the dark items to stand out, and its edge, which says the
    // item's state.
    'inventario-pozo': [20, 20, box(20, 20, 'border-radius:3px;background:linear-gradient(180deg,#0b0c0e,#111215);box-shadow:inset 0 1px 2.5px rgba(0,0,0,.8)')],
    'inventario-luz': [40, 40, box(40, 40, 'background:radial-gradient(closest-side,#fff,rgba(255,255,255,.45) 55%,transparent)')],
    'inventario-borde': [20, 20, box(20, 20, 'border-radius:3px;border:1px solid #fff')],
    'inventario-espada': waits(22, 44, '<path d="M11 2.5L14 7V29H8V7z"/><path d="M11 9V25"/><path d="M3.5 30.5h15"/><path d="M11 31v6.5"/><circle cx="11" cy="39.6" r="1.9"/>'),
    'inventario-escudo': waits(26, 32, '<path d="M13 2L24 5.5V15c0 7.6-4.6 12.6-11 15.5C6.6 27.6 2 22.6 2 15V5.5z"/><path d="M13 8.5V24M7 14h12"/>'),
    'inventario-casco': waits(26, 26, '<path d="M4 14C4 7 8 3 13 3s9 4 9 11v5l-3.5 4.5H15V16.5l4-1.7V12H7v2.8l4 1.7v7H7.5L4 19z"/>'),
    'inventario-armadura': waits(28, 34, '<path d="M9 3c1.5 3 8.5 3 10 0l7 3.5L24.5 14.5 21 13.5V20l-1.5 11h-11L7 20v-6.5l-3.5 1L2 6.5z"/><path d="M14 8.5V18M7.5 20c2.5 2.3 10.5 2.3 13 0"/>'),
    'inventario-pantalon': waits(22, 28, '<path d="M4 2.5h14l2 23h-6.8L11 11.5 8.8 25.5H2z"/><path d="M3.6 7h14.8"/>'),
    'inventario-guantes': waits(24, 26, '<path d="M7.5 24h9.5v-6l3-6.5c.8-2.2-1.8-3.2-2.9-1.2l-1.6 2.7V5.2c0-2-2.6-2-2.6 0V4c0-2-2.6-2-2.6 0v1.2c0-1.9-2.5-1.9-2.5 0V7c0-1.8-2.4-1.8-2.4 0v7.5l2.1 3.5z"/><path d="M7.5 20.5h9.5"/>'),
    'inventario-botas': waits(26, 26, '<path d="M5.5 3h8.5v12l5.8 2.7c2 1 2.7 2.6 2.7 5.3h-17z"/><path d="M5.5 7.5h8.5M5.5 20h16.5"/>'),
    'inventario-alas': waits(46, 28, '<path d="M24.5 24C25 12.5 30 5 44 2.5c-.3 5-2.2 8.3-5.6 10.2.2 3-1.8 5.3-5 5.9-1.2 3.3-4.8 5.7-8.9 5.4z"/><path d="M21.5 24C21 12.5 16 5 2 2.5c.3 5 2.2 8.3 5.6 10.2-.2 3 1.8 5.3 5 5.9 1.2 3.3 4.8 5.7 8.9 5.4z"/>'),
    'inventario-mascota': waits(26, 26, '<circle cx="5.5" cy="12" r="2.3"/><circle cx="10" cy="6.5" r="2.4"/><circle cx="16" cy="6.5" r="2.4"/><circle cx="20.5" cy="12" r="2.3"/><path d="M13 13c3.3 0 6 3.6 6 6.3 0 2.5-3 2.9-6 1.7-3 1.2-6 .8-6-1.7C7 16.6 9.7 13 13 13z"/>'),
    'inventario-collar': jewel('<path d="M2 1.5C2 5.5 4.6 7.7 7 8.3c2.4-.6 5-2.8 5-6.8"/><path d="M7 8.3l1.9 2.2L7 12.8l-1.9-2.3z"/>'),
    'inventario-anillo': jewel('<circle cx="7" cy="8.8" r="3.9"/><path d="M5 3.3L6 1.5h2l1 1.8-2 1.6z"/>'),
    'inventario-martillo': icon('<g transform="rotate(45 12 12)"><path d="M6.5 4.5h9.5l3 2.7V10H6.5z"/><path d="M11.5 10v11.5"/></g>'),
    'inventario-tienda': icon('<path d="M4.5 12.5v7h15v-7"/><path d="M4.5 4.5h15l2 4.8a2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0z"/>'),
    'inventario-moneda': icon('<circle cx="12" cy="12" r="9"/><path d="M9 8.7h6l-6 6.6h6"/>'),
  };
};
