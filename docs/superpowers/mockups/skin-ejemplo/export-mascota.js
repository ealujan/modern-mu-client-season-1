'use strict';
// The piece of the pet window (mascota.rcss) that export.js draws with its own. White: the style sheet gives it its color.
// The horse and the raven are not drawn here: retratos-mascota.js takes their pictures from the game's own models.
module.exports = ({ line }) => ({
  // The character window's button.
  'mascota-boton': [11, 11, line(11, 11, '<g fill="#fff" stroke="none"><circle cx="4.7" cy="11.4" r="2.5"/><circle cx="9.1" cy="5.9" r="2.6"/><circle cx="14.9" cy="5.9" r="2.6"/><circle cx="19.3" cy="11.4" r="2.5"/></g><path d="M12 12c3 0 5.5 3.2 5.5 5.7 0 2.3-2.7 2.7-5.5 1.5-2.8 1.2-5.5.8-5.5-1.5C6.5 15.2 9 12 12 12z"/>', 1.9)],
});
