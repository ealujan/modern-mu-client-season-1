'use strict';
// The small pieces of the example skin's castle windows (castillo.rcss), for export.js. All white and filled, as the
// guild's: the style sheet gives them their color.
const solid = (inner) => `<g fill="#fff" stroke="none">${inner}</g>`;
module.exports = ({ wide }) => {
  const small = (size, inner) => [size, size, wide(size, size, `<g transform="scale(${size / 24})">${solid(inner)}</g>`)];
  return {
    // A keep between two towers, its door open.
    'castillo-emblema': [48, 48, wide(48, 48, solid('<path fill-rule="evenodd" d="M5 15h3.400v3h3.200v-3H15v6.500h2.500V9h3.300v3h1.600V9h3.200v3h1.600V9h3.300v12.500H33V15h3.400v3h3.200v-3H43v27H5zM24 27c-3.300 0-5.500 2.500-5.500 5.800V42h11v-9.200c0-3.300-2.200-5.800-5.500-5.800z"/>'))],
    // The owner's crown.
    'castillo-corona': small(11, '<path d="M2.500 7.200l5 4.300L12 4l4.500 7.500 5-4.300-1.900 10.300H4.400z"/><path d="M4.600 19h14.800v2.200H4.600z"/>'),
    // A gate: a round arch with its bars. A statue: a guardian with a sword on a base.
    'castillo-puerta': small(12, '<path fill-rule="evenodd" d="M12 2c5.700 0 9.500 4.200 9.500 9.800V22h-19V11.800C2.500 6.200 6.300 2 12 2zM12 4.800c-4 0-6.700 2.900-6.700 7v7.700h13.400v-7.700c0-4.100-2.700-7-6.700-7z"/><path d="M8 7.600h2v12H8zM14 7.600h2v12h-2zM5 12.800h14v2H5z"/>'),
    'castillo-estatua': small(12, '<circle cx="11" cy="5" r="3"/><path d="M5.800 17.400l1-6.600c.2-1.500 1.200-2.300 2.700-2.300h3c1.500 0 2.500.8 2.700 2.300l1 6.600z"/><path d="M17.500 3.500h1.900v14h-1.900z"/><path d="M15.700 13.600h5.500v1.700h-5.500z"/><path d="M4 18.700h16V22H4z"/>'),
    // More and less, for the price and the taxes.
    'castillo-mas': small(9, '<path d="M10.400 4.500h3.200v5.900h5.900v3.200h-5.900v5.900h-3.200v-5.900H4.500v-3.200h5.900z"/>'),
    'castillo-menos': small(9, '<path d="M4.500 10.400h15v3.200h-15z"/>'),
  };
};
