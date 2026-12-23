# ejemplo

Piel de muestra: rediseña la barra de abajo (`barra.rcss`), las ventanas de amigos, el chat y las cartas
(`amigos.rcss`), el inventario (`inventario.rcss`) y la ventana del personaje (`personaje.rcss`). Las demás ventanas
salen de season1.
Para hacer la tuya, copiá esta carpeta con otro nombre (`mia`) y probala con `--skin mia`
(o armá el juego con `-DMU_SKIN=mia`). La guía está en `Client/assets/Interface/README.md`.

Las ventanas de amigos comparten tres moldes: `marco-ventana.rml` (el marco con su título), `boton-ventana.rml` y
`lista-barra.rml` (la barra de una lista). El lugar de cada cosa lo da el juego; la piel cambia cómo se ve.
Lo que el jugador escribe en un campo sale con la letra del juego, porque el cursor se mide con ella.

La ventana del personaje (`personaje.rml` y `personaje.rcss`) también es de esta piel. Sus `+` y su cruz están en
otros lugares que en season1: el clic va con la zona, así que cada dibujo se mueve junto con la suya. Los botones de
misiones y de mascota los dibujan esas ventanas encima, y por eso no cambian de lugar.

Letras: LatoLatin, SIL OFL 1.1 (ver `LICENSE.txt`). Los PNG son dibujados para esta piel con
`docs/superpowers/mockups/skin-ejemplo/export.js`; los del inventario están en `export-inventario.js`.
Lo que se ve apagado en cada caja vacía del equipo (`inventario-espada.png`, `inventario-casco.png` y las otras nueve) no es
un dibujo: son objetos del juego tal como los dibuja el cliente, pasados a gris, a 4 píxeles por `dp`.
