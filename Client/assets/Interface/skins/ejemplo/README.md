# ejemplo

Piel de muestra: rediseña todas las ventanas del juego. Cada hoja de estilos es de estas:

| Hoja | Ventanas |
| --- | --- |
| `barra.rcss`, `amigos-barra.rcss` | la barra de abajo y lo que cambia en su botón de amigos |
| `inventario.rcss`, `personaje.rcss`, `misiones.rcss`, `mascota.rcss` | el inventario, el personaje, las misiones y la mascota |
| `objetos.rcss`, con `tienda.rcss`, `baul.rcss`, `teclado.rcss`, `comercio.rcss` y `tienda-personal.rcss` | las que se abren al lado del inventario |
| `mezcla.rcss`, `entrenador.rcss` | la caja del caos y el entrenador de mascotas |
| `grupo.rcss`, `comandos.rcss`, `gremio.rcss`, `amigos.rcss` | el grupo, los comandos, el gremio, los amigos y las cartas |
| `mensajes.rcss`, `chat.rcss`, `marquesina.rcss` | los mensajes, el chat y el texto que corre sobre la barra |
| `mundo.rcss`, `etiquetas.rcss` | los nombres, los globos, los carteles de tienda, los objetos del piso y las barras de vida |
| `ayudas.rcss`, `avisos-heroe.rcss`, `cartel-del-mapa.rcss` | los carteles de ayuda, los avisos del héroe y el nombre del mapa al entrar |
| `eventos.rcss`, `evento-avisos.rcss`, `acuerdo.rcss`, `duelo.rcss` | los eventos con sus avisos, el acuerdo y el duelo |
| `castillo.rcss`, `asedio-batalla.rcss`, `crywolf.rcss` | las ventanas del castillo, el asedio y Crywolf |
| `dialogo.rcss`, `opciones.rcss`, `mover.rcss` | los diálogos, las opciones y la lista de mapas |
| `portada.rcss`, `cargando.rcss` | la entrada al juego y las pantallas de carga |
| `cursor.rcss` | el cursor del mouse |

Los números de daño (`danio.rml`) no tienen hoja. Las del personaje, de misiones y de mascota van juntas: en tu copia,
dejalas o borralas las tres.

Para hacer la tuya, copiá esta carpeta con otro nombre (`mia`) y probala con `--skin mia`
(o armá el juego con `-DMU_SKIN=mia`). La guía está en `Client/assets/Interface/README.md`.

Las palabras de la piel están en inglés en los `.rml` (`tr('...')`) y en castellano en `lang/es.po`. Acá se nombran por
su castellano.

Las ventanas de amigos comparten tres moldes: `marco-ventana.rml` (el marco con su título), `boton-ventana.rml` y
`lista-barra.rml` (la barra de una lista). El lugar de cada cosa lo da el juego; la piel cambia cómo se ve.
En la de amigos, la banda de la fila elegida empieza 2 `dp` antes de donde la fila toma el clic, para que nada quede
pegado al borde; cada título empieza donde empieza lo que muestra su columna, y el de la que ordena la lista es dorado.
El nombre de una pestaña que no entra en un renglón toma dos.
Lo que el jugador escribe, en todos los campos de esta piel, sale con su letra: el `letters` de cada `<mu-edit>` da el
tamaño, y `color` y `caret-color` los colores. En el texto de una carta los renglones los corta el juego, así que uno
muy ancho sale un poco más chico para no pisar la barra.
El retrato de una carta es un 3D que el juego dibuja encima de la ventana, y las alas se salen de su lugar.
`carta-retrato.rml` va después: tapa lo que sobra con los colores del panel (`.retrato-tapa`) y dibuja el marco
(`.retrato-marco`). Si cambiás el fondo de tu ventana, cambiá también esos colores.

La ventana del personaje (`personaje.rml` y `personaje.rcss`) también es de esta piel. Sus `+` y su cruz están en
otros lugares que en season1: el clic va con la zona, así que cada dibujo se mueve junto con la suya. Los puntos por
repartir tienen su franja sobre la columna de los `+`: sin puntos queda apagada, con un 0, y los `+` no se dibujan. La
franja y los botones salen de `export-personaje.js`.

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
`mu-names`, con la letra de la piel. `guerra-bandos.rml` dibuja la placa y los dos lados, los de una guerra o los de un
partido. Va en el lugar del duelo y, cuando también hay uno (`withADuel`), justo abajo.

Los diálogos son seis documentos con una sola hoja, `dialogo.rcss`: el menú de Esc (`dialogo-menu.rml`), los avisos
con su campo (`dialogo-aviso.rml`), los mensajes, las respuestas de un NPC y los resultados de los eventos
(`dialogo-caja.rml`), las preguntas (`dialogo-pregunta.rml`), las mezclas (`dialogo-mezcla.rml`) y el que se abre sobre
los paneles (`dialogo-paneles.rml`). `marco-caja.rml` hace un solo panel con las piezas del marco del juego. Los
renglones de cada diálogo van uno debajo del otro en el medio de su lugar, así que uno largo sigue en el renglón de
abajo sin pisar nada. "Aceptar" y "Cancelar" son palabras de la piel, porque en season1 están dibujadas en el botón.
Las mezclas no usan ese panel: cada una tiene en `dialogo.rcss` su alto y el lugar de sus botones, contado desde la
esquina de la ventana (`[dialogo="joyas-menu"]`, por ejemplo). `piezas-mezcla.rml` hace un botón: su zona va adentro, así
que se mueven juntos. En la caja del caos, lo que hace cada mezcla va abajo de su botón. Si cambiás un lugar, dejá abajo
de cada texto el aire de un renglón más, para otro idioma.

Las opciones (`opciones.rml`) y la pregunta que sale al cambiar la pantalla (`mantener.rml`) comparten `opciones.rcss`.
Estos dos documentos toman el mouse ellos mismos, sin zonas: un control responde donde está dibujado. Las perillas y los
interruptores salen de `export-menu.js`.

La lista de mapas (`mover.rml`) tiene un renglón por mapa. El ancho y el alto de la ventana y el alto de un renglón los
da el juego y cambian con la pantalla, así que las columnas y el botón se miden con ellos. Entre todos, los renglones
ocupan 8,7 `dp` menos que los del juego: de ahí sale el aire, con su línea, entre el último mapa y el botón. Un mapa al
que el héroe no puede ir sale apagado, con lo que le falta en rojo.

La entrada al juego son once documentos con una sola hoja, `portada.rcss`. En el login: los servidores
(`servidores.rml`), la cuenta y la clave (`entrada.rml`), los botones de abajo (`barra-entrada.rml`), los textos del pie
(`entrada-textos.rml`), los créditos (`creditos.rml`), el menú de Esc (`menu.rml`) y los avisos (`aviso.rml`). En la
elección de personaje, donde salen también los dos últimos: los botones de abajo (`seleccion.rml`), la placa sobre cada
personaje (`globos-seleccion.rml`) y la creación (`crear.rml`, sobre el 3D de la clase, y `crear-fondo.rml`, abajo).

- Acá un `dp` es un píxel de una pantalla de unos 1024 x 768 y no una unidad de 640 x 480: por eso los PNG van a `2.5x`
  y no a `4x`. En `entrada-textos.rml` sí es una unidad de 640 x 480.
- Un botón mide 32 `dp` de alto, como los del inventario en la pantalla; los de la lista de servidores, 40, porque el de
  un servidor lleva su carga abajo del nombre. El principal de cada pantalla ("Conectar", el "Aceptar" de la cuenta y el
  de la creación) lleva la clase `principal` y un `<div class="oro">` adentro: es de oro macizo mientras se puede
  apretar y se apaga como cualquiera cuando no.
- La lista de servidores (`servidores.rml`) es una sola ventana con la forma de la original: los grupos son pestañas en
  una columna a la izquierda (y en otra a la derecha si son más de diez), los servidores del elegido van en el medio y la
  descripción abajo. Los servidores van en dos columnas más angostas si algún grupo tiene más de diez (`en-dos`). La
  ventana es tan alta como su lista, de cuatro filas para arriba, y guarda el lugar del grupo que más servidores tiene
  (`mostServers`) y el de las descripciones si algún grupo las tiene (`anyDescription`): nada se mueve al elegir otro.
  Su medio es el de la ventana de la cuenta (`loginMiddle`).
- La línea abajo de cada servidor es su carga, con los colores de la original en un solo degradé: verde, amarillo y rojo.
  Crece cada vez que se elige un grupo (`chosenFlip` cambia y con él la animación). Lo que dice el servidor va en el color
  de su carga. Sus PNG salen de `docs/superpowers/mockups/skin-ejemplo/export-portada.js`.
- El 3D de la clase va donde diga la zona `vista` de `crear.rml`: `#fondo-vista` es su hueco en `crear-fondo.rml` y
  tiene que medir lo mismo. Lo que el juego dice de la clase sale sobre el pie del 3D, solo si `Text.bmd` lo trae.
- La clase elegida lleva el filo de oro, también la que la cuenta todavía no puede crear, con el nombre más apagado.
- La placa de cada personaje es tan ancha como su texto y crece hacia arriba.
- Los cuatro números de una clase son su fuerza, agilidad, vitalidad y energía (y el comando del Dark Lord). El juego
  los nombra con textos de `Text.bmd` que pueden estar vacíos: en ese caso el nombre lo pone la piel. Son también
  palabras de la piel "Elegí un grupo", "Sin PVP", "Crear personaje", "Nombre" y las de los botones que en season1 están
  dibujadas.
- La pregunta al borrar un personaje y la del código también las hace la piel si `Text.bmd` las trae vacías (1712 y
  1713). Lo mismo con cuatro avisos de un solo botón: el nivel alto (1711), el personaje que se borró (1714), el nombre
  prohibido (1715) y el personaje que no se pudo crear (1716). Cuál es lo dice `textNumber`, el número de su texto.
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
  botón del modo susurro (F3), con el sobre dorado si está encendido y apagado si no. El panel termina justo arriba de los
  números de la barra, que se dibuja después. El texto, el cursor y la selección son los del juego, dibujados con la
  letra de la piel; en el susurro, del color de los susurros;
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

Los avisos del héroe son tres archivos con la misma hoja (`avisos-heroe.rcss`): los íconos de estado (`estados.rml`: la
pintura de la habilidad que lo da o, si no viene de una, el dibujo del juego sin su marco viejo), las flechas, la
mascota y las piezas gastadas (`avisos-heroe.rml`) y la barra del macro (`macro.rml`). Los renglones son los de los
mensajes, dados vuelta: terminan todos en el borde derecho del mundo, con el color de cada `[kind="…"]`. El alto de un
renglón (12 `dp`) y su lugar los pone el juego.

El nombre del mapa al que entraste (`cartel-del-mapa.rml`) va escrito con la letra de la piel donde el juego pone su
cartel, y se va con él. Los números de daño (`danio.rml`) son `numeros.png`: cada dígito y la palabra del golpe fallido
ocupan los mismos lugares que en la imagen del juego, a tres píxeles por uno, en blanco para que tomen el color del
golpe. Sale de `python docs/superpowers/mockups/skin-ejemplo/numeros.py`.

La caja del caos (`caos.rml`) y la del entrenador (`entrenador-caja.rml`) comparten `mezcla.rcss`, con las medidas del
inventario, que está siempre al lado. Bajo la grilla van lo que saldría y su probabilidad, y abajo los avisos en rojo; el
botón se enciende cuando hay algo para mezclar. "Combinar" y, en la entrenadora, "Resucitar" son palabras de la piel. La caja del caos no tiene cruz: la
cierra la del inventario. El menú del entrenador (`entrenador.rml` y `entrenador.rcss`) tiene un tercer lugar que toma
el clic y no se dibuja, como en season1: va al pie, bajo sus dos botones.

Los carteles de ayuda son una sola caja, `caja-ayuda.rml`, que usan los cuatro archivos: el de un objeto
(`ayuda-objeto.rml`), el de una habilidad (`ayuda-habilidad.rml`), el de un conjunto (`ayuda-conjunto.rml`) y las ayudas
de F1 y del retrato de una carta (`ayudas.rml`). El nombre va arriba, en el color de su tipo y sobre la línea que se
apaga; los renglones van en los grupos que hace el juego. Para cambiar un color, buscá su `[kind="…"]` en `ayudas.rcss`.
El juego dice de qué cuelga la caja y la caja se ubica sola, con cualquier letra: arriba del objeto; si no entra,
abajo; y una muy alta, al lado de la ventana. Nunca sale de la pantalla. La tabla de F1 de un objeto
(`/nombre del objeto` en el chat) acomoda sus títulos en los renglones que hagan falta.

Las ventanas que se abren al lado del inventario comparten `objetos.rcss`: el marco, el título, las celdas, los botones,
la fila del zen y las ayudas, con las medidas del inventario. Cada una tiene además su hoja, con sus lugares:

- `tienda.rml`, la de un NPC. "Comprar" se prende porque es lo que hace un clic. Si repara, tiene otros dos botones y
  cuánto sale arreglar todo; si no, dice cómo comprar y cómo vender. La "R" de "Reparar" es su tecla. "Vender" no hace
  nada con un clic, como en season1: se vende soltando un objeto sobre la ventana;
- `baul.rml`, el baúl. El candado está al lado del nombre, porque es de todo el baúl: el botón dice lo que hace el clic
  y el nombre va en oro cuando está cerrado;
- `teclado.rml`, la clave del baúl, con los números como en un teléfono (el orden lo mezcla el juego) y un casillero por
  dígito: cuatro, o siete para el número personal. "Aceptar" está apagado hasta que estén todos;
- `comercio.rml`, el comercio: arriba lo que recibís y abajo lo que entregás. La barra de cada lado y el borde de sus
  objetos dicen si aceptó: gris, todavía no; verde, sí; rojo, algo cambió recién y el juego no deja aceptar por un
  momento. La flecha que en season1 sube y baja no está;
- `tienda-personal.rml`, la propia (`own`) y la de otro. Abajo de las celdas está el precio del objeto que tiene el mouse
  encima, que el juego dice también en la ayuda del objeto.

Los nombres de los botones, los estados del comercio y las indicaciones del pie son palabras de la piel. Un botón que
dice su nombre no lleva la ayuda del juego, que lo repetiría; la cruz del comercio, que es solo un dibujo, sí. Las
celdas miden 20 `dp`, porque ahí el juego pone los objetos en 3D, y sus filas siguen a las del inventario.
`grillas-numeros.rml` son los números sobre los objetos de todas las grillas menos la del inventario: también los de la
mezcla y los de la entrenadora. Los íconos salen de `export-tiendas.js`.

Las ventanas de los eventos llevan `eventos.rcss` encima de `objetos.rcss`:

- `plaza-del-diablo.rml` y `castillo-de-sangre.rml`: lo que dice el NPC en su hueco y una fila por lugar. En oro va la
  que el nivel del héroe permite (`open`) y apagadas las demás. En la Plaza del Diablo pueden ser dos, porque los niveles
  del juego se pisan (231 a 400 con 281 a 330 y con 331 a 400);
- `fichas.rml`, la del Arquero Dorado, según su `type`: cuántas fichas tenés y cuántas registraste, con el botón que
  registra una, o el número de la suerte. En el canje (`muto`) el juego no pone objeto ni nombre en la primera cuenta, y
  esta piel no la dibuja. Los objetos los pone el juego en las zonas `objeto`.

Las dos indicaciones de cada pie son palabras de la piel.

Los avisos de los eventos comparten `evento-avisos.rcss` y van juntos en tu copia: la cuenta que falta para que un
evento abra o cierre (`evento-cuenta.rml`), a la izquierda, como un renglón de los mensajes con su marca de oro; los
puntos y el tiempo de los castillos (`evento-puntos.rml`), sobre la barra; y el tiempo en el medio con el resultado de
la guerra (`evento-tiempo.rml`). Con poco tiempo el reloj va en rojo. En el resultado, `aceptar` y `aceptar-clic` están
los dos en el botón dibujado.

El acuerdo (`acuerdo.rml`) junta los ocho renglones del juego en sus tres puntos. La casilla toma el clic en toda su
fila, y "Confirmar" está apagado hasta marcarla. El título y el pie son palabras de la piel: la ventana del juego no
tiene título.

El duelo son dos archivos, que van juntos: `duelo-marcador.rml`, los dos nombres con sus puntos en lo alto de la
pantalla, el héroe en oro y el otro en rojo, y `duelo.rml`, el pedido. El marcador cuelga del borde de arriba, como los
puntos de la guerra: es de `mu-img` y `mu-names`, y sus lugares están en el atributo `labels`, contados desde el medio.
"Aceptar" y "Cancelar" son palabras de la piel, porque en el juego están pintadas en el botón.

Las ventanas del castillo son tres: la inscripción al asedio (`asedio-registro.rml`), la del Senior, que es la del señor
del castillo (`asedio-senior.rml`), y la zona de caza (`asedio-caza.rml`). Usan `objetos.rcss` y, encima,
`castillo.rcss`. Van juntas: en tu copia, dejalas o borralas las tres. Tres medidas son del juego:

- la lista de gremios tiene 18 renglones de 13 `dp`, y los ubica desde la zona `lista`;
- la tienda del señor se abre al lado del inventario. El juego dibuja los objetos 3 `dp` a la derecha y 2 arriba de la
  zona `grilla`, así que la zona está corrida al revés de las celdas; la zona `ventana` también va 3 a la izquierda;
- cada zona tiene un lugar fijo, aunque el texto de arriba ocupe más renglones: el juego la lee antes de escribirlo.

En las puertas y las estatuas, cada marca del plano lleva su vida. La defensa, la recuperación y la vida máxima se ven
solo de la elegida, en tres pasos al lado de cada mejora. El plano (`asedio-plano.png`) es el
castillo del mapa del asedio (abajo), en el recorte del dibujo del juego (`senatusmap.jpg`) para que cada marca caiga en su
puerta, y va más oscuro por el `mu-tint` de `#plano`. Son palabras de la piel "Destruida", la que explica para qué sirve inscribirse, la que dice que
tu gremio ya tiene el castillo y las dos que dicen que no hay lista o que está vacía. Los íconos salen de
`export-castillo.js`.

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

La lista de habilidades se abre de abajo hacia arriba, centrada sobre la habilidad de la barra: filas de 12, o de las que
entran hasta la primera ventana abierta, y las órdenes del cuervo en la fila de más arriba. Sale de atrás del panel como
un mazo y cada celda va a su zona (`#zonas-lista`, en `barra-frente.rml`): para cambiarla de lugar, mové las zonas. El
marco (`lista-marco.png`) es uno solo y se desliza a la habilidad que está bajo el mouse; el cartel sale sobre su celda.
Al elegir otra, el ícono de la barra corre como una cinta (`cinta-*.png`).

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

Las siete de mascotas se pintaron con una foto del modelo del juego al lado, para que se parezcan: el Fenrir (76), las
cuatro órdenes del cuervo (120 a 123), el Caballo Oscuro (62) y el Dinorant (49). Las cuatro órdenes son el mismo
cuervo, el de la 121: si cambiás una, dejale ese casco. Las órdenes del cuervo salen también de
`habilidades-ordenes.png` en la ventana de mascota (`mascota.rml`) y en el cartel del cuervo, arriba a la derecha
(`mascota-cuervo.rml`).

La vida, el maná y el AG son tres líneas de 184 × 3,5 `dp`: `linea-canal.png` es el fondo, y encima va `linea-vida.png`
(`linea-veneno.png` con veneno), `linea-mana.png` o `linea-ag.png`, tan ancha como el valor (`barra-frente.rml`). Las
puntas redondas no se estiran: con un valor mayor que 0 se ven al menos las dos, y con 0 no se ve nada.

La experiencia es un aro de diez tramos, uno por cada décima del nivel. `circulo-fondo.png` es el aro apagado y
`circulo-oro.png` el encendido: un `<progress>` muestra su dibujo hasta donde llega la experiencia, en el sentido del
reloj. Cada tramo ocupa 30 grados y deja 3 de aire a cada lado; si tu aro tiene otro reparto, cambiá la cuenta de su
`data-attr-value`. En el medio van el nivel y, debajo, el porcentaje hecho, que nunca pasa de 100. En el último nivel, o si
el aviso del nivel nuevo tarda, la experiencia puede pasarse de lo que pide el nivel: entonces el aro queda lleno y una luz
(`circulo-luz.png`) lo recorre.

Los seis botones (grupo, personaje, inventario, comandos, amigos y gremio) son un disco (`barra-disco.png`) con un ícono de
12 × 12 `dp` que ya viene en oro. Con el mouse encima o con su ventana abierta se dibuja arriba la versión más clara
(`*-dorado.png`), y con la ventana abierta, también un aro de luz (`barra-disco-abierto.png`). Lo que pasa con los amigos
va aparte, en `amigos-barra.rml` y `amigos-barra.rcss`: ahí el aro se ve con la ventana abierta y titila si hay un chat que
espera, y `aviso.png` dice que hay una carta sin leer. El nombre de ese botón (`friendsHelpText`) no sale en season1.

Las piezas de la barra (panel, líneas, aro, casillero, discos, íconos y aviso, y las luces de sus animaciones) las dibuja
`docs/superpowers/mockups/skin-ejemplo/export-barra.js`.

La poción de cada casillero es un 3D que dibuja el juego sobre la primera zona `quickSlot` de su número: por eso cada uno
tiene dos, la que pone la poción en el medio y la del casillero entero. La tecla y la cantidad van encima.

Letras: LatoLatin, SIL OFL 1.1 (ver `LICENSE.txt`). Salvo los que este archivo cuenta de otra manera, los PNG son dibujados
para esta piel con `docs/superpowers/mockups/skin-ejemplo/export.js`; los del inventario están en `export-inventario.js`.
Dos no salen de ningún script, porque eran de la barra anterior: `relleno-vida.png`, que usa Crywolf, y `menu-comandos.png`,
el del botón del registro del chat.
Lo que se ve en cada caja vacía del equipo (`inventario-espada.png`, `inventario-casco.png` y las otras nueve) no es un dibujo:
es la silueta de un objeto del juego, sacada de cómo lo dibuja el cliente, a 4 píxeles por `dp`.
Los retratos de la mascota tampoco son dibujos: son el Caballo Oscuro y el Cuervo Oscuro del juego
(`Data/skill/DarkHorse.bmd` y `darkspirit.bmd`), con sus texturas. `mascota-caballo.png` y `mascota-cuervo.png` van en
color; `mascota-sin-caballo.png` y `mascota-sin-cuervo.png` son su silueta, como las de las cajas vacías, para cuando falta la
mascota. Los cuatro salen de
`docs/superpowers/mockups/skin-ejemplo/retratos-mascota.js`, que dice al principio cómo volver a hacerlos.

El asedio del castillo son siete documentos con una sola hoja, `asedio-batalla.rcss`. Dos son ventanas, con el panel y
los botones del inventario: la catapulta (`asedio-arma.rml`), con los nombres de los lugares en los renglones que
necesiten dentro de su botón, y la palanca de la puerta (`asedio-puerta.rml`). El resto va sobre el mundo, chico y
oscuro: el minimapa (`asedio-minimapa.rml`), la habilidad de la batalla (`asedio-habilidad.rml`) y su ayuda, el reloj
(`asedio-reloj.rml`), que se apoya en el borde de la barra, y quién tiene los interruptores
(`asedio-interruptores.rml`). El color de cada uno en el minimapa es el lugar de su clase en `colors`: neutral, aliado,
enemigo, NPC, el héroe, y los miembros del gremio según su orden. La habilidad usa la misma pintura que la barra
(`habilidades-2.png`): `iconCell` es su lugar en esa tira. "Opacidad" e "Interruptores" son palabras de la piel, y el
botón de la catapulta dice el final de su texto ("Disparar") cuando la instalación no tiene el suyo. Las tres órdenes
(`asedio-ordenes.png`: atacar, defender y esperar) salen de `asedio-ordenes.py`.

El mapa del asedio no es un dibujo: es el Valle de Loren del juego (`Data/world31` y `Data/object31`), con su terreno, sus
objetos y sus texturas, visto desde arriba. `asedio-mapa.png` (512 × 512) es para el minimapa entero y
`asedio-mapa-cerca.png` (1024 × 1024), para el de cerca, que muestra la mitad. La celda (x, y) del mundo está en
(x, 256 − y) del mapa, como en el dibujo del juego (`Map1.jpg`): si tu piel pone otro, los puntos y las órdenes caen donde
deben solo con ese encuadre. Afuera de los muros van piedras del juego que se pierden en el fondo; los muros, las puertas y
las luces de las entradas están marcados encima. Todo sale de
`docs/superpowers/mockups/skin-ejemplo/mapa-asedio/mapa-asedio.py`.

La puerta de la palanca tampoco es un dibujo: es la del medio de la primera muralla de ese mismo mundo, con sus modelos y sus
texturas, vista de frente. Cerrada es `asedio-puerta-cerrada.png` y abierta, con el patio detrás, `asedio-puerta-abierta.png`
(688 × 436, cuatro píxeles por `dp`). Llenan su pozo, y las esquinas redondas y la sombra del borde ya están en ellas. Salen de
`docs/superpowers/mockups/skin-ejemplo/puerta-asedio/puerta.py`.

Quién está en el mapa sale de `puntos.py`, al lado del anterior. Los demás son cuentas (`asedio-punto.png`), y los del
gremio, cuentas con un aro (`asedio-punto-clan.png`): son blancas y toman el color de su clase. El héroe es un medallón
(`asedio-heroe.png`) con una flecha y una luz (`asedio-heroe-rumbo.png`) que giran hacia donde mira (`heroTurn`), y un
aro que se abre a su alrededor (`asedio-heroe-onda.png`, la animación `onda` de la hoja). Lo que cae fuera del mapa se
corta en su borde.

La defensa de Crywolf son dos documentos con la hoja `crywolf.rcss`. `crywolf.rml` tiene el estado, arriba a la
izquierda: los cinco altares (dorado, libre, con los contratos que le quedan; verde, con contrato; oscuro, perdido), la
vida de la estatua, los elfos oscuros que faltan y la vida de Balgass; el tiempo, que se apoya en la barra como el del
asedio; los consejos; el aviso del final, sobre la cabeza del héroe, con el rango y la experiencia escritos con la letra
de la piel; y los resultados. `crywolf-contrato.rml` es el contrato de un altar. `crywolf-altar.rml` es el molde de un
altar. Casi todos los textos de Crywolf están vacíos en la instalación o pintados en un dibujo del juego, así que son
palabras de la piel: "Estatua", "Elfos oscuros", "Victoria", "Derrota", "Rango", "Experiencia", los títulos y lo que
dice el contrato, con una frase para cada respuesta (`contractText` es el número de su texto). Si tu `Text.bmd` tiene el
suyo, sale el tuyo.
