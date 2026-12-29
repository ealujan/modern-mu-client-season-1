'use strict';
// The small icons of the example skin's shop, vault, keypad and trade (tienda.rcss, baul.rcss, teclado.rcss and
// comercio.rcss), for export.js. All white, with the inventory's line: the style sheet gives them their color.
module.exports = ({ svg }) => {
  const icon = (inner) => [11, 11, svg(11, 11, inner).replace('stroke-width="1.5"', 'stroke-width="2"')];
  const tray = '<path d="M4 14.5v3.8a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-3.8"/>';
  const padlock = '<rect x="4.5" y="10.5" width="15" height="10" rx="2" fill="#fff"/>';
  return {
    // A bag, and a price tag.
    'tienda-comprar': icon('<path d="M5 8.5h14l1 11.5H4z"/><path d="M8.5 11V7a3.5 3.5 0 0 1 7 0v4"/>'),
    'tienda-vender': icon('<path d="M12.5 4H20v7.5L11.3 20.2a1.4 1.4 0 0 1-2 0L3.8 14.7a1.4 1.4 0 0 1 0-2z"/><circle cx="15.8" cy="8.2" r="1" fill="#fff"/>'),
    // Into the tray, and out of it.
    'baul-depositar': icon(`${tray}<path d="M12 3.5v11M7.5 10.3L12 14.8l4.5-4.5"/>`),
    'baul-retirar': icon(`${tray}<path d="M12 15V4M7.5 8.2L12 3.7l4.5 4.5"/>`),
    'baul-cerrado': icon(`${padlock}<path d="M8 10.5V8a4 4 0 0 1 8 0v2.5"/>`),
    'baul-abierto': icon(`${padlock}<path d="M8 10.5V7.5a4 4 0 0 1 7.6-1.7"/>`),
    'teclado-borrar': icon('<path d="M8.5 5.5H20a1 1 0 0 1 1 1v11a1 1 0 0 1-1 1H8.5L3 12z"/><path d="M11.5 9.5l5 5M16.5 9.5l-5 5"/>'),
    // The three states of an offer: accepted, changed just now, and not accepted yet.
    'comercio-si': icon('<circle cx="12" cy="12" r="9.5" fill="#fff"/><path d="M7.8 12.3l3 3 5.6-6" stroke="#0d1a0f" stroke-width="2.6"/>'),
    'comercio-espera': icon('<circle cx="12" cy="12" r="9.5" fill="#fff"/><path d="M12 6.8v6" stroke="#2a0c08" stroke-width="2.8"/><path d="M12 16.9v.1" stroke="#2a0c08" stroke-width="3.2"/>'),
    'comercio-no': icon('<circle cx="12" cy="12" r="8.5"/>'),
  };
};
