# season1

A skin folder holds one document per window, named after it (`opciones.rml` is the options panel, `mantener.rml` the
question it asks after a new screen), and the style sheets, fonts and art its documents name. A skin may bring only
some windows: the others, and any that fails to load, come from season1, the original's look, drawn with its own
elements (`mu-img`, `mu-text`, `mu-rect`, and the bar's `mu-number` and `mu-help`) and the art of the game's
`Data/Interface`. A player's build carries season1
and its chosen skin inside the executable, without these notes.

A `mu-text` draws the game's letters at the original's size. The style property `mu-letter-size: <number>` asks for
larger or smaller ones: the game's font ([Video] FontFile) rasterized at that em, in reference units that grow with the
windows' scale like the rest of the window. It is inherited, so a window can set it once.
