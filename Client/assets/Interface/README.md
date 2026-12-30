# Cómo cambiar una ventana

Una **piel** es una carpeta de `skins/` con los archivos que dibujan la interfaz. `skins/season1` es el aspecto del
original. Todo lo que tu piel no trae, o trae roto, sale de season1. Por eso **season1 no se edita**: es la vuelta
atrás de todas las ventanas.

Cada ventana se escribe en dos tipos de archivo. El `.rml` dice qué hay en la ventana (parecido a HTML). El `.rcss`
dice cómo se ve y dónde va (parecido a CSS). Los lee RmlUi, la librería de interfaz del cliente.

## Tu piel

Copiá `skins/ejemplo` a `skins/<nombre>`, con un nombre en minúsculas y sin espacios. Acá usamos `mia`. El ejemplo
rediseña todas las ventanas. La que no quieras cambiar, borrala entera de tu copia (la tabla de
[más abajo](#qué-archivo-es-cada-ventana) dice qué archivos son) y sale de season1. Las del personaje, de misiones y de
mascota van juntas: dejalas o borralas las tres, porque los botones de las dos últimas están donde la del ejemplo les
deja lugar. Los mensajes con los avisos del centro, el registro del chat y el renglón donde se escribe comparten
`mensajes.rcss`; el registro y el renglón, además, `chat.rcss`; los globos y los carteles, `mundo.rcss`; y las ventanas que
se abren al lado del inventario, `objetos.rcss`. Las primeras líneas de cada `.rml` dicen qué hojas usa: dejá cada hoja
mientras quede una de las suyas.

```bat
xcopy /E /I Client\assets\Interface\skins\ejemplo Client\assets\Interface\skins\mia
```

```bash
cp -r Client/assets/Interface/skins/ejemplo Client/assets/Interface/skins/mia
```

Después armá el **build de desarrollo** (el normal, sin `-Package`) y arrancalo con `--skin mia`. Lee las pieles
directo de esta carpeta del repositorio. La barra se ve recién dentro del juego, así que hace falta tu servidor.

En Windows, desde la raíz del repo. El `.ini` lo deja `build.cmd` con la carpeta `Data` y la letra del juego:

```bat
Client\tools\windows\build.cmd
build\windows-x64-ninja-release\bin\main.exe --config build\windows-x64-ninja-release\muret-client.ini ^
    --host <servidor> --port <puerto> --skin mia
```

En Linux (antes, lo de [Compilar y correr](../../README.md#compilar-y-correr)). Creá un archivo `mu.ini` en la raíz
del repo, que es desde donde corrés los comandos. Poné ahí la letra del juego: una sección `[Video]` con
`FontFile = "/ruta/a/una/letra.ttf"`.

```bash
cmake --preset linux-x64-fastdebug
cmake --build --preset linux-x64-fastdebug
./build/linux-x64-fastdebug/bin/main --config mu.ini --data Client/assets/Data \
    --host <servidor> --port <puerto> --skin mia
```

Para confirmar que arrancó con tu piel, buscá esta línea en la consola o en `muret-client.log`, al lado de `main`:

```text
[info] the interface's windows come from the skin mia
```

Si abajo dice `the skins have no folder skins/mia`, el nombre está mal escrito.

## Qué archivo es cada ventana

Algunas ventanas son **una familia**: varios `.rml` que el juego abre juntos.

| Familia (en `contracts.md`) | Archivos | Ventana |
| --- | --- | --- |
| `options` | `opciones` | el panel de opciones |
| `keepScreen` | `mantener` | la pregunta después de cambiar la pantalla |
| `bar` | `barra-fondo`, `barra-medidores`, `barra`, `barra-frente` | la barra de abajo |
| `inventory` | `inventario`, `inventario-numeros` | el inventario |
| `gridNumbers` | `grillas-numeros` | los números de las grillas de la tienda, el comercio, el baúl y las demás |
| `shop` | `tienda` | la tienda de un NPC |
| `vault` | `baul` | el baúl |
| `agreement` | `acuerdo` | la ventana 0x2000, con sus instrucciones y su casilla |
| `trade` | `comercio` | el comercio entre dos jugadores |
| `personalShop` | `tienda-personal` | la tienda personal, la propia y la de otro |
| `character` | `personaje` | el personaje, con sus puntos |
| `pet` | `mascota`, `mascota-cuervo` | la mascota y el cartel del cuervo |
| `quest` | `misiones` | las misiones |
| `party` | `grupo`, `grupo-lista`, `grupo-vida` | el grupo (party) |
| `commands` | `comandos` | los comandos |
| `duel` | `duelo-marcador`, `duelo` | el duelo |
| `guild` | `guerra`, `gremio`, `gremio-crear`, `gremio-cargos` | el gremio (guild) |
| `oldWindows` | `marco`, `amigos`, `charla`, `carta-leer`, `carta-escribir`, `carta-retrato`, `agregar-amigo`, `caja`, `lista-ventanas`, `amigos-barra` | los amigos, el chat y las cartas |
| `chatLog`, `chatInput` | `chat`, `chat-entrada` | el chat: los mensajes y el renglón donde se escribe, una familia cada uno |
| `messages` | `avisos-centro`, `mensajes` | los avisos del centro y los mensajes de arriba |
| `heroNotices` | `estados`, `avisos-heroe`, `macro` | los íconos de estado, los avisos del héroe y el tiempo del macro |
| `slides` | `marquesina` | la marquesina que pasa sobre la barra |
| `bubbles`, `shopSigns` | `globos`, `carteles` | los globos y los carteles de tienda sobre las cabezas, una familia cada uno |
| `dialogs` | `dialogo-menu`, `dialogo-aviso`, `dialogo-caja`, `dialogo-pregunta`, `dialogo-mezcla` | el menú de Esc, los avisos, las preguntas y las mezclas |
| `panels` | `dialogo-paneles` | el diálogo sobre los paneles del gremio, el castillo y el comercio |
| `move` | `mover` | la ventana de `/move` |
| `itemTooltip`, `skillTooltip`, `setTooltip`, `helps` | `ayuda-objeto`, `ayuda-habilidad`, `ayuda-conjunto`, `ayudas` | los carteles de objetos, habilidades y conjuntos, y las ayudas: una familia cada uno, en ese orden |
| `login`, `servers`, `loginBar`, `credits`, `menu`, `notice`, `loginTexts` | `entrada`, `servidores`, `barra-entrada`, `creditos`, `menu`, `aviso`, `entrada-textos` | la pantalla de entrada: una familia cada uno, en ese orden |
| `selection`, `createBase`, `create`, `balloons` | `seleccion`, `crear-fondo`, `crear`, `globos-seleccion` | la elección de personaje: una familia cada uno, en ese orden |
| `loading`, `worldLoading` | `cargando`, `cargando-mundo` | las pantallas de carga: una familia cada uno, en ese orden |
| `siege` | `asedio-arma`, `asedio-puerta`, `asedio-minimapa`, `asedio-habilidad`, `asedio-habilidad-ayuda`, `asedio-reloj`, `asedio-interruptores` | el asedio del castillo: la catapulta, la palanca de la puerta, el minimapa, la habilidad de la batalla con su ayuda, el reloj y quién tiene los interruptores |
| `crywolf` | `crywolf`, `crywolf-contrato` | la defensa de Crywolf: los altares, el tiempo, el aviso del final y los resultados, y el contrato de un altar |
| `cursor` | `cursor` | el cursor del mouse, en la entrada, la elección de personaje y el juego: trece tipos (atacar, recoger, hablar…). El ejemplo tiene un dibujo para cada uno en `cursor.png` |
| `mapBanner` | `cartel-del-mapa` | el cartel con el nombre del mapa al que entraste |
| `damage` | `danio` | los números de daño sobre el mundo |
| `worldLabels` | `textos-del-mundo`, `nombres`, `barras-de-vida` | los textos sobre el mundo, el nombre del monstruo o NPC bajo el mouse y los de los objetos del piso, y las barras de vida de las piedras del asedio |

**Una familia se trae entera.** Si tu piel trae un archivo de la familia, los que faltan no dibujan nada y no tienen
clic: no salen de season1. La excepción es `oldWindows`: ahí el lugar de cada botón lo decide el juego, así que una
ventana sin su archivo no se ve, pero sigue tomando el clic. Y si uno no carga, la familia entera sale de season1. Así
una ventana nunca queda mitad de una piel y mitad de otra. Lo más fácil es copiar todos sus archivos desde `season1` y
cambiarlos de a uno.

Un `.rml` con otro nombre no se lee nunca, y el test de pieles lo marca como error. La excepción son los moldes, los
`.rml` con un `<template>` que otro `.rml` nombra en un `<link>`. Los `.rcss`, los PNG y las letras pueden llamarse
como quieras: cada `.rml` dice cuáles usa.

Para cambiar una ventana, copiá a tu carpeta desde `season1` los `.rml` de la familia y todo lo que nombran sus líneas
`<link>` (los `.rcss` y los moldes), y editá las copias. Por ejemplo, `opciones.rml` usa `opciones.rcss`, y
`mantener.rml` usa dos: `mantener.rcss` y `opciones.rcss`.

## Lo que la ventana te da

Cada ventana recibe datos del juego (**campos**), puede pedirle cosas (**acciones**) y le puede decir dónde están sus
botones (**zonas**). [`contracts.md`](contracts.md) lista los campos, acciones y zonas de cada familia.

El `<body>` dice qué datos quiere, con `data-model`:

```xml
<body data-model="bar">
```

Un campo se muestra o se usa así:

```xml
<!-- El valor, como texto. -->
<div>{{lifeValue}} / {{lifeMaximum}}</div>
<!-- El elemento existe solo si la condición se cumple. -->
<div data-if="experienceShown">...</div>
<!-- Un atributo que sale de un campo. -->
<mu-img data-attr-src="'Data/Interface/' + skillArt + '.jpg'"/>
<!-- Una clase que se pone y se saca: en el .rcss la pintás. -->
<div data-class-encima="partyHelpShown">...</div>
<!-- Una medida que sale de un campo. -->
<img src="relleno-xp.png" data-style-width="(experienceFraction * 554) + 'dp'"/>
<!-- Una copia por cada cosa de una lista; sus campos son item.<campo>. -->
<div data-for="item : skillList">
    <div data-if="item.numbered">{{item.number}}</div>
</div>
```

El clic llega de tres formas, y cada ventana usa una sola. En `opciones` y `mantener` los botones usan **acciones**.
En casi todas las demás, la barra incluida, usan **zonas**: ahí un botón cambia de lugar si movés su dibujo y su zona,
como los `+` y la cruz de la ventana del personaje del ejemplo (`personaje.rcss`). En los amigos, el chat y las
cartas no hay ni acciones ni zonas: el lugar de cada botón lo decide el juego y te lo da en campos (`frameLeft`,
`tabButtonTop0`), así que ahí cambiás cómo se ve cada cosa, no dónde está. El ejemplo trae esa familia rediseñada
(`amigos.rcss` y sus `.rml`).

Una acción se llama al hacer clic:

```xml
<div data-event-click="tab(1)">{{tr('Graphics')}}</div>
```

Una zona marca dónde pregunta el juego por el mouse. En la barra, es el lugar donde se puede hacer clic o donde sale
la ayuda:

```xml
<div id="zona-vida" mu-zone="life"></div>
<div mu-zone="quickSlot" mu-zone-index="0"></div>
```

El `.rcss` le da su `left`, `top`, `width` y `height`, **en `dp`**. El juego no lee `right` ni `bottom`, y una medida
en otra unidad (`px`, `%`) vale 0, sin aviso. Lo mismo pasa con los elementos `mu-*` de más abajo.

Si pedís un campo o una zona que el contrato no tiene, la ventana vuelve a season1 y el log dice qué archivo y por
qué. Hay dos errores que no se notan al abrir. Una acción mal escrita: el botón no hace nada y el log avisa al hacer
clic. Un `item.<campo>` mal escrito: la ventana queda abierta y el log avisa cuando la lista se llena. El test de
pieles encuentra los dos antes.

## Las palabras

El juego está en inglés y en castellano, y cada piel también. Casi todos los textos llegan del juego en un campo, ya en
el idioma del jugador. Las palabras que escribe tu piel van en inglés adentro de `tr('...')`:

```xml
<!-- En un texto. -->
<p>{{tr('Accept')}}</p>
<!-- En un elemento de season1. -->
<mu-text data-attr-text="tr('Options')"/>
<!-- Una frase con datos: {0} es el primero que sigue, {1} el segundo. -->
<p>{{tr('At {0} the interface stops growing at {1} %.', screen, interfaceSizeTop)}}</p>
<!-- Un apóstrofo se escribe \'. -->
<p>{{tr('Don\'t show again')}}</p>
```

La traducción va en `lang/es.po`, en la carpeta de la piel. Es un archivo gettext en UTF-8, que podés editar con Poedit o a
mano. Dejá una línea en blanco entre palabra y palabra:

```po
msgid "Accept"
msgstr "Aceptar"
```

- Una palabra que tu `es.po` no tiene sale con la traducción de season1. Si season1 tampoco la tiene, sale como está
  escrita en el `.rml`.
- La misma palabra en inglés tiene una sola traducción por piel. Si en un lugar tiene que decir otra cosa, usá otra palabra.
- Escribí la frase entera con sus `{0}`, no la armes sumando pedazos: en otro idioma los datos pueden ir en otro orden. La
  traducción lleva los mismos `{0}` que la palabra. Si le falta uno, no se usa y el log avisa.
- Un `tr` necesita que el `<body>` tenga `data-model`.
- Una palabra en inglés y su traducción rara vez miden lo mismo: mirá la ventana en los dos idiomas. El idioma se cambia
  con el juego abierto, en las opciones, pestaña Juego.

## La barra

La barra son cuatro `.rml` porque el juego dibuja otras cosas en el medio. De atrás para adelante:

1. `barra-fondo.rml`
2. (el juego dibuja, entre otras cosas, el renglón para escribir en el chat)
3. `barra-medidores.rml`
4. (las pociones en 3D)
5. `barra.rml`
6. (los íconos de amigos y de cartas)
7. `barra-frente.rml`

Las cuatro son una familia: salen de la misma piel.

En la barra, el dibujo, la zona y el cartel de ayuda son elementos separados: si movés un botón, mové los tres. El
clic sigue a la zona. Un botón sin zona no se puede clickear.

Poné **lo que cambia** en `barra-frente.rml`. En las capas de atrás, algunos campos se ven con un cuadro de atraso.

La barra ocupa la franja de **y 432 a 480**. Más arriba empieza el mundo: un botón ahí arriba no frena el clic y el
personaje camina. Las ayudas y la lista de habilidades sí pueden salir por arriba.

Todo lo de la barra se puede mover, y lo que dibuja el juego sigue a su zona:

- la poción en 3D de un casillero (Q, W, E) mide 20 × 20 `dp` y sale 2 `dp` más abajo que la esquina de su zona
  `quickSlot`. Si tu casillero es más grande, poné dos zonas con el mismo número: la poción usa la primera, y el clic,
  las dos;
- el cartel de una habilidad sale sobre su celda: la de la barra (`skill`), las de la lista (`skillList`) y las órdenes
  del cuervo (`ravenOrder`). El ejemplo abre la lista en filas, centrada sobre la habilidad: tapa un pedazo del chat, y
  ahí el clic es de la lista. Si tu lista queda sobre la habilidad, poné una zona `skillHelp` más arriba: el cartel de
  la barra cuelga de ella y no tapa la lista. Esa zona no recibe clics.

Lo que cambia en el botón de amigos (su ventana abierta, un chat que espera, una carta sin leer) lo dibuja
`amigos-barra.rml`, de otra familia: si movés ese botón, movelo también ahí. Lo único que se queda en su lugar es la lista
de los chats abiertos (`lista-ventanas.rml`), que sale arriba de la barra, entre x 582 y 634.

La barra no recibe el mouse: cada `.rcss` de la barra necesita esto, y ningún elemento puede pedir
`pointer-events: auto`. Si no, la barra vuelve a season1.

```css
body { pointer-events: none; }
```

Por eso **no hay `:hover`** en la barra. Para marcar el botón que tiene el mouse encima, usá su campo de ayuda:

```xml
<img data-if="partyOpen || partyHelpShown" src="menu-grupo.png"/>
```

## El inventario

Cada zona de `inventario.rml` es una caja, un botón o la grilla. Si movés una, su clic y sus objetos en 3D van con ella:
el ejemplo tiene los anillos y las alas en otro lugar que season1. La cruz toma el clic en `close` también con la
ventana de un NPC abierta. season1 le agrega la zona `npcClose` porque en el original ese clic cae 5 `dp` a la derecha
del dibujo: tu piel no la necesita. Si copiaste `inventario.rml` de season1 y
movés la cruz, borrá la zona `npcClose` (o movela también). Tres cosas no cambian:

- la ventana mide 190 × 433 `dp`, y sus zonas van adentro;
- las doce cajas van arriba de la grilla, y las opciones del set, en los primeros 40 `dp`;
- la grilla mide 160 × 160 `dp`: 8 × 8 celdas de 20.

Los lugares de las celdas y los colores de sus marcas están en `celdas.rcss`. Si tu `inventario.rml` enlaza
`../season1/inventario.rcss`, tiene que enlazar también `../season1/celdas.rcss`: sin esa hoja las celdas se quedan sin
lugar y sin color, y no hay ningún aviso.

El tamaño de un objeto en 3D lo pone el juego. Con una caja más chica, el objeto se sale: unas alas miden casi 90 `dp`.

## Medidas, letras y dibujos

**Medidas.** Un `dp` es una unidad de una pantalla de 640 × 480. El juego la agranda hasta tu pantalla. La opción
"Tamaño de la interfaz" (75 a 150 %) agranda también tu piel, hasta donde entre.

**Tus dibujos** son PNG, al lado del `.rml`: `<img src="panel.png"/>`. El tamaño en pantalla se lo das en el `.rcss`.
El ejemplo los hace con 4 píxeles por dp, para que no se vean borrosos al agrandar. Si una caja cambia de tamaño, un
`ninepatch` estira el medio del dibujo y deja las esquinas como están: mirá `ventana` y `boton` en `amigos.rcss`.

**Los dibujos del juego** se piden como `Data/Interface/…`: `<img src="Data/Interface/Menu02.jpg"/>`.

**Las letras** se declaran en el `.rcss`, con el `.ttf` al lado y sin carpeta en `src`:

```css
@font-face {
    font-family: "MiLetra";
    src: "letra.ttf";
}
body { font-family: MiLetra; font-size: 8dp; }
```

Una piel con letras (`.ttf` u `.otf`) lleva al lado el texto de su licencia: un archivo con `LICENSE` en el nombre, o el
`OFL.txt` que traen las de Google Fonts. El paquete de Windows lo copia a `licenses/<piel>/`; sin él, no se arma.

**Lo demás** son los elementos comunes de RmlUi: imágenes, cajas, texto y transiciones. La referencia está en inglés:
[RML](https://mikke89.github.io/RmlUiDoc/pages/rml.html),
[RCSS](https://mikke89.github.io/RmlUiDoc/pages/rcss.html) y
[los `data-*`](https://mikke89.github.io/RmlUiDoc/pages/data_bindings.html). El cliente no dibuja `box-shadow`,
degradados (`linear-gradient` y parecidos) ni `filter`: las sombras y los degradados van pintados
dentro del PNG. Los dos simples, `horizontal-gradient` y `vertical-gradient` (de un color a otro), sí se dibujan. El test de pieles falla con un degradado o un `filter`, porque RmlUi avisa al dibujarlos.
`box-shadow` se ignora sin aviso.

**`transform`** mueve, gira y agranda lo que dibuja un elemento, sin volver a acomodar el documento: es lo indicado para
animar. Vale en el plano (`translate`, `rotate`, `scale`); la perspectiva y los giros en `x` o `y` no se dibujan. La zona
del juego (`mu-zone`) no se mueve con él, y un `mu-img` con `mode` sigue un
`translate` solo: con un giro o una escala se queda en su lugar. Un elemento que recorta (`overflow`, `clip`) deja de
hacerlo si él o uno de los que lo contienen tiene un `transform`: ponelo en lo de adentro. En una animación RmlUi calcula los
porcentajes de `translate` una sola vez, al empezar: si el tamaño del elemento cambia, animá `left` en porcentaje.

**Un texto que corre** (la marquesina) avanza con la letra del juego, que mide distinto que la tuya. Por eso el modelo
`slides` te da `run`: cuánto del camino hizo el aviso, de 0 (está por entrar por la derecha) a 100 (ya salió por la
izquierda). Con dos porcentajes, tu texto entra y sale junto con el del juego, mida lo que mida:

```xml
<div class="camino"> <!-- clip: always -->
    <div class="corre" data-style-left="(100 - queue.run) + '%'"> <!-- absolute, width: 6000dp -->
        <div class="ancho"> <!-- absolute, sin width -->
            <div class="texto" data-style-left="(0 - queue.run) + '%'">{{queue.notice}}</div> <!-- relative -->
        </div>
    </div>
</div>
```

Mové siempre con `left` o `top`: RmlUi no vuelve a acomodar ni a dibujar las letras. Por eso mismo el camino corta con
`clip: always`: `overflow: hidden` corta solo lo que sobraba la última vez que acomodó. El ejemplo completo está en
`marquesina.rml` y `marquesina.rcss` de `ejemplo`.

**Muchas cosas chicas que se mueven** (los nombres sobre las cabezas): `<body mu-merge="true">` junta lo que dibuja el
archivo en pocas órdenes. Se ve igual y cuesta menos. En una ventana quieta no hace falta. Con otro valor, o sin él, no
junta nada.

**Una `transition` en una lista** (`data-for`): cuando un renglón se va, RmlUi no mueve los elementos, les cambia el
dato, y cada uno queda con el renglón de al lado. Si el color dice qué es el renglón, no le pongas `transition`:
empezaría por el color del otro. Animá otra cosa, como la `opacity` de una luz.

**Lo que se dice sobre una cabeza** puede quedar más allá del borde de la pantalla: el juego frena cada caja recién al
dibujarla. Para que tu globo quede entero adentro y arriba de la barra, leé `heldLeft` y `heldTop` en lugar de `left` y
`top`: ya dejan lugar para una placa hasta 24 píxeles más ancha que la caja del juego de cada lado. `held` dice que el
globo no está sobre su dueño, por si tiene punta.

**Cada campo que leés de algo que se mueve cuesta en cada cuadro**, una vez por cabeza. Dejá las cuentas en el juego y
leé el resultado: con cuarenta personajes hablando, una docena de campos por globo es medio milisegundo más que tres.

**Los elementos de season1** repiten las cuentas del original. En una piel nueva usalos solo para sacar una celda de un
atlas (una imagen con muchos íconos en grilla), del juego o tuyo: el ejemplo dibuja así sus íconos de habilidades.

| Elemento | Qué dibuja | Atributos |
| --- | --- | --- |
| `mu-img` | una imagen, o una celda de un atlas | `src`, `rect` o `uv`, `cell`, `shape`, `tint`, `mode`, `canvas` |
| `mu-rect` | un rectángulo de un color | `color`, `shape`, `mode`, `canvas` |
| `mu-text` | un texto con la letra del juego | `text`, `font`, `text-color`, `background`, `align`, `box`, `tint`, `mode`, `canvas` |
| `mu-number` | un número con los dígitos del juego | `value`, `size`, `src`, `tint`, `mode`, `canvas` |
| `mu-labels` | muchos textos con un solo elemento (los nombres del piso); un hijo con `kind` da los colores de ese tipo | `labels`, `mode`, `cache`, `text-color`, `background`, `canvas` |
| `mu-names` | los textos de un `mu-labels` con la letra de tu piel, cada uno en su placa; un hijo con `kind` da el `color`, el `background-color` y la letra de ese tipo | `labels`, `letters` (la letra, en partes del renglón), `fade` (cuánto se desvanece la placa a los lados), `align` (qué es el `left` de cada texto: `left`, el de la caja que midió el juego; `center`, su medio; `start`, donde empieza tu letra), `canvas` |
| `mu-glyphs` | muchos pedazos de un mismo atlas de una vez: los números de daño | `glyphs` (te lo da el modelo), `rect`, `miss-rect`, `src`, `mode` |
| `mu-help` | el cartel de ayuda del original | `text`, `mode`, `canvas` |
| `mu-edit` | un campo donde el jugador escribe, con el cursor y la selección: con la letra del juego o, con `letters`, con la de tu piel | los que te da el modelo (los `…Text`, `…CaretRow` y demás de `contracts.md`), `letters`; sin `letters`, también `text-color` y `background` |

La propiedad `mu-letter-size` del `.rcss` cambia el tamaño de la letra de un `mu-text`. Qué valores toma cada
atributo está en los `.h` de [`engine/Gui/Season1/`](../../src/engine/Gui/Season1/).

**Para que lo que el jugador escribe salga con la letra de tu piel**, poné `letters` en el `mu-edit`:

```html
<mu-edit id="message-edit" letters="0.9" data-attr-text="messageText" data-attr-first-column="messageFirstColumn"
         data-attr-caret-place="messageCaretPlace" data-attr-caret-column="messageCaretColumn"
         data-attr-selection-start="messageSelectionStart" data-attr-selection-end="messageSelectionEnd"/>
```

```css
#message-edit {
    box-sizing: border-box; width: 178dp; height: 14dp; padding: 0 2dp;
    color: #ece6d6; caret-color: #f0d38a;
}
```

`letters` es el tamaño de la letra, en partes de un renglón del juego: crece con la pantalla igual que él. Va con punto
(`0.9`, no `0,9`): si no es un número mayor que 0, el registro lo dice y el campo queda con la letra del juego. La letra
es la `font-family` del elemento, y el cursor y la selección se miden con ella. `color` es el color del texto y
`caret-color` el del cursor; la selección es una banda de ese mismo color, tres veces más transparente. Sin
`caret-color`, los dos van con el color del texto.

El ancho que cuenta es el del elemento, sin su `padding`, que separa el texto del borde.

En un campo de un renglón, un texto más largo corre para que el cursor quede siempre a la vista. Para eso poné la
columna donde lo empieza el juego (`…FirstColumn`) y el lugar del cursor (`…CaretPlace`, que vale también mientras el
parpadeo lo apaga y `…CaretColumn` es -1): el texto se corre lo justo para que ese lugar entre con tu letra. Sin ellos,
el cursor puede quedar afuera.

En uno de varios (`data-attr-multiline` y `data-attr-row-height`, como el texto de una carta), los renglones los corta el
juego con su letra: el que en la tuya no entra se escribe un poco más chico. Dejale lugar a la barra, si tiene.

Lo que se puede escribir y lo que se manda no cambia.

## Ver los cambios

Con el juego abierto, **guardá el archivo**. En un segundo se ve:

- un `.rcss`: cambia el aspecto y la ventana queda como estaba (la pestaña abierta, por ejemplo);
- un `.rml`: la ventana se abre de nuevo;
- un PNG, nuevo o arreglado: se vuelve a leer. Si a la ventana le faltaba ese PNG o había vuelto a season1, se abre
  de nuevo.
- un `.po` de tu piel o de season1, en el idioma en que está el juego, nuevo o arreglado: se vuelven a leer las palabras
  y se abren de nuevo todas las ventanas.

El juego mira solo los archivos que las ventanas abiertas leyeron o pidieron. Si agregás un archivo que ninguna pidió
(un `.rml` nuevo, por ejemplo), apretá **Ctrl+R**: lee todo de nuevo.

**F12** muestra y esconde el depurador de RmlUi sobre la ventana de más adelante, sin contar la del cursor, que va
siempre arriba de todas: ahí ves cada elemento, su estilo y su caja. Mientras está abierto, esa ventana recibe el mouse.

Una letra es la excepción: si cambiás el `.ttf`, cerrá el juego y abrilo de nuevo.

## Si algo se rompe

El juego sigue andando: la familia de esa ventana sale entera de season1. El log dice qué falló. Por
ejemplo, si en `barra-frente.rml` a `<img id="posicion" src="posicion.png"/>` le falta el `>` del final:

```text
[warning] season1's barra-fondo, barra-medidores, barra and barra-frente open instead of skin mia's:
skins/mia/barra-frente.rml: XML parse error on line 29 of skins/mia/barra-frente.rml.
```

Arreglá el archivo y guardá: vuelve tu piel. No todos los `>` que faltan rompen el archivo: algunos RmlUi los deja
pasar, y la ventana se abre igual.

Un PNG que falta o con el nombre mal escrito también es una falla si la ventana lo necesita al abrirse. Si es de algo
que aparece después (una ayuda, por ejemplo), solo ese dibujo no se ve. En los dos casos el log lo nombra.

Agregá el PNG o corregilo. En un segundo la ventana se abre de nuevo, con tu dibujo. Si lo que estaba mal era el
nombre en el `.rml`, corregilo y guardá.

## Llevarla al juego

Primero corré el **test de pieles**. Abre todas las ventanas de todas las pieles y falla si alguna no carga, si un
`.rml` tiene un nombre que no es de ninguna ventana, si llama una acción que no existe o si lee algo de otra piel.

En Windows, `-Tests` corre todos los tests, este incluido:

```bat
Client\tools\windows\build.cmd -Tests
```

En Linux, solo este:

```bash
cmake --build --preset linux-x64-fastdebug --target test_skins
ctest --test-dir build/linux-x64-fastdebug -R "^Skins"
```

Después armá el paquete para jugadores, con el nombre de tu piel:

```bat
Client\tools\windows\build.cmd -Package -Define MU_SKIN=mia
```

El `main.exe` queda en `build\package\<nombre del paquete>\`, con su zip al lado. Lleva season1 y tu piel adentro:
no lee ninguna carpeta de pieles (la carpeta `Data` sí la lee), rechaza `--skin` y no tiene recarga ni depurador. Un
aspecto nuevo es una versión nueva del cliente.

Para seguir editando tu piel, corré `build.cmd` de nuevo, sin `-Package`: el paquete y el build de desarrollo usan el
mismo `main.exe`.

CMake se acuerda de `MU_SKIN`: los builds siguientes en esa carpeta siguen con `mia`, también el de desarrollo cuando
no le pasás `--skin`. Para volver, pasá `-Define MU_SKIN=season1` una vez.
