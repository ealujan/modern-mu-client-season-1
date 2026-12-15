# season1

A skin folder holds one document per window, named after it (`opciones.rml` is the options panel, `mantener.rml` the
question it asks after a new screen; the bottom bar is four, one for each point of the frame where it draws:
`barra-fondo.rml`, `barra-medidores.rml`, `barra.rml` and `barra-frente.rml`; the inventory is two, `inventario.rml` for
the window and `inventario-numeros.rml` for the numbers over its items), and the style sheets, fonts and art its
documents name. A skin may bring only some windows: the others, and any that fails to load, come from season1, the
original's look, drawn with its own elements (`mu-img`, `mu-text`, `mu-rect`, the bar's `mu-number` and `mu-help`, and the front end's `mu-button`)
and the art of the game's `Data/Interface`. A player's build carries season1 and its chosen skin inside the
executable, without these notes.

A `mu-text` draws the game's letters at the original's size. The style property `mu-letter-size: <number>` asks for
larger or smaller ones: the game's font ([Video] FontFile) rasterized at that em, in reference units that grow with the
windows' scale like the rest of the window. It is inherited, so a window can set it once.

The windows of the new UI (the login, the character selection and the loading screens) are written in the pixels of
their canvas's area, not in the 640 × 480 reference: one dp is one area pixel, drawn as many times larger as the canvas
magnifies. In them a `mu-img` without a `shape` is the new UI's image (`shape="ui-image"`, which takes the keywords
`scale <fx> <fy>`, `resized-width`, `resized-height`, `uv-height <h>` and `screen`), a `mu-text` takes its `left` and
`top` as area pixels (`place="design"` reads them as the 640 × 480 design) and its `box` counts pixels, and
`<mu-button src frame state label colors>` is a button: frame `frame` of an art that stacks its frames, and a centred
label in the colour its `state` has among the eight `colors` (the dwords in hex, one for each of `normal`,
`presionado`, `encima`, `marcado`, `marcado-presionado`, `marcado-encima`, `desactivado` and `marcado-desactivado`).

A `mu-edit` draws a text field (the EDIT of the old windows) from the game's state of it: `text`, `masked`,
`multiline`, `first-column`, `caret-row`, `caret-column`, `selection-start`, `selection-end`, `black-under`, `row-height`, `visible-lines` and `line-count`, which the
window's model gives (the last three are what the game measured once and keeps, so the rows keep their height after a
resize); its `left`, `top`, `width` and `height` are the field's. `text-color` and `background` (0xAABBGGRR
in hex) are the document's own. The keys, the focus and the selection stay the game's: the element only draws, as the
original does, and a skin changes how it looks, not what it does.

Where the game asks whether the mouse is over a place of a window (a button of the bar, a skill of the list), the
document names it: an element with `mu-zone="<name>"`, and `mu-zone-index="<n>"` for one of a list, is that place, at
its `left` and `top` (plus its parents') and its `width` and `height` in dp, while it is shown and whatever its
`pointer-events`. Moving it moves the click. `contracts.md` lists the zones each window may name, and the fields of its
record lists, which a `data-for` reads as `item.<name>`. A zone whose width or height is 0 or not in dp is warned about
once: it counts as empty. A zone the model does not list is warned about once for its name, and a window that names one
outright does not open; one inside a `data-for` is found when its copy first appears.

In a `data-for` list, read `item.*` one element below the element that carries the `data-for` (a `div` with the
`data-for`, and the `mu-text` that reads `item.name` inside it): RmlUi updates the views of one depth in no set order,
so a list that shrinks, read at the element's own depth, logs "Data array index out of bounds".

An element's `src` names the art by its path (`Data/Interface/...`); `mode` chooses how the art is read. Do not write
GuiTextures' own `straight:` prefix in a `src`: season1's elements (`mu-img`, `mu-number`) refuse it, in any case of
the letters, and warn; the element draws nothing, as for art that did not load. (RmlUi's own `<img>` and decorators
still accept `straight:`.)

The bottom bar's four documents take no input (`pointer-events: none`): the game keeps every press and its hover
effects, and asks the documents whether the mouse is in a zone where its steps and helps once compared it with a
rectangle. The steps run before the drawing, so they read the zones laid out by the last frame. The documents draw in
this order, between ported pieces: `barra-fondo.rml` (dragons and strips), `barra-medidores.rml` (experience, AG),
`barra.rml` (orbs, buttons, up to the friends' icons) and `barra-frente.rml` (the numbers, the rest, skill and skill
list included). Moving a bar zone in a skin moves its click, which is how a window of the bar is made different.

The inventory takes no input either. Its window draws between ported pieces (`inventario.rml`, at the HUD's stage 18)
and its numbers after them (`inventario-numeros.rml`, stage 28), on the right canvas. The window's wrapper is the zone
`inventory`: its left and top are the window's corner, which the game keeps in its own state, and its width and height
the window's size; the zones `grid` (the 8 x 8 cells), `equipment` (index = slot, 0 to 11), `close`, `repair`, `shop` and
`setLabel` are the places its steps and helps read, from the corner. A skin that moves the grid moves its clicks, its
3D items and its numbers. The art of a cell or a slot takes the colour of its warning from the attribute `mark`, in
words (`normal`, `gris`, `encima`, `rechazada`, `joya`, `gastada`, `muy-gastada`, `casi-rota`, `rota`) that the style
sheet colours with `[mark=gastada] { mu-tint: ...; }`. The zen's amount is not coloured by the style sheet: its colour is
baked into the text's pixels, so the document picks it from `zenKind` (`poco`, `cien-mil`, `millon`, `diez-millones`) in
`data-attr-text-color`, and a skin recolours the zen in its RML. `mu-tint` takes `#rrggbbaa`, a name, or three or four floats (`mu-tint: 0.8 0.7 0 1`) for the
colours a byte cannot hold: the ported 2D's 0.7 and 0.1 are not.

The login is seven documents, each on a model of its own and in area pixels (the bottom texts in the reference):
`entrada.rml` (the account window, model `login`), `servidores.rml` (`servers`), `barra-entrada.rml` (`loginBar`),
`creditos.rml` (`credits`), `menu.rml` (`menu`, the Esc window), `aviso.rml` (`notice`) and `entrada-textos.rml`
(`loginTexts`). They share `entrada.rcss`. The game keeps every press, step and text field; the documents show the views
the windows fill, and the windows read their places back from the zones: `login` has `window`, `account`, `password`,
`ok` and `cancel`; `servers` `window`, `group` (index = button), `server` (index = row) and `description`; `loginBar` `bar`,
`menu` and `credit`; `credits` `close`; `menu` `frame` and `button` (0 to 3); `notice` `box`, `ok`, `cancel` and `code`. A
skin that moves a zone moves its click (a zone it lacks keeps the original's box, as does a document that fails to open),
and one that moves the art alone does not. A button's `state` and a notice's `kind` are words (`normal`, `presionado`,
`encima`, `marcado`, `desactivado` and the checked ones (`marcado-presionado`...); `sin-boton`, `aceptar`, `aceptar-cancelar`, `codigo`), a field's `focus`
is `cuenta` or `clave`. The password reaches the document as its asterisks and nothing else.

The selection is four documents more, in area pixels: `seleccion.rml` (the bar, model `selection`), `crear-fondo.rml` (the
darkening under the create window, model `createBase`, which holds no field), `crear.rml` (the create window, model `create`)
and `globos-seleccion.rml` (the balloons over the characters, model `balloons`, on the projected canvas). They share
`seleccion.rcss`; its Esc window and notice are the login's `menu.rml` and `aviso.rml` on models of the selection's own.
The zones: `selection` has `bar` (the only one that stops the pick of a character), `create`, `menu`, `connect` and
`delete`; `create` has `class` (index = class), `ok`, `cancel` and `vista`. `vista` is where the preview's 3D stands: the
game's camera stays its own, and a skin that moves `vista` moves the viewport the 3D is drawn in (the skin `movida` in the
tests puts it 30 area pixels to the right). The balloons' boxes are drawn where the last draw left them and then moved, so
the view carries both (`boxLeft`, `boxTop` and `left`, `top`). The create name's caret column (`nameColumns`) is measured
by the game, which the document takes as data.

Elements and keywords the login added: the `ui-image` keyword `frame <left> <top>` takes a piece of a texture as the
original's frame; `mu-edit` takes `measure-font` (`normal`, `bold`, `other12`...: the font its text is measured in, as
the original's EDIT was) and, in area pixels, its `left` and `top` are area pixels; `mu-text` takes `align="label"` (the
text centred on its box as the original's labels are, the box's pixels counted from its `left`) and `box="area"` (the box
is the area's whole width).

The loading screens are two documents in Reference units on the Center canvas, both in the 800 × 600 design of the
original: `cargando.rml` (model `loading`: the five images and the bar) and `cargando-mundo.rml` (`worldLoading`: the
four tiles of the mosaic), which share `cargando.rcss`. Every place and size in the sheet is a pixel of the design; the
model gives `scaleX` and `scaleY` (the design's scales on the screen, to the exact float) and, in `loading`, `barWidth`
(the bar's width in design pixels, 656 · advance / 10), which the document sets as the bar's width with `resized-width`
and `resized-height`. They have no zones and take no input.
