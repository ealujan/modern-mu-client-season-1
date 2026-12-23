'use strict';
// The inventory's pieces of the example skin (inventario.rcss), for export.js: the wells and the small icons. All white:
// the style sheet gives them their color. What an empty box of the equipment waits for is not drawn here: those eleven
// pictures are the outlines of the game's items as the client draws them (see the skin's README.md).
module.exports = ({ svg, box }) => {
  const icon = (inner) => [11, 11, svg(11, 11, inner).replace('stroke-width="1.5"', 'stroke-width="1.9"')];
  return {
    // A box: its dark hollow, the light in its middle, for the dark items to stand out, and its edge, which says the
    // item's state.
    'inventario-pozo': [20, 20, box(20, 20, 'border-radius:3px;background:linear-gradient(180deg,#0b0c0e,#111215);box-shadow:inset 0 1px 2.5px rgba(0,0,0,.8)')],
    'inventario-luz': [40, 40, box(40, 40, 'background:radial-gradient(closest-side,#fff,rgba(255,255,255,.45) 55%,transparent)')],
    'inventario-borde': [20, 20, box(20, 20, 'border-radius:3px;border:1px solid #fff')],
    'inventario-martillo': icon('<g transform="rotate(45 12 12)"><path d="M6.5 4.5h9.5l3 2.7V10H6.5z"/><path d="M11.5 10v11.5"/></g>'),
    'inventario-tienda': icon('<path d="M4.5 12.5v7h15v-7"/><path d="M4.5 4.5h15l2 4.8a2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0 2.4 2.4 0 0 1-4.75 0z"/>'),
    'inventario-moneda': icon('<circle cx="12" cy="12" r="9"/><path d="M9 8.7h6l-6 6.6h6"/>'),
  };
};
