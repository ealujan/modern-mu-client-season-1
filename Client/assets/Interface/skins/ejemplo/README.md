# ejemplo

Piel de muestra: rediseña la barra de abajo (`barra.rcss`), las ventanas de amigos, el chat y las cartas
(`amigos.rcss`), el inventario (`inventario.rcss`), las ventanas del personaje (`personaje.rcss`), de misiones
(`misiones.rcss`) y de mascota (`mascota.rcss`), la del grupo (`grupo.rcss`), la de comandos (`comandos.rcss`) y las del
gremio (`gremio.rcss`), los mensajes del juego (`mensajes.rcss` y `chat.rcss`), los textos sobre el mundo: los nombres,
los globos y los carteles de tienda (`mundo.rcss`), los objetos del piso y las barras de vida (`etiquetas.rcss`), los
diálogos (`dialogo.rcss`), las opciones (`opciones.rcss`), la lista de mapas (`mover.rcss`), la entrada al juego
(`portada.rcss`), las pantallas de carga (`cargando.rcss`) y el cursor del mouse (`cursor.rcss`). Los números de daño y
las demás ventanas salen de season1. Las del personaje, de misiones y de mascota van juntas: en tu copia, dejalas o
borralas las tres.
Para hacer la tuya, copiá esta carpeta con otro nombre (`mia`) y probala con `--skin mia`
(o armá el juego con `-DMU_SKIN=mia`). La guía está en `Client/assets/Interface/README.md`.

Las ventanas de amigos comparten tres moldes: `marco-ventana.rml` (el marco con su título), `boton-ventana.rml` y
`lista-barra.rml` (la barra de una lista). El lugar de cada cosa lo da el juego; la piel cambia cómo se ve.
Lo que el jugador escribe, en todos los campos de esta piel, sale con su letra: el `letters` de cada `<mu-edit>` da el
tamaño, y `color` y `caret-color` los colores. En el texto de una carta los renglones los corta el juego, así que uno
muy ancho sale un poco más chico para no pisar la barra.

La ventana del personaje (`personaje.rml` y `personaje.rcss`) también es de esta piel. Sus `+` y su cruz están en
otros lugares que en season1: el clic va con la zona, así que cada dibujo se mueve junto con la suya.

Las ventanas de misiones (`misiones.rml` y `misiones.rcss`) y de mascota (`mascota.rml`, `mascota-cuervo.rml` y
`mascota.rcss`) dibujan también sus dos botones, al pie de la del personaje: la zona `boton` de cada una dice dónde. En
el diálogo de una misión la cruz está abajo, porque ahí el juego toma para las respuestas cualquier clic que caiga más
arriba de la última. Sus PNG salen de `export-mision.js` y `export-mascota.js`.

La ventana del grupo (`grupo.rml`) tiene un lugar para cada uno de los cinco miembros. La cruz de cada uno toma el clic
en su zona `kick`. Los números de la vida los escribe el juego; el ancho de la barra sale de `life`, que va de 0 a 90.
"Líder" y "Lugar libre" son palabras de la piel. Con ella van la lista de la derecha (`grupo-lista.rml`), que el juego
dibuja con la ventana cerrada, y la vida sobre la cabeza de cada miembro (`grupo-vida.rml`). En la lista, un nombre de
diez letras muy anchas se corta con puntos: ese renglón mide 50 `dp` y su lugar lo pone el juego. El dibujo de la
ventana sin grupo (`grupo-emblema.png`) sale de `export-grupo.js`.

La ventana de comandos (`comandos.rml`) tiene los once comandos en el orden del juego, separados en cuatro grupos. El
lugar de cada uno está en `comandos.rcss`, por su número: la misma regla ubica el dibujo y la zona, así que se mueven
juntos. Al pie salen el jugador que está bajo el mouse y, si el comando no va para él, el motivo. Las dos indicaciones
del pie (cómo elegir un comando y cómo mandarlo) son palabras de la piel.

Las ventanas del gremio son cuatro: la del gremio con sus tres pestañas (`gremio.rml`), la que lo crea o le cambia la
marca (`gremio-crear.rml`), la que da un cargo (`gremio-cargos.rml`) y los puntos de una guerra (`guerra.rml`).
Hay medidas que son del juego y no se cambian en la hoja:

- un renglón de una lista mide 13 `dp` de alto: 18 renglones de miembros y 6 del anuncio y de la alianza;
- las zonas de los miembros y del anuncio cuelgan de su borde de abajo: su `top` es ese borde y no el de arriba. La de
  la alianza va por el de arriba;
- la zona del anuncio mide 100 `dp` de alto, porque el juego ubica con ese alto la lista de la alianza;
- las celdas de la marca miden 15 `dp` y las de los colores 20.

La primera pestaña y la última dicen lo que dice tu `Text.bmd`: el título de la ventana y el nombre de la alianza. Son
palabras de la piel la del medio ("Miembros", porque "Miembro del gremio" no entra en un tercio de la ventana), los
cargos de la lista (Maestro, Asistente, Batalla), "Sin alianza", "Gremio elegido" y "Quitar de la alianza": ese botón no
tiene nombre en `Text.bmd`, y la pregunta que abre no dice a qué gremio, así que la línea de arriba lo dice. Esa línea
sale de las filas a la vista: si la fila elegida se desplaza fuera de la lista, el nombre desaparece, pero el botón
sigue quitando a ese gremio. Para otro idioma, cambialas en `gremio.rml`. El botón para salir de la alianza o deshacerla
es más angosto que los demás y va en rojo: para un gremio que no es el principal, sale al hacer clic, sin preguntar. La
línea "Fecha de creación del gremio" no está, porque el juego la escribe sin ninguna fecha. El escudo
(`gremio-emblema.png`) sale de `export-grupo.js`. Los puntos de la guerra cuelgan del borde de arriba de la pantalla, y
eso lo hacen solo los elementos de season1 (`canvas="hud-top"`): el escudo es un `mu-img`, y los puntos y el nombre un
`mu-names`, con la letra de la piel.

Los diálogos son seis documentos con una sola hoja, `dialogo.rcss`: el menú de Esc (`dialogo-menu.rml`), los avisos
con su campo (`dialogo-aviso.rml`), los mensajes, las respuestas de un NPC y los resultados de los eventos
(`dialogo-caja.rml`), las preguntas (`dialogo-pregunta.rml`), las mezclas (`dialogo-mezcla.rml`) y el que se abre sobre
los paneles (`dialogo-paneles.rml`). `marco-caja.rml` hace un solo panel con las piezas del marco del juego. Los
renglones de cada diálogo van uno debajo del otro en el medio de su lugar, así que uno largo sigue en el renglón de
abajo sin pisar nada. "Aceptar" y "Cancelar" son palabras de la piel, porque en season1 están dibujadas en el botón.

Las opciones (`opciones.rml`) y la pregunta que sale al cambiar la pantalla (`mantener.rml`) comparten `opciones.rcss`.
Estos dos documentos toman el mouse ellos mismos, sin zonas: un control responde donde está dibujado. Las perillas y los
interruptores salen de `export-menu.js`.

La lista de mapas (`mover.rml`) tiene un renglón por mapa. El ancho y el alto de la ventana y el alto de un renglón los
da el juego y cambian con la pantalla, así que las columnas y el botón se miden con ellos. Un mapa al que el héroe no
puede ir sale apagado, con lo que le falta en rojo.

La entrada al juego son once documentos con una sola hoja, `portada.rcss`. En el login: los servidores
(`servidores.rml`), la cuenta y la clave (`entrada.rml`), los botones de abajo (`barra-entrada.rml`), los textos del pie
(`entrada-textos.rml`), los créditos (`creditos.rml`), el menú de Esc (`menu.rml`) y los avisos (`aviso.rml`). En la
elección de personaje, donde salen también los dos últimos: los botones de abajo (`seleccion.rml`), la placa sobre cada
personaje (`globos-seleccion.rml`) y la creación (`crear.rml`, sobre el 3D de la clase, y `crear-fondo.rml`, abajo).

- Acá un `dp` es un píxel de una pantalla de unos 1024 x 768 y no una unidad de 640 x 480: por eso los PNG van a `2.5x`
  y no a `4x`. En `entrada-textos.rml` sí es una unidad de 640 x 480.
- Un botón mide 32 `dp` de alto, como los del inventario en la pantalla. El principal de cada pantalla ("Conectar", el
  "Aceptar" de la cuenta y el de la creación) lleva la clase `principal` y un `<div class="oro">` adentro: es de oro
  macizo mientras se puede apretar y se apaga como cualquiera cuando no.
- La ventana de los servidores crece con lo que tiene: una columna o dos de grupos y una o dos de servidores, más
  angostas si son dos (`en-dos`). La línea de oro abajo de cada servidor es su carga, y un servidor sin PVP va en verde.
- El 3D de la clase va donde diga la zona `vista` de `crear.rml`: `#fondo-vista` es su hueco en `crear-fondo.rml` y
  tiene que medir lo mismo. Lo que el juego dice de la clase sale sobre el pie del 3D, solo si `Text.bmd` lo trae.
- La clase elegida lleva el filo de oro, también la que la cuenta todavía no puede crear, con el nombre más apagado.
- La placa de cada personaje es tan ancha como su texto y crece hacia arriba.
- Los cuatro números de una clase son su fuerza, agilidad, vitalidad y energía (y el comando del Dark Lord). El juego
  los nombra con textos de `Text.bmd` que pueden estar vacíos: en ese caso el nombre lo pone la piel. Son también
  palabras de la piel "Servidores", "Crear personaje", "Nombre" y las de los botones que en season1 están dibujadas.
- La pregunta al borrar un personaje y la del código también las hace la piel si `Text.bmd` las trae vacías (1712 y
  1713). Los avisos de un solo botón no dicen cuál son, así que uno sin texto en `Text.bmd` sale en blanco: el nombre
  prohibido (1715), el personaje que no se pudo crear (1716), el que se borró (1714) y el de nivel alto (1711).
- El logo de la escena y las ilustraciones de los créditos son los del juego.

Las pantallas de carga (`cargando.rml`, al abrir el juego, y `cargando-mundo.rml`, al entrar al mundo) comparten
`cargando.rcss`: un fondo oscuro con una luz en el medio (`carga-fondo.png`), que tapa la pantalla entera, el logo del
juego y, en la primera, la barra, porque de la segunda el juego no dice cuánto falta. El logo no es un PNG de la piel: son
los dos dibujos con que el juego arma el del login (`Data/Logo/logo.jpg` y su halo, `logo2.jpg`). Van sobre negro, así que
se suman al fondo (`mode="additive"`), y el halo tiñe de oro la letra: con otro `tint` cambia cuánto. El fondo sale de
`python docs/superpowers/mockups/skin-ejemplo/carga.py <tu piel>` (Pillow y numpy).

Los mensajes del juego y la entrada del chat son cinco archivos. Los cuatro primeros comparten `mensajes.rcss`, y el
registro y la entrada, además, `chat.rcss`:

- `chat.rml`, el registro del chat. Jugando está fuera de su ventana y se ven solo sus renglones, a la izquierda: ahí
  salen el "Lorencia Bienvenido" y todo lo demás. En su ventana tiene marco, barra y tres botones (`chat.rcss`);
- `mensajes.rml`, los mismos renglones en lo alto de la pantalla, con el registro en su ventana o antes de entrar;
- `chat-entrada.rml`, lo que se escribe, sobre la barra: el panel, un hueco por campo, los nombres de susurro y el
  botón del modo susurro (F3), con el sobre dorado si está encendido y apagado si no. Los huecos terminan arriba de la
  experiencia, que la barra dibuja después y pasa por su canal. El texto, el cursor y la selección son los del
  juego, dibujados con la letra de la piel; en el susurro, del color de los susurros;
- `avisos-centro.rml`, los avisos del centro, juntos en una sola placa;
- `marquesina.rml`, el texto que corre sobre la barra (`marquesina.rcss`).

Cada renglón lleva a la izquierda una marca con el color de su tipo: sistema, susurro, error, grupo, gremio, aviso del
gremio y charla. Para cambiar un color, buscá su `[kind="…"]` en `mensajes.rcss`: son tres, el de la marca, el de la luz
que la rodea y el del texto. El alto de un renglón (13 `dp`) y su lugar los pone el juego, y el clic derecho sobre un
renglón vale en el ancho que midió desde el borde de la pantalla: por eso el texto empieza a solo 7 `dp` de ahí. El
renglón que está bajo el mouse se prende enseguida y se apaga despacio, y un aviso que titila pasa de un oro al otro sin
corte: son las líneas `transition` de la hoja. Los colores que dicen el tipo no llevan ninguna, porque un renglón que
sube toma el elemento del que estaba ahí. Las placas y los dos íconos nuevos de los botones salen de
`export-mensajes.js`. Las placas son blancas y toman el color de la hoja (`image-color`), menos `aviso-placa.png`, que
ya viene con el suyo.

El texto que corre va con la letra de la piel, como los avisos del centro. El juego dice cuánto del camino hizo
(`run`, de 0 a 100) y el texto entra por una piedra y sale por la otra junto con el suyo, aunque las dos letras midan
distinto; la guía cuenta cómo (`Client/assets/Interface/README.md`, "Un texto que corre"). La tira ocupa los 14 `dp` de
arriba de la barra, igual que la del juego, y se abre y se cierra con su `opacity`: la línea de oro y las piedras salen
del medio. Hay dos colas: la común va callada, y la de los eventos (`[cola="bold"]`) lleva negrita y una luz del color
del aviso. Las piezas son `tira-*.png` y también salen de `export-mensajes.js`: la placa, la línea, la piedra
(`tira-marca.png`), la luz, que es blanca y toma el color, y la cortina, que es el mismo oscuro de la placa puesto sobre
el texto para que las letras aparezcan y se vayan de a poco. Si cambiás el color de la placa, cambiá también el de la
cortina.

Los textos sobre el mundo son cinco archivos, en dos hojas:

- `globos.rml` y `carteles.rml` (`mundo.rcss`): el nombre sobre una cabeza, lo que dice y su tienda. Un nombre solo va
  en una placa oscura y suave; con algo dicho o con una tienda, la placa tiene la línea de oro de la piel;
- `nombres.rml`, `textos-del-mundo.rml` y `barras-de-vida.rml` (`etiquetas.rcss`): los objetos del piso, el monstruo
  bajo el mouse, los portales de Kalima y la vida de las piedras del asedio.

El juego mide cada texto con su letra, separa las cajas que se pisan y toma el clic en ellas. Por eso cada placa va
centrada en su caja y tiene el alto de sus renglones; el tamaño de la letra sale de ese alto y crece con la pantalla.
Cerca de un borde el globo se frena entero adentro y arriba de la barra, y pierde la punta porque ya no está sobre su
dueño.
Para cambiar un color, buscá su `[kind="…"]`: en `mundo.rcss` están el NPC, el héroe, el jugador, los tres asesinos y los
gremios (`relacion`); en `etiquetas.rcss`, los objetos. El renglón bajo el mouse se prende enseguida y se apaga despacio.

Puede haber cincuenta nombres y todos se mueven con la cámara, así que estas hojas cuidan el costo: placas de color
liso, sin PNG, sin sombra en la letra y sin esquinas redondas, y `mu-merge="true"` en el `<body>`, que junta lo que
dibuja el archivo. Una sombra (`font-effect`) o una placa con PNG en cada nombre se notan en los cuadros por segundo. La
marca del gremio no está sobre la cabeza porque el juego no se la da a estos archivos.

El cursor (`cursor.rml` y `cursor.rcss`) es de acero negro con el filo de oro, una pieza por tipo:

| Tipo | Dibujo |
| --- | --- |
| `normal`, `apretado` | una punta; con el botón apretado se achica y su oro se enciende |
| `no-mover` | la punta con el aro de prohibido al lado |
| `recoger` | una bolsa de monedas |
| `hablar` | un globo con tres cuentas que se encienden por turno, en los seis cuadros del juego |
| `atacar`, `atacar-asedio` | una espada y un hacha de guerra |
| `apoyarse`, `sentarse` | una columna y un banco |
| `comandos` | un peón: el jugador que vas a elegir |
| `reparar`, `reparar-girado`, `reparar-derecho` | un martillo quieto, en el golpe y levantado |

Los dibujos están todos en `cursor.png`, en celdas de 32 × 32 `dp` (128 píxeles): el nombre del tipo es el del pedazo
(`cursor-atacar`), y `hablar` tiene uno por cuadro (`cursor-hablar0` a `cursor-hablar5`). El clic va a la punta, que en
todas las celdas está a 7 `dp` del borde izquierdo y a 7 del de arriba: el `margin` de `cursor.rcss` la pone sobre el
mouse. En lo que no tiene punta (la bolsa, la columna, el banco, el peón) es su primera esquina de arriba a la
izquierda, y en el martillo, el medio de la cara que golpea. Si cambiás un dibujo, dejá su punta ahí. El cursor no lleva
ninguna `transition`: tiene que estar donde está el mouse en el mismo cuadro.

La hoja sale de `python docs/superpowers/mockups/skin-ejemplo/cursor.py <tu piel>` (Pillow, numpy y scipy), que toma las
piezas de la carpeta `cursor` de al lado, las gira, las achica y les pone el borde oscuro, la sombra y, a las que no lo
traen, el filo de oro. Las piezas las pintó un modelo de imágenes abierto (ver `LICENSE.txt`). Para cambiar una,
reemplazá su PNG por otro derecho, con la luz de arriba a la izquierda y el fondo transparente; si tu dibujo tiene el
fondo blanco, `cursor.py --cut <dibujo> <pieza>` se lo saca. En el globo y en el martillo no alcanza con el PNG: el
medio, el radio y las cuentas del globo (`MIDDLE`, `PLATE`, `FACE`, `BEADS`) y la cara y el mango del martillo
(`STRIKES`, `GRIP`) son lugares medidos en ese dibujo, y van con él en `cursor.py`.

Los íconos de las habilidades de la barra también son de la piel, pintados en oro, en tres atlas de 8 celdas por
fila y 80 × 112 cada una (4 píxeles por `dp`): `habilidades.png` (habilidades 1 a 56, celda = número − 1),
`habilidades-2.png` (57 a 80, celda = número − 57) y `habilidades-ordenes.png` (las celdas 0 a 3 son las órdenes 120 a
123, las cuatro del Cuervo Oscuro, y la 4 es la habilidad 76). El juego dibuja la 76 desde esa celda 4: su celda en
`habilidades-2.png` no se ve. Una celda sin pintar es transparente: quedan así las habilidades 25, 29, 37, 53, 54, 58,
59, 75 y 77 a 80, que en `skill.bmd` no tienen nombre ni datos, y la 50, que es de un monstruo. Si el servidor mandara
una, la barra dibuja su casillero sin ícono, con el número de la tecla si lo tiene. `sombra-tecla.png` es la sombra de la
esquina donde va ese número.

Para cambiar un ícono en tu piel, editá su celda en el PNG y dejale el tamaño. No corras
`docs/superpowers/mockups/skin-ejemplo/atlas-habilidades.py` para eso: ese script arma de nuevo todas las celdas a
partir de las pinturas, que no están en el repositorio. Las pinturas las hizo un modelo de imágenes abierto (ver
`LICENSE.txt`).

Las barras de vida, maná y AG se arman de atrás para adelante con `barras-canal.png` y `ag-canal.png`, el relleno de
cada una (`relleno-vida.png`, `relleno-veneno.png`, `relleno-mana.png`, `relleno-ag.png`), `filo.png` pegado a la
punta del relleno y encima `barras-marco.png` y `ag-marco.png`. El aro tapa hasta 12 `dp` del relleno de vida y maná,
y las garras 4 del de AG: por eso con un valor mayor que 0 el relleno ya cubre ese tramo y el valor reparte el resto
(`barra-frente.rml`), así se ve aunque quede muy poco. Para cambiar una pieza, reemplazá su PNG a 4 píxeles por
`dp` (las columnas de un relleno son todas iguales, porque se estira hasta el valor). La sombra que el riel de arriba
echa sobre un relleno va pintada en sus filas (y en las de `filo.png`): un relleno tuyo la trae puesta. Con el mouse
encima, una línea de `barra.rcss` rodea el relleno, y `barras-adornos.png` y `ag-adornos.png` (el aro y las garras,
recortados del marco) la tapan donde tapan al relleno: si cambiás un marco, hacé de nuevo sus adornos con
`python docs/superpowers/mockups/skin-ejemplo/barras.py <tu piel>` (Pillow y numpy).

Los cuatro íconos del menú (`menu-grupo.png`, `menu-personaje.png`, `menu-inventario.png`, `menu-comandos.png`) son de
11 × 11 `dp` y ya vienen en oro. Con el mouse encima o con su ventana abierta se dibuja arriba la versión más clara
(`menu-*-dorado.png`), que sale del mismo `barras.py`.

Letras: LatoLatin, SIL OFL 1.1 (ver `LICENSE.txt`). Salvo las barras, los íconos del menú y el cursor, los demás PNG son dibujados para esta piel con
`docs/superpowers/mockups/skin-ejemplo/export.js`; los del inventario están en `export-inventario.js`.
Lo que se ve en cada caja vacía del equipo (`inventario-espada.png`, `inventario-casco.png` y las otras nueve) no es un dibujo:
es la silueta de un objeto del juego, sacada de cómo lo dibuja el cliente, a 4 píxeles por `dp`.
Los retratos de la mascota tampoco son dibujos: son el Caballo Oscuro y el Cuervo Oscuro del juego
(`Data/skill/DarkHorse.bmd` y `darkspirit.bmd`), con sus texturas. `mascota-caballo.png` y `mascota-cuervo.png` van en
color; `mascota-sin-caballo.png` y `mascota-sin-cuervo.png` son su silueta, como las de las cajas vacías, para cuando falta la
mascota. Los cuatro salen de
`docs/superpowers/mockups/skin-ejemplo/retratos-mascota.js`, que dice al principio cómo volver a hacerlos.
