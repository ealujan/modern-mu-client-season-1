'use strict';
// The pieces of the pet window (mascota.rcss), which export.js draws with its own: `kit` holds its helpers. White: the
// style sheet gives them their color.
module.exports = ({ wide, line }) => ({
  // Each tab's pet, in the well over its numbers.
  'mascota-caballo': [64, 64, wide(64, 64, '<path d="M23.5 57c-.6-7.2 1.7-12.6 5.7-17.3-3.4 1-6.6 1-9.3-.1l-5.4 3.9c-2.3 1.4-5.3.6-6.4-1.8-.9-2-.5-4.3 1-5.9C14.4 30.6 17 26.9 19 22.3c1.5-3.4 4-6 7.3-7.5L25.8 7l6.7 5.4c11.3 2.1 19.3 11 20.5 23.4C53.7 43.3 52.6 50.4 50.2 57"/><path d="M32.5 12.4c4.8 5.9 7.3 12.7 7.5 20.3.2 7.5-1.6 15.5-5.4 24.3"/><path d="M39.2 24.5c3.5 1.9 6.3 4.9 8.4 9M40 33.5c3 2.2 5.1 5.2 6.2 9M38.3 42.8c2.4 2 4 4.5 4.8 7.7"/><path d="M22.9 24.2c1.7-.9 3.3-1 4.9-.3"/><path d="M12.8 37.2l.8-.9"/><path d="M29.2 39.7c2.7-.9 4.7-2.4 6-4.5"/>', 1.5)],
  'mascota-cuervo': [64, 64, wide(64, 64, '<path d="M23 19.5C25 12.4 31 8 38 8c9.6 0 15.4 7.6 16 18.5.5 10.3 1.6 20.5 5 30.5"/><path d="M23 19.5C14.5 18.3 7.5 22.3 4 32.5c2.6-2 5.4-2.9 8.6-3.1l15.9-1.2"/><path d="M8.8 30.2c3.7 4.9 9.3 6.5 16.2 5"/><path d="M25 35.2l-3.9 7.3 4.6-1-3.7 8 5-1.3L23.5 57"/><path d="M23 19.5c1.3 2.2 3 3.6 5.2 4.3"/><circle cx="34" cy="20" r="2.2"/><path d="M38.5 34.5l2.3 6M46 31l2.2 6.2M34.5 43.5l2.2 6M43.5 44.5l2 6"/>', 1.5)],
  // The character window's button.
  'mascota-boton': [11, 11, line(11, 11, '<g fill="#fff" stroke="none"><circle cx="4.7" cy="11.4" r="2.5"/><circle cx="9.1" cy="5.9" r="2.6"/><circle cx="14.9" cy="5.9" r="2.6"/><circle cx="19.3" cy="11.4" r="2.5"/></g><path d="M12 12c3 0 5.5 3.2 5.5 5.7 0 2.3-2.7 2.7-5.5 1.5-2.8 1.2-5.5.8-5.5-1.5C6.5 15.2 9 12 12 12z"/>', 1.9)],
});
