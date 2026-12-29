# season1

The guide to changing a window, in Spanish, is [`../../README.md`](../../README.md); season1 is not edited.

A skin folder holds one document per window, named after it (`opciones.rml` is the options panel, `mantener.rml` the
question it asks after a new screen; the bottom bar is four, one for each point of the frame where it draws:
`barra-fondo.rml`, `barra-medidores.rml`, `barra.rml` and `barra-frente.rml`; the inventory is two, `inventario.rml` for
the window and `inventario-numeros.rml` for the numbers over its items; the numbers of the other grids (the shop, the
vault, the trade and the rest) are `grillas-numeros.rml`; the NPC shop is `tienda.rml`, the warehouse `baul.rml` and window 0x2000 `acuerdo.rml`; the character window is `personaje.rml`; the pet
window is `mascota.rml` and the raven's label `mascota-cuervo.rml`; the quest window with its button is `misiones.rml`;
the party is three, `grupo.rml` for the open window, `grupo-lista.rml` for its list when closed and `grupo-vida.rml` for
the life bars over the heads; the commands window is `comandos.rml`; the duel is two, `duelo-marcador.rml` for the score
and `duelo.rml` for the request; the chat is two, `chat.rml` for the log and `chat-entrada.rml` for the input; the
messages are two, `avisos-centro.rml` for the centred notices and `mensajes.rml` for the old message area; the HUD's
notices are three, `estados.rml` for the status icons, `avisos-heroe.rml` for the arrows' count, the helper, the summon
and the worn items and `macro.rml` for the macro time; the slide banner is `marquesina.rml`; the chat bubbles over the
heads are `globos.rml` and the personal shops' signs `carteles.rml`; the damage numbers over the world are
`danio.rml`; the chaos box is `caos.rml` and the vault lock's keypad `teclado.rml`; the pet trainer is `entrenador.rml`
and `entrenador-caja.rml`), and the style sheets, fonts and art its documents
name. A skin may bring only some windows: the others, and any that fails to load, come from season1, the original's
look, drawn with its own elements (`mu-img`, `mu-text`, `mu-rect`, the bar's `mu-number` and `mu-help`, the damage
numbers' `mu-glyphs`, the siege minimap's `mu-dots`, and the front end's `mu-button`) and the art of the game's `Data/Interface`. A player's build carries season1 and its chosen skin
inside the executable, without these notes.

A skin's dialog document (`dialogo-*.rml`) links the shared style sheet as `../season1/dialogo.rcss` and, the boxes and
the questions, the frame's template as `../season1/marco-caja.rml` (`marco-caja.rml` has its own style and links no
sheet): a bare name is looked for in the skin's own folder only, and the whole document then comes from season1. A skin's
own frame is a template of another name (a template's name is global).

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

`columns="<first> <width>"` on a `mu-text` shows that part of the text: from its pixel column `first` (a negative one
leaves that many background columns first, as a centered text has) over `width` pixel columns. Both are whole numbers
(another value is warned about once and ignored), in the pixels of the window's canvas and not in reference units, and
they are the game font's own columns, the ones the original measured for that text. It wins over `box` and `align`.
With `mu-letter-size`, a skin's own letters show only those columns, so letters larger than the game's are cut at them:
a skin that resizes its letters uses `box` or `align` instead, or sizes its text by its own width.

Four more `mu-text` modes are shared by the character, chat and dialogs families (one empty value is "not set"; a
value that does not read is warned about once and ignored). Where an element sets more than one, one wins, in this
order: `boxed`, `clip-left`, `columns`, `box`, `left-box`, `align`.

- `align="end"` (0x554180's mode 4): the text ends at the element's `left`, as the drawer measures it. An empty text
  draws nothing. The pet raven's name (character family), the helper's and the summons' names (chat).
- `left-box="<columns>"` (0x467060's mode 1): a box of that many reference columns from the `left` (area pixels in a
  window of them), with its background whole; a text wider than the box shows its end. An empty text measures as "0".
  The character's lines and the pet's columns (character family).
- `clip-left="<x>"` (0x467060's mode 6): the game's x. With a negative x the text shifts that many columns and draws from
  the element's `left`, read in the window's units like every other mode's, with cx + x columns. With 0 or more the
  mode is not set: the element draws exactly as without it, in whatever other mode it has. The slide banner (chat
  family).
- `boxed="<width> <rows>"`, with `prefix-columns="<n>"`, `prefix-color="aabbggrr"` and `clamp-y="0|1"` (0x553e50 and
  0x554000): one line of a bubble or a shop sign, in a box of that many columns and rows at `left` and `top` in the
  window's units: area pixels as they are in a window of them, reference units scaled to pixels as a label's `left` is. An empty text draws the
  background alone. It draws in the game's letters, with or without `mu-letter-size`. The bubbles and shop signs (chat
  and dialogs families).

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
the window's size; the zones `grid` (the 8 x 8 cells), `equipment` (index = slot, 0 to 11), `close`, `repair`, `shop`
and `setLabel` are the places its steps and helps read, from the corner. A skin that moves the grid moves its clicks,
its 3D items and its numbers. The art of a cell or a slot takes the colour of its warning from the attribute `mark`, in
words (`normal`, `gris`, `encima`, `rechazada`, `joya`, `gastada`, `muy-gastada`, `casi-rota`, `rota`) that
`celdas.rcss` colours with `[mark=gastada] { mu-tint: ...; }`; the same sheet places a grid's cells (8 columns, up to
15 rows of 20), for every window with a grid. An own `inventario.rml` that links `../season1/inventario.rcss` must link
`../season1/celdas.rcss` too. The zen's amount is not coloured by the style sheet: its colour
is baked into the text's pixels, so the document picks it from `zenKind` (`poco`, `cien-mil`, `millon`, `diez-millones`)
in `data-attr-text-color`, and a skin recolours the zen in its RML. `mu-tint` takes `#rrggbbaa`, a name, or three or
four floats (`mu-tint: 0.8 0.7 0 1`) for the colours a byte cannot hold: the ported 2D's 0.7 and 0.1 are not.

The numbers of every other grid (the shop's, the trade's, the vault's, the chaos box's, the personal shops' and the
trainer's) are one document, `grillas-numeros.rml`, drawn after the inventory's at stage 28. It has no zone: its list
`numbers` gives each number its `left` and `top` on the right canvas, so a moved grid moves its numbers.

The NPC shop is `tienda.rml` (model `shop`), with `tienda.rcss` and `celdas.rcss`. Its zones are `window` (the window's
corner and size) and, from that corner, `grid`, `sell-area` (where a dropped item is sold, wider and taller than the
grid), `buy`, `sell`, `repair` and `repair-all`. The repair-all price stands where season1's document puts it, apart from
the button. A skin that moves a zone moves its click, its 3D items and its numbers; without a zone the original's box
stays. Its cross is the inventory's.

The warehouse is `baul.rml` (model `vault`), with `baul.rcss` and `celdas.rcss`; its zones are `window` and, from that
corner, `grid`, `deposit`, `withdraw` and `lock`, and its cross is the inventory's too. Window 0x2000 is `acuerdo.rml`
(model `agreement`), with `acuerdo.rcss`; its zones are `window`, `checkbox`, `accept`, `back` and `close` (nothing is
drawn where it closes). The zen, the fee and window 0x2000's words stand where season1's documents put them, apart from
the zones.

The trade is `comercio.rml` (model `trade`), with `comercio.rcss` and `celdas.rcss`. Its zones are `window` and, from
that corner, `other-grid`, `own-grid`, `money`, `ok` and `close`. `guilds` is drawn to the left of the window, a mark
(`game:<slot>`, painted by the game) and a name for each entry. The arrow takes its exact top from `arrowTop`, and the
warning's colour is `pulse + '0000d2'`. An OK that waits is red (`[ok="esperando"]` in `comercio.rcss`). Its texts stand
where the document puts them, apart from the zones; its helps are plain texts.

The chaos box is `caos.rml` (model `chaosBox`), with `caos.rcss` and `celdas.rcss`. Its zones are `window` and, from that
corner, `grid` and `mix`. `taxed` shows the tax and its background, `nameKind` and `rateKind` pick the styles of the
mix's name and rate, and `warnings` is the list of warnings, each with its `row`. Its cross is the inventory's.

The keypad of the warehouse's lock is `teclado.rml` (model `keypad`), with `teclado.rcss`. Its zones are `key` (one for
each of the eleven keys, by its index), `ok` and `cancel`, all places on the screen. A key's `look` (`normal`,
`encima`, `apretada`) picks its tint, which its digit takes too. The bar under the typed digits is placed by the game.

The pet trainer is two documents with `entrenador.rcss`: `entrenador.rml` (model `trainer`) draws the menu and the
recovery, and `entrenador-caja.rml` (model `trainerBox`, with `celdas.rcss`) its box. Its zones are places on the screen:
`window`, `menu-button` (0 to 2), `recovery-button` (0 and 1), `close` and `close-help` in the first; `window`, `grid`,
`mix` and `close` in the box. A button's frame, texts and zone share a class (`menu-0`, `recovery-0`), which one rule
moves. The third menu button is drawn by nothing and its press only spends the click: a skin that does not name it has
no third button. The cross is clicked one unit to the left of its art, as in the original: `close` is where it is
clicked and `close-help` where its help comes.

The personal shops' window, the own and another's, is `tienda-personal.rml` (model `personalShop`), with
`tienda-personal.rcss` and `celdas.rcss`. Its zones are `window` and, from that corner, `grid`, `open`, `close` and
`title`; the shop's title and each button are one element, which a skin moves whole. `own` shows the strip (as tall as
`statusHeight`) and the two buttons, `linesShown` the lines, and the warnings' colour is `pulse + '0000d2'`. The cells
are drawn with no blend (`mode="opaque"`), and so is the title's background in the own shop.

The real client showed 0 px of difference against the `Main` before the deletion in 13 states of the shop, the
warehouse, window 0x2000 and the grids' numbers, on OpenGL and SDL GPU, at 1024 x 768 and 1920 x 1080.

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

The character window takes no input either. `personaje.rml` draws at the HUD's stage 18, on the right canvas, at its
turn after the party's and before the inventory's, with `personaje.rcss`. Its zones are `personaje` (the wrapper: its
left and top are the corner the game keeps, its width and height the window's), `punto` (index = 0 to 4, the stat
buttons; the fifth, the Dark Lord's) and `cerrar`, the places the step clicks. Its kinds are words: the name, the class
and the server take `pkLevel` (`nivel-0` to `nivel-5`, `nivel-otro`), a stat is `base` or `sumado` (the items add to it),
the damage line `normal` or `resaltado` and a stat button `normal` or `apretado`; `personaje.rcss` colours them with
`mu-text-color`. The class and the server cross-fade with alphas the game gives whole, which may pass 1.

The party, the commands and the duel take no input either. `grupo-vida.rml` draws at the HUD's stage 3, `grupo.rml` or
`grupo-lista.rml` (the party open or closed) and `comandos.rml` at stage 18, `duelo-marcador.rml` at stage 14 on the
Hud canvas's top, and `duelo.rml` where the request was drawn; the party's and the commands' on the right canvas. All
six share `grupo.rcss`. The party's wrapper is the zone `party` (its left and top are the corner the game keeps, its
width and height the window's size) and the commands' is `commands`; both name the places the steps read, from the
corner: `close` in both, `kick` (index = the member's slot, 0 to 4) in the party and `command` (index = 1 to 11) in the
commands. `duelo.rml` names `duelo` (the box), `si` and `no`, on the Hud canvas. A skin that moves a kick or a command
button moves its click. A member's name takes its `kind` in words (`lider`, `normal`), a command's name its `kind`
(`normal`, `elegido`, `encima`, `apretado`, the click pending), and the card at the mouse its `kind` (`listo`,
`no-listo`) in `data-attr-*`, because the colours of a text are baked into its pixels and live in the RML. `contracts.md`
lists the fields and the lists' records. A bar's life, a member's life and the list's measures are exact floats: the
game keeps the original's, and a skin that moves a bar must move it with a rule, not with arithmetic on them.

The chat takes no input. `chat.rml` draws at the HUD's stage 17, on the left canvas with the log in its window and on
the screen's left top out of it, and `chat-entrada.rml` at stage 22, on the Hud canvas; both use `chat.rcss`. The log's
corner is the game's, so `chat.rml` places its pieces from the view's `x`, `frameY`, `width` and `height`, and names the
boxes the clicks read: `upArrow`, `downArrow`, `track` (the bar's column, its left), `topEdge`, `resize` (the rectangle
that counts as over the log), `buttonsArea` (where the buttons appear) and `button` (index 0 to 2). A skin that moves one
moves its click and its highlight under the mouse, from the edge it hangs from; a moved piece is clicked over its whole
box, also out of `resize`, over the frame or, for a button, above the height where the buttons leave. A button moved
out of the strip they leave from (above y 416) needs `buttonsArea` to reach it: there they leave unless the mouse is in
that area or on one of them, so on the way up to a button that the area does not reach they are gone. `chatLog` only
names the frame's box, and the help of a button is drawn where the document puts its `mu-help`. `chat-entrada.rml` names
`messageField` and `whisperField`, the two fields' rectangles: a chat opened with Enter reads the original's until its
first draw. The colours of a row's kind are baked into its pixels, so they live in `chat.rml`'s `data-attr-text-color`
and `data-attr-background` (`contracts.md` lists the kinds).

The log wraps at words: a long message takes as many rows as it needs, cut at its spaces (a word wider than a row is
cut where it stops fitting), and nothing of it is lost. The game makes the rows; a skin only draws them.

The messages take no input and have no zones: the game places every row (the right click on one reads the width the
game measured). `avisos-centro.rml` draws the centred notices, on the Hud canvas in the game and the center one at the
front end, and `mensajes.rml` the old message area, from the screen's left top in the game (with the chat log in its
window) and on the left canvas at the front end; both bind the model `messages` and use `avisos.rcss`. A skin restyles
them; the colours of a notice's or a row's kind live in their `data-attr-text-color` and `data-attr-background`.

The notices take no input. `estados.rml`, `avisos-heroe.rml` and `macro.rml` bind the model `heroNotices` and
`marquesina.rml` binds `slides`; all use `avisos.rcss`. The only zone is `icon` of `estados.rml` (index: the slot
shown, 0 to 7): the hover over a status icon is asked there, so a skin that moves an icon moves its help (the help box
itself is drawn by the game). `ink`, `summonInk` and `macroInk` are the colours the batch held before, which tint the
icons and texts. A skin restyles these documents; where each warning goes is the game's (`contracts.md` lists the
fields).

The bubbles and the signs take no input: the game places every box, after its overlap pass, and reads the right click
on a bubble from the same places. `globos.rml` binds the model `bubbles` and `carteles.rml` binds `shopSigns`; both use
`globos.rcss`. Each bubble or sign has one element at its place (`places`, one for each, apart from the boxes so that a
moving head runs two expressions) and its boxes inside (a line, or a shop's header and title) at places from it. A skin
moves a whole bubble or sign with a rule for `.globo` or `.cartel` (`left` and `top` in dp); the right click stays where
the game placed the bubble. The colours of a box's kind live in
their `data-attr-text-color` and `data-attr-background` (`contracts.md` lists the kinds). `ink` and `mode` of
`shopSigns` are the colour and the blend the batch held before the signs.

The guild's four windows are `guerra.rml` (the war score, on the Hud canvas), `gremio.rml` (the guild window, on the right
canvas), `gremio-crear.rml` (the guild master's window, where a guild is created and its mark drawn, on the right canvas)
and `gremio-cargos.rml` (the positions' dialog), all with `gremio.rcss`. Their zones are `guild` (the guild window's
wrapper: its left and top are the corner the game keeps, its width and height the window's size), `guildMaster` (the
same for the guild master's), `positions`, and the places the steps read, from the corner: `close`, `tab` (index 0 to 2),
`members`, `notice`, `unions`, `memberButton` (0 to 2), `leave`, `unionLeave`, `unionKick`, `create`, `mark`, `next`,
`back`, `nameField`, `grid`, `palette`, `assistant`, `battleMaster`, `ok` and `cancel`; a zone's size is the control's.
The two windows' `close` zones do not clash: a zone is looked up in its own document. A row's `kind` is `elegida`,
`elegida-con-teclas` or empty, and the band of the chosen row of the guild's lists is 0.5 (see `contracts.md`). The
three templates the guild uses, `s1-boton` (a button), `s1-caja` (a framed box) and `s1-barra-lista` (a list's scroll
bar), live in `boton-viejo.rml`, `caja-vieja.rml` and `lista-vieja.rml`; **a template's name is global** (RmlUi keeps one
per name and the last one loaded wins), so a skin that brings its own must give it another name.

The old windows (the friends window, the add-a-friend box, the message boxes, the chats, the letters, the window list and
the bar's friends icons) are documents too, one for each kind, over one model `oldWindows`: `marco.rml` (a bare frame),
`caja.rml` (the message boxes), `agregar-amigo.rml`, `lista-ventanas.rml` and `amigos-barra.rml` (the bar's friends
icons, between the bar's layers), `amigos.rml` (the friends window with its three tabs), `charla.rml` (the chat),
`carta-leer.rml` and `carta-escribir.rml` (the letters) and `carta-retrato.rml` (the 2D pieces of their portrait: the
empty frame and the help icon, drawn after the 3D character; its zone `help` is where the click on the icon goes, at its
place from the portrait's corner); `barra-vieja.rml` is the template `s1-barra-vieja`, the list bar
the old windows share. It is not `s1-barra-lista` (the guild's, `lista-vieja.rml`) because the two bars are not the same
drawing: the guild's has the box under the bar and draws every piece in one blend, and the old windows' has no box and
each piece in the blend the batch had then (`mode`, `edgeMode`, `thumbMode`, which the game works out), so merging them
would give the guild's fields a box flag and three modes to carry for nothing. A skin that restyles scroll bars edits
both. The game places these windows (the player drags and resizes them, and the game puts their children), so the documents draw
at the places the model gives, in whole reference units from the screen's corner, and have no input and, `help` apart, no
zones: a skin restyles them and does not move a control inside them yet. The frame of every window is the template `s1-marco`
(`marco-viejo.rml`): the shadow, then the window's content, then the title bar, the border, the title with its buttons and
the resize grip, in the order the original draws them; its `frameMode` is the blend the content leaves the batch in, which
the title bar and the border are drawn in. The kinds are words: a title button is `normal`, `encima` or `apretado`, and a
window that is not the top one is `apagada`; a row's band is `elegida` or `elegida-con-teclas`, a chat line `sistema` or
`miembro`, a letter `leida` or `nueva`, and a stripe of the window list `elegida` or `en-espera` (contracts.md lists
them). A skin cannot yet move the pieces inside a window, and the batch's state after a window (its blend, its alpha
test) is the game's, not the document's. A template's name is global: a skin that brings its own frame names it
differently.

The tooltips and the helps (every box of 0x5af090) are four documents over one template, `s1-ayuda` (`caja-ayuda.rml`),
and one sheet, `ayudas.rcss`, so one edit changes them all: `ayuda-objeto.rml` (the item's, the repair's, the pets' and
the sale's tooltip, model `itemTooltip`), `ayuda-habilidad.rml` (a skill's, a raven order's and a status icon's,
`skillTooltip`), `ayuda-conjunto.rml` (the set window and the set's label, `setTooltip`) and `ayudas.rml` (F1's helps,
the item help and the letter portrait's help, `helps`). The game measures and places each box; the documents draw it
where the model says, have no zones and take no input. A line's colour is its `kind`, a word (`contracts.md` lists the
eleven), which `ayudas.rcss` paints. The template puts the whole box inside `<div class="ayuda-caja">`: a skin
moves it with a rule in its sheet (`.ayuda-caja { left: 30dp; }`, only `left` and `top` in `dp`). `<mu-frame edge="r g b a" fill="r g b a">` is the box's frame: four edges of one unit around the element's `left`
and `top` (rounded to whole units) and its exact `width` and `height`, and its background; without `edge` and `fill`,
the original's black and 0.8 black. `mode` and `canvas` are those of the other elements.
The game's drawing of these boxes is deleted; `test_item_tooltip_pixels`, `test_skill_tooltip_pixels` and
`test_help_pixels` compare the documents with its recorded vertices, and the real client's captures showed 0 px of
difference in 15 states, on OpenGL and SDL GPU, at 1024 x 768 and 1920 x 1080.

The Esc menu and the notices (the dialogs' OKs, the yes/no questions, the number and money boxes) are two documents,
`dialogo-menu.rml` and `dialogo-aviso.rml`, over one model `dialogs`, with `dialogo.rcss`; they are drawn at the point of
the HUD's frame where the dialogs were, on the Hud canvas, and take no input: the game keeps every press. The places are
the documents' (the frame at (213, 60), the OK at (284, 98), the menu's rows every 30), and the state of each button, the
texts and the EDIT come from the model. A skin that moves a button moves its zones with it (`mu-zone`, contracts.md),
and the game lights it and takes the press there, from the dialog's first draw; the texts stay where the game puts them
and the money box has no button.

The message boxes (the paged help, an NPC's answers and the event boxes) are `dialogo-caja.rml` and the yes/no warnings,
the personal shop's box and the confirm box `dialogo-pregunta.rml`, over the same model and style sheet. Their frame is
the template `s1-marco-caja` (`marco-caja.rml`), its pieces placed by the model (`dialogFrame`), and their buttons stand
where the model says (`dialogButtons`). The texts' tints by kind, 0x8c's arrows' by state and 0x9a's yes without the
item are rules of `dialogo.rcss`, which a skin overrides. The zone `objeto` of `dialogo-pregunta.rml` is where the
dialog's 3D item stands: the game draws the item, and a skin moves the zone (from the dialog's first draw). Their
clicks come from their zones too, under the same rule: `boton` (a box's or a question's button), `aceptar` and `cancelar`
(the shop's box), `flecha` and `flecha-clic` (the arrows' light and press) and `respuesta` (an NPC's answers). The
zones `boton`, `respuesta`, `aceptar` and `cancelar` take both the light and the press.

A button of these two documents is a `.sitio` at the model's `x` and `y` with one `.dentro` inside, which holds its art,
its zone and 0xa8's text. An NPC's answer is one too (`.sitio.respuesta-sitio`), whose `.dentro` holds its zone and its
text. A skin moves the button or the answer with a rule on that one, and the click goes with it:

```css
.mensaje .sitio.aceptar .dentro { left: 20dp; }
```

The parent has the class `mensaje`, `advertencia`, `suerte` (0xa8), `tienda` or `confirmar`, and the button `aceptar`, `cancelar` or
`suerte`. Only `left` and `top` in dp place an element or a zone (its own and its parents'): never margin, padding,
`transform`, `right`, `bottom` or %. A record's number reaches a document as text, so an expression that adds to it
starts with `- 0` (`(button.x - 0 + 20) + 'dp'`).

The chaos box mode and the jewel mix are `dialogo-mezcla.rml`, over the same model, with the frame `s1-marco-caja`. The
game draws texts and buttons in one order, so the model gives them as pieces,
before and after the bundle list, whose bar is the guild's `s1-barra-lista` (`lista-vieja.rml`). A button's colour and
that of the texts after it are the rules on `tint` in `dialogo.rcss`, and the chosen bundle's veil is `.velo-fondo`.
The pieces are the template `s1-piezas-mezcla` (`piezas-mezcla.rml`). Never put a `<template>` inside a `data-for`:
nothing of it is drawn; put the `data-for` in the template and give it the list with `data-alias-…`.

Their clicks come from their zones, under the same rule as the other dialogs'. `modo` (the chaos box's two modes),
`joya` (the two jewels of the choice) and `paquete` (the three bundles) light a button where it is drawn, and
`modo-clic`, `joya-clic` and `paquete-clic` take the press where the original does, which is not the same box. `opcion`,
`joya-separar`, `aceptar`, `cancelar` and `cerrar` (the unmix's cancel while no jewel is chosen) do both. A button is a
`.sitio` with its zone as `zona` and its index as `indice`, and one `.dentro`; the bundle list, with its zone `lista`, is
`.lista .dentro`. The game counts the list's rows, bar and arrows from that zone's place:

```css
.sitio[zona="joya"][indice="1"] .dentro { left: 20dp; }
.lista .dentro { top: 10dp; }
```

One document draws the six dialogs, so a rule like these moves that zone in each one that has it. The parent has the
open dialog's word (`modo-mezcla`, `joyas-menu`, `joyas-eleccion`, `joyas-separar`, `joyas-espera` or
`joyas-resultado`) as its class, to move one dialog's piece alone:

```css
.joyas-menu .sitio[zona="cancelar"] .dentro { left: 30dp; }
```

The panels' dialog is `dialogo-paneles.rml`, over its own model (`panels`), with the old windows' button
(`boton-viejo.rml`). Its box is `.paneles-caja`, the plate behind the text field `.paneles-fondo`, and the timer
`#paneles-reloj-fondo` and `#paneles-reloj`. Each of its two buttons is a `.sitio` with one `.dentro`, which holds its
art and its zone `boton` (`mu-zone-index` 0 the OK, Yes or Confirm; 1 the No or Cancel). The `.sitio` has that number as
`indice`, so `.sitio[indice="0"] .dentro` moves the first button alone.

The /move window is `mover.rml`, over its own model (`move`), on the left canvas. Its backgrounds are `#mover-fondo`,
`#mover-cierre` and `.mover-encima` (the row under the mouse), and the colors of its texts are written in the document.
Each destination is a `.fila` with one `.dentro`, which holds its highlight, its texts and its zone `fila`; the close row
is two places of class `cierre` (the red bar with the zone `cerrar`, and, drawn after the rows, its text), so one rule
moves both.

Their clicks come from those zones, under the same rule as the other dialogs':

```css
.sitio .dentro { left: 20dp; }
.fila .dentro { top: 10dp; }
.cierre .dentro { left: 20dp; }
```

With these documents the real client showed 0 px of difference against the `Main` before the deletion in 11 states of
the dialogs and /move, two of them at 75 % interface size, on OpenGL and SDL GPU, at 1024 x 768 and 1920 x 1080.

The damage numbers are `danio.rml` (model `damage`), in screen pixels and inside the world: it is drawn after the last
model and before the scene ends, so a render scale below 100 % scales it with the world, and the game cuts it to the
world's viewport. Its one element is `<mu-glyphs src rect miss-rect mode data-attr-glyphs="glyphs">`: `rect` is the
digit 0 of the art in texels (each next digit is one width to the right) and `miss-rect` the word of a miss. The game
places each glyph and gives it its colour; a skin changes the art and the two rectangles. It is one element and not one
for each digit because of its cost: with the pool full an element each took several milliseconds of every frame. Without
any of `src`, `rect` or `miss-rect` it draws nothing and warns once.

The siege's minimap is `asedio-minimapa.rml`. Its dots are two `<mu-dots points="x y colour alpha ..." size="w h"
colors="r g b a ...">`, many untextured rectangles of one size in one element: each point is its place from the
element's `left` and `top` in reference units, the number of its colour among `colors` (from 0, four numbers a colour)
and what that colour's alpha is multiplied by. A point whose colour is not there is not drawn. `mode` and `canvas` are
those of the other elements. The game gives the points (`dotPoints`, `memberPoints`); a skin chooses the size and the
colours, and with `src="art.png"` each point is that art in its colour instead of a rectangle.

The mouse cursor is `cursor.rml` (model `cursor`), drawn last in the game, the login and the selection, and the banner
with the map's name is `cartel-del-mapa.rml` (model `mapBanner`). Neither takes a click. The cursor has one image for
each `kind` and six for the talk cursor's frames; a rule for `mu-img` resizes it (24 units high, its width from the
game). The banner is 166 x 90 screen pixels at any interface size. The real client showed 0 px of difference in 26
states of both, on OpenGL and SDL GPU, at 1024 x 768 and 1920 x 1080.

The labels over the world have their documents, `textos-del-mundo.rml` (the queued 3D texts), `nombres.rml` (the picked
monster's name and the floor items' names) and `barras-de-vida.rml` (the life stone's bars), all on the model
`worldLabels`, with their colors in `etiquetas.rcss`. The game draws the labels with them. The floor items' names are
one `mu-labels` element (`cache="labels"`): a `<span class="nombre-piso" kind="..."/>` child for each kind of name gives
its `mu-text-color`, `mu-background` and `mu-tint`. They match the ported drawing they replaced: every recorded state,
the art pixel for pixel offscreen, 0 px on OpenGL and on SDL GPU (lavapipe), at 1024 x 768 and 1920 x 1080.

The names over the world and the damage numbers look and answer in the real client as they did when the game drew them:
0 px over a black world, both backends, both sizes, and the same packets after the clicks. A gate's text and the life
stone's bars were not seen there.

## The documents

The canvas is where the game places the document. Places says who decides where its pieces go: `skin`, the document and
its sheets; `game`, the view, which gives `left` or `top` to some of them (`data-style-left`, `data-style-top`); `both`,
the view does, and the document has zones (`mu-zone`) that the clicks follow.

| File | Piece | Canvas | Model | Places |
| --- | --- | --- | --- | --- |
| `acuerdo.rml` | window 0x2000, the agreement | right | `agreement` | skin |
| `agregar-amigo.rml` | add-a-friend window | hud | `oldWindows` | game |
| `amigos-barra.rml` | the bar's friend icons | hud | `oldWindows` | game |
| `amigos.rml` | friends window | hud | `oldWindows` | game |
| `asedio-arma.rml` | siege weapon window | right | `asedio` | skin |
| `asedio-caza.rml` | castle hunting ground | right | `castillo` | both |
| `asedio-habilidad-ayuda.rml` | a siege skill's help | hud | `asedio` | skin |
| `asedio-habilidad.rml` | siege skill bar | hud | `asedio` | skin |
| `asedio-interruptores.rml` | switch holders | left | `asedio` | skin |
| `asedio-minimapa.rml` | siege minimap | right | `asedio` | both |
| `asedio-puerta.rml` | castle gate window | right | `asedio` | skin |
| `asedio-registro.rml` | castle registration | right | `castillo` | both |
| `asedio-reloj.rml` | siege clock | hud | `asedio` | game |
| `asedio-senior.rml` | Senior's window | right | `castillo` | both |
| `aviso.rml` | notices and yes/no questions | scene | `notice` | both |
| `avisos-centro.rml` | centred notices | center, hud | `messages` | game |
| `avisos-heroe.rml` | arrows count, helper, summon, worn items | right top | `heroNotices` | game |
| `ayuda-conjunto.rml` | set option window | right | `setTooltip` | game |
| `ayuda-habilidad.rml` | skill tooltip | hud | `skillTooltip` | game |
| `ayuda-objeto.rml` | item tooltip | right | `itemTooltip` | game |
| `ayudas.rml` | helps (F1, numbers, portrait) | hud | `helps` | game |
| `barra-entrada.rml` | login's bar | scene | `loginBar` | both |
| `barra-fondo.rml` | bar, back | hud | `bar` | skin |
| `barra-frente.rml` | bar, front | hud | `bar` | both |
| `barra-medidores.rml` | bar, gauges | hud | `bar` | both |
| `barra.rml` | bottom bar | hud | `bar` | skin |
| `barras-de-vida.rml` | life stone's bars | projected | `worldLabels` | game |
| `baul.rml` | warehouse | right | `vault` | skin |
| `caja.rml` | message window | hud | `oldWindows` | game |
| `caos.rml` | chaos box | right | `chaosBox` | skin |
| `cargando-mundo.rml` | world loading screen | center | `worldLoading` | skin |
| `cargando.rml` | loading screen | center | `loading` | skin |
| `carta-escribir.rml` | write a letter | hud | `oldWindows` | game |
| `carta-leer.rml` | read a letter | hud | `oldWindows` | game |
| `carta-retrato.rml` | the letter portrait's frame and icon | hud | `oldWindows` | both |
| `cartel-del-mapa.rml` | map name banner | hud | `mapBanner` | game |
| `carteles.rml` | personal shops' signs | projected | `shopSigns` | game |
| `castillo-de-sangre.rml` | Blood Castle entrance | right | `eventos` | both |
| `charla.rml` | chat window | hud | `oldWindows` | game |
| `chat-entrada.rml` | chat input | hud | `chatInput` | both |
| `chat.rml` | chat log | left, left top | `chatLog` | both |
| `comandos.rml` | commands window | right | `commands` | both |
| `comercio.rml` | trade | right | `trade` | both |
| `crear-fondo.rml` | create window's background | scene | `createBase` | skin |
| `crear.rml` | create a character | scene | `create` | both |
| `creditos.rml` | credits | center | `credits` | both |
| `crywolf-contrato.rml` | Crywolf contract question | hud | `crywolf` | both |
| `crywolf.rml` | Crywolf interface | hud | `crywolf` | both |
| `cursor.rml` | cursor | projected | `cursor` | game |
| `danio.rml` | damage numbers | stretch | `damage` | skin |
| `dialogo-aviso.rml` | dialog notices and questions | hud | `dialogs` | both |
| `dialogo-caja.rml` | message boxes | hud | `dialogs` | both |
| `dialogo-menu.rml` | Esc menu | hud | `dialogs` | both |
| `dialogo-mezcla.rml` | mix confirmation | hud | `dialogs` | both |
| `dialogo-paneles.rml` | panels dialog | hud | `panels` | both |
| `dialogo-pregunta.rml` | questions | hud | `dialogs` | both |
| `duelo-marcador.rml` | duel score | hud | `duel` | game |
| `duelo.rml` | duel request | hud | `duel` | skin |
| `entrada-textos.rml` | login screen's texts | center | `loginTexts` | game |
| `entrada.rml` | login window | scene | `login` | both |
| `entrenador-caja.rml` | pet trainer's box | right | `trainerBox` | skin |
| `entrenador.rml` | pet trainer, menu and recovery | right | `trainer` | skin |
| `estados.rml` | status icons | left top | `heroNotices` | both |
| `evento-cuenta.rml` | event countdown | left | `avisos` | skin |
| `evento-puntos.rml` | castle points | hud | `avisos` | game |
| `evento-tiempo.rml` | event time and war outcome | hud | `avisos` | both |
| `fichas.rml` | chips' window | right | `eventos` | both |
| `globos-seleccion.rml` | selection's balloons | projected | `balloons` | game |
| `globos.rml` | chat bubbles | projected | `bubbles` | game |
| `gremio-cargos.rml` | guild ranks | hud | `guild` | both |
| `gremio-crear.rml` | create a guild | right | `guild` | both |
| `gremio.rml` | guild window | right | `guild` | both |
| `grillas-numeros.rml` | numbers of the other grids | right | `gridNumbers` | game |
| `grupo-lista.rml` | party list | right | `party` | game |
| `grupo-vida.rml` | party life bars | right | `party` | game |
| `grupo.rml` | party window | right | `party` | both |
| `guerra.rml` | guild war score | hud | `guild` | game |
| `inventario-numeros.rml` | inventory's numbers | right | `inventory` | game |
| `inventario.rml` | inventory | right | `inventory` | skin |
| `lista-ventanas.rml` | window list | hud | `oldWindows` | game |
| `macro.rml` | macro time | hud | `heroNotices` | game |
| `mantener.rml` | keep the new screen? | hud | `keepScreen` | skin |
| `marco.rml` | old windows' frame | hud | `oldWindows` | game |
| `marquesina.rml` | slide banner | hud | `slides` | game |
| `mascota-cuervo.rml` | raven's label | right top | `pet` | game |
| `mascota.rml` | pet window | right | `pet` | both |
| `mensajes.rml` | old message area | left, left top | `messages` | game |
| `menu.rml` | front end's Esc menu | scene | `menu` | both |
| `misiones.rml` | quest window | right | `quest` | both |
| `mover.rml` | /move window | left | `move` | both |
| `nombres.rml` | monster and floor item names | projected | `worldLabels` | game |
| `opciones.rml` | options panel | hud | `options` | game |
| `personaje.rml` | character window | right | `character` | skin |
| `plaza-del-diablo.rml` | Devil Square entrance | right | `eventos` | both |
| `seleccion.rml` | character selection | scene | `selection` | both |
| `servidores.rml` | server list | scene | `servers` | both |
| `teclado.rml` | vault lock's keypad | hud | `keypad` | both |
| `textos-del-mundo.rml` | queued 3D texts | projected | `worldLabels` | game |
| `tienda-personal.rml` | personal shop | right | `personalShop` | skin |
| `tienda.rml` | NPC shop | right | `shop` | skin |

## The event windows and the castle's

Devil Square's and Blood Castle's entrances are `plaza-del-diablo.rml` and `castillo-de-sangre.rml`, the chips' window
is `fichas.rml` (with `eventos.rcss`), and the castle's registration and hunting ground are `asedio-registro.rml` and
`asedio-caza.rml` (with `asedio.rcss`). Their clicks come from their zones.

Senior's window of the castle is `asedio-senior.rml`. Its clicks come from its zones, and so does the craft: the page
moves the window to the left, and the chaos box's cells follow `grilla`. The art is pixel for pixel offscreen, 0 px on
OpenGL and SDL GPU (lavapipe), at 1024 × 768 and 1920 × 1080, for every recorded state; the texts are compared vertex by
vertex.

The event windows and the castle's registration and hunt look and answer in the real client as they did when the game
drew them: 0 px in 34 states, both backends, both sizes. So do the trade (9 states), the personal shops (5) and Senior's
window (12).
