# Client

Reimplementación del `main.exe` de MU Online 1.02 (build `c32bbd5f…`): el programa del jugador.
Se conecta al ConnectServer, elige un GameServer, hace login y muestra la selección de personaje y
el mundo 3D. En C++20, para Windows y Linux, con SDL3 y OpenGL 3.3.

La regla, desde el 2026-12-08 ([ADR 0032](../docs/adr/0032-no-original-mode.md)): **moderno, con el
contrato del servidor intacto**. Los bytes en la red, los tiempos que controla el servidor y la
lectura de los archivos `Data\` del cliente original son los del original; todo lo demás es moderno
y no hay un modo que vuelva al `main.exe` tal cual. El research y las trazas del VM quedan como la
referencia de los tests.

Qué hace el original, byte a byte, está en el [research](docs/research/README.md) (un archivo por
tema), reconstruido desde la carpeta `client-research/` de
[EmaNLJN/mu-server-repack-research-102i](https://github.com/EmaNLJN/mu-server-repack-research-102i).
Qué hace MuRet y en qué orden está en el
[roadmap del cliente](../docs/superpowers/specs/2026-10-30-cliente-design.md).

La `Data\` del cliente original está en [`assets/Data/`](assets/README.md), tal cual: es el
original que MuRet reimagina y la base de los tests. El cliente igual la lee de la carpeta que se
le pase (`--data` o `[Data] Path`).

## Estado

Ola CL1: `Main` abre una ventana SDL3 de 640×480 con OpenGL 3.3 core, la limpia de un color e
imprime `GL_VERSION` y `GL_RENDERER`; todavía no se conecta. `ClientLib` resuelve rutas de `Data\`
como Windows (sin distinguir mayúsculas) y lee desde sus bytes `Text.bmd`, `Gate.bmd`, `Item.bmd`
y `Skill.bmd`, con el XOR3 y el checksum de las tablas `.bmd`, y el terreno de un mundo:
`EncTerrain<N>.map` (las capas de tiles), `EncTerrain<N>.att` (los atributos) y `EncTerrain<N>.obj`
(los objetos), con su cifrado K16, `TerrainHeight.OZB` (las alturas) y `TerrainLight.OZJ` (la luz).
De las texturas, el OZT (un TGA de 32 bits, en RGBA) y el OZJ (un JPEG, en RGB, con libjpeg-turbo),
en un buffer de lados potencia de 2 como el del original. Con eso termina el código de la CL1:
`message.wtf` no entra, porque es del launcher y `main.exe` no lo lee. La próxima es la CL2, el
protocolo sin red, con su [plan](../docs/superpowers/plans/2026-11-02-ola-cl2-protocolo-sin-red.md).

Desde la CL2.5, `Protocol/Connection` lee y escribe los paquetes del login, campo por campo y sin
red: pedir la lista de servidores (`F4 02`), leerla (`F4 06`), elegir uno (`F4 03`) y leer su
dirección, el saludo del GameServer (`F1 00`), el login (`F1 01`) y su respuesta, el aviso del
checksum malo (`F1 03`) y el keepalive (`0E`). Lo que sale es un `Outgoing`: el paquete, con el
XOR32 si lo lleva, y si va en claro o como C3. La versión y el serial del original están en
`Protocol/Session/BuildConstants.h` (la config puede dar otros: `[Server] Version` y `Serial`), y
el XOR3 pasó a `Core`, porque lo usan las tablas y el login.

Desde la CL3.1, la ventana y el contexto GL salieron de `main.cpp` a `Platform/`: `SdlContext`
(el `SDL_Init` y el `SDL_Quit`), `Window` (la ventana con su contexto 3.3 core, la tabla de GL de
`GlLoader` y el VSync de `SwapInterval`) y `PumpEvents`, que pasa los eventos de SDL a
`Platform::WindowState`. `Platform/Sdl/` es la biblioteca `Platform`, la que ve SDL3 para la ventana
(`Audio` la ve para el sonido): `Engine` y `ClientLib` no la ven, y sus tests corren sin ventana. `main.cpp` queda en el armado, por fases, como los
pasos de `WinMain` en MuMain: la config antes de `SDL_Init`, el log, la ventana y el bucle. La
escena de prueba (`Scenes/TestScene`) y el medidor de `--stats` (`App/FrameRateMeter`) tienen su
archivo y sus tests.

Desde la CL4.5, con un host, `Main` se conecta: la `ServerSession` va del ConnectServer al login
aceptado en el GameServer y después manda el keepalive cada 20 s, consultada por el bucle en cada
frame. En la CL4 la cuenta salía del entorno y se elegía el primer servidor de la lista; desde la
CL5.4, la sesión la empieza la escena de login al entrar, y desde la CL5.5 espera al jugador.

Desde la CL5.1, lo que dibuja con OpenGL es la biblioteca `OpenGL` (`src/engine/Render/Gl/`), la única
con GL además de `Platform`: `Engine` y `ClientLib` siguen sin verlo. Trae el shader del 2D, `GlTexture`
(sube una textura de la CL1 con su filtro y su wrap), un framebuffer para leer lo dibujado y
`GlRenderer`, que dibuja triángulos en píxeles con la y para arriba. La tabla de GL es la X-macro de
`Platform/Sdl/GlFunctionList.h`: una función nueva es una línea ahí.

Las texturas de una escena son un juego, un dato (`Scenes/TextureSets.h`, el del login y el de la
carga): `Data::Textures::LoadTextureSet` las busca en `Data\` como el original (el nombre hasta el
primer punto y `.OZJ` u `.OZT`) y las lee, y `Gl::TextureTable` las sube a la tabla de la escena,
por el slot del original.

Desde la CL5.3, el texto (`Render/Text/`): las cuatro fuentes de `WinMain` con su alto por el
ancho de la pantalla (`FontSet`), los cambios de color `0x02` del chat (`InlineColors`), dónde va un
texto y cómo se corta en cajas de 256 columnas (`TextLayout`), y `FreeTypeRasterizer`, que mide y
dibuja con FreeType en un bit, detrás de `IGlyphRasterizer`. `TextCache` rasteriza cada texto una
vez por fuente y colores, guarda sus cajas de 256 × 32 en los slots del texto de la tabla (después
de los 1.845 del original) y las dibuja con el `SpriteBatch`. La fuente sale de `[Video] FontFile`;
sin la clave, `App::ChooseFontFiles` busca la cara del original en la lista de fuentes de Windows
(`Platform/Sdl/SystemFonts.h`), y en Linux es un error que nombra la clave. En el `Text.bmd` del
laboratorio la cara está vacía: con esos datos, también en Windows hace falta `FontFile`. El
cliente dibuja texto desde la CL5.4, que conecta todo esto en `main.cpp`.

Desde la CL5.4, con una carpeta de datos (`--data` o `[Data] Path`), `Main` corre las escenas del
original en un `Scenes::SceneManager`, con la tabla de transiciones de `DAT_006d5dc8`: la carga
(`LoadingScene`, con su UI de 800 × 600 y la barra), el login (`LoginScene`: los fondos, la arena
y los tres textos de abajo, con la versión del original, 1.02i) y una selección vacía, adonde va el login
aceptado. Antes de la ventana lee `Text.bmd` y elige la fuente, como `WinMain`. El mundo detrás
del login es un dato de la escena (el mapa 55, `World56`), que dibuja la CL7; hasta entonces, ahí
queda el negro. Sin carpeta de datos, `Main` sigue con la escena de prueba, como en CI.

Desde la CL5.5, el login tiene su UI (`UI/`): la lista de servidores cuando llega, la ventana de la
cuenta y la clave cuando el GameServer saluda, y los avisos de `Text.bmd`, cada uno con su OK. La
`ServerSession` espera al jugador en dos estados, `ChoosingServer` y `WaitingCredentials`, y la
escena abre la ventana que va cuando el estado cambia. Las ventanas se atienden en el paso, con el
mouse en píxeles del framebuffer y el texto tecleado de SDL, que `Main` prende solo mientras está la
ventana de la cuenta. Un login rechazado muestra su aviso y vuelve a la cuenta, por la misma
conexión; el OK del aviso de una conexión que falló cierra el juego, como el original (Q-C69). Para
depurar la red sin la UI, `--auto-login` elige el primero de la lista y entra con la cuenta del
entorno, como en la CL4.

Desde la CL6.3, el login aceptado lleva a la selección de personaje del original. Los modelos
`.bmd` se leen en `Data/Models/` (CL6.1). La pose, el skinning, el avance de la animación y los
pases de brillo se calculan en la CPU, en `Render/Models/` (CL6.2), y se comparan vértice por
vértice con las trazas de GL. La selección pide la lista (`F3 00`) y pone a cada personaje en su
lugar, animado, con su clase y su equipo (`GameLogic/CharacterAppearance`). Lleva el contorno el
que está bajo el mouse; un clic elige uno, y Enter o el doble clic entran. La carga del mundo
dibuja su frame, y la escena del juego manda el `F3 03`. El terreno detrás de la selección y el
mundo son de la CL7: hasta entonces, el juego queda en negro.

Desde la CL6.4, el login dibuja en su pase 3D el logo (`Logo03.bmd`, un objeto del mundo) y el
personaje de la clase 4 montado en el caballo oscuro, con la luz del terreno del mapa 55 en su lugar
(`World/TerrainLighting`), como el original. El logo se aclara en los primeros 40 pasos, el
personaje hace uno de sus dos gestos cada tanto (`Scenes/LoginModels`) y el caballo aparece de a
poco y lo sigue (`Scenes/DarkHorse`).

Desde la CL6.5, la selección tiene la barra de abajo del original (`UI/SelectionBar`): conectar
entra como Enter, y borrar pide la confirmación y el código y manda el `F3 02`; con la respuesta, el
personaje se va de la selección o sale el aviso que diga el GameServer. Crear abre su ventana, con
las clases que deja la cuenta y los chequeos del nombre del original (`FilterName.bmd`), y manda el
`F3 01`, con la vista previa del personaje de cada clase. El botón del menú no hace nada (CL8).

Desde la CL6.6, el Dark Lord y la clase 3 llevan su tela: la capa y las dos telas de adelante del
Dark Lord, y la de la clase 3, simuladas en cada frame dibujado como el original (`Render/Models/Cloth`
y `Scenes/CharacterCloth`), en el login y en la selección. Dan lo mismo que el código real del
`main.exe`, emulado, bit a bit (`tests/vectors/cloth`). Los 30 destellos de la primera tela todavía no
se dibujan (son de los efectos).

## Auditoría y mantenimiento

La [auditoría de C++20 y contrato 1.02i del 2026-11-03](../docs/audits/2026-11-03-cliente-cpp20.md)
registra los hallazgos, sus reproducciones y los límites de verificación. El
[plan de seguimiento](../docs/superpowers/plans/2026-11-03-seguimiento-auditoria-cliente.md)
los separa en tareas y PR por concepto de CL3.4 y CL5.1; las correcciones siguen pendientes.

## Compilar y correr

Hace falta vcpkg (las dependencias, SDL3, libjpeg-turbo, glm, FreeType y GoogleTest, están en
`vcpkg.json` y se bajan solas al configurar) y la variable `VCPKG_ROOT` apuntando a su clon; ver
el [README raíz](../README.md#compilar).
Desde la raíz del repo:

```bash
cmake --preset linux-x64-debug
cmake --build --preset linux-x64-debug
./build/linux-x64-debug/bin/main              # corre hasta que se cierre la ventana
./build/linux-x64-debug/bin/main --frames 60  # dibuja 60 frames y sale
./build/linux-x64-debug/bin/main --stats      # FPS y pasos por segundo cada 5 s
./build/linux-x64-debug/bin/main --audit-gui  # desarrollo: sobre la escena solo arenas y documentos
```

Al salir, `Main` imprime los frames y los pasos que corrió. El cliente corre siempre a 60 FPS
([ADR 0030](../docs/adr/0030-sixty-fps-and-original-pace.md), [ADR 0032](../docs/adr/0032-no-original-mode.md)):
la lógica va a 60 pasos por segundo, con un dibujo por paso y VSync; en Linux con Xvfb (sin retrazo, así que VSync no frena), `--stats`
da 60 FPS y 60 pasos por segundo. Con VSync apagado, `--max-fps` (o `[Video] MaxFps`) le pone un
tope a los dibujos, como el `FpsCap` de MuMain, que tampoco topea por defecto y también va solo con
VSync apagado; como cada dibujo sigue a un paso, no pasan de 60 por segundo. Con VSync el tope no se
usa (el log lo dice): el swap ya frena al refresco. En Windows queda por probar a mano (Emanuel).

En Windows: `cmake --preset windows-x64`, `cmake --build --preset windows-x64-debug` y
`build\windows-x64\bin\Debug\main.exe`. Or, in one command, `Client\tools\windows\build.cmd` (the
[root README](../README.md#windows-in-one-command)).

A `-O0` Debug build spends about 40 ms of CPU on a frame with 40 monsters on screen, the whole
budget of a frame, mostly in standard-library calls that are not inlined
([ADR 0026](../docs/adr/0026-keep-the-standard-library.md)). To play or step through the game at
speed on Linux, use `linux-x64-fastdebug`: Debug with `-Og`, about 5 times faster, in the same build
time (`cmake --preset linux-x64-fastdebug`, `cmake --build --preset linux-x64-fastdebug` and
`./build/linux-x64-fastdebug/bin/main`). On Windows, `cmake --build --preset
windows-x64-relwithdebinfo` builds `build\windows-x64\bin\RelWithDebInfo\main.exe`, optimized
with debug symbols but without MSVC's iterator checks; it is not measured yet and CI does not build
it. CI keeps building Debug, with its checks.

The lab server expects another shape of some packets (the 0xAA XOR of what it sends and a few
remapped opcodes, what `FoxAnti.dll` does to the original). That layer is the CMake option
`MU_XOR_REMAP`, on by default. For a server that speaks like `main.exe`, configure with
`-DMU_XOR_REMAP=OFF` (on Windows, `build.cmd -NoObfuscation`): `Main` is built without the layer's
code (the `XorRemap` library and its tests are not built). The `.ini` has no key for it:
`[Server] Obfuscation` is now an error that names the option.

The interface's skins (`Client/assets/Interface/skins/`) are read from that folder in a development
build, the default (`MU_SKIN_FOLDER` on). With `-DMU_SKIN_FOLDER=OFF`, which `build.ps1 -Package`
passes, `Main` carries them inside instead: season1 and the skin the cache variable `MU_SKIN` names
(`season1` by default), as a player gets them (`cmake/EmbedSkins.cmake`); the package has the licence
texts of their fonts in `licenses/`. A development build reads
the folder at the repository's path fixed when CMake configured it, so a copy of it run elsewhere,
without that repository, finds no skin: it warns (`the skins have no folder skins/...`) and opens no
options panel. Players get builds with `MU_SKIN_FOLDER` off ([ADR 0036](../docs/adr/0036-rmlui.md)).
Para cambiar una ventana, seguí la guía [Cómo cambiar una ventana](assets/Interface/README.md).

Los headers de la biblioteca estándar (y GoogleTest en los tests) se precompilan
(`cmake/PrecompiledHeaders.cmake`): un build limpio usa como un cuarto menos de CPU. Para compilar
como el job de Linux del CI, que verifica que cada archivo incluya lo que usa, configurá con
`-DMU_PRECOMPILED_HEADERS=OFF`. Ese job corre además `misc-include-cleaner` de clang-tidy 18
sobre `Client/`; cómo correrlo a mano lo dice la regla 7 de
[`docs/CODING_RULES.md`](../docs/CODING_RULES.md).

## Correr y configurar `Main`

What depends on the place (the server, the data folder, the video) comes from the command line or from
`muret-client.ini`: the command line overrides the config, and the config the defaults. Everything is checked before
the window opens, and an error ends `Main` without opening anything: a command line error with `Main:` and the usage
(below), and one of the config or of a path with `[error]` and the key or the path. With no arguments and no config,
`Main` runs with the defaults, as in CI.

The options follow each system's convention (AR1.3). On Linux they are GNU options: `--name value` or `--name=value`,
and `--` ends them; an argument that is not an option is ignored, the launcher's `connect /u<host> /p<port>` too.
Windows also takes `/name value` and `/name:value`, with the name in any case, and the launcher's form. `--help` (`-h`,
and `/?` on Windows) lists every option and `--version` prints the version, both to stdout with exit code 0. A usage
error (an unknown option, a missing or bad value, a repeat) prints `Main:` and what is wrong, then the same usage, to
stderr with exit code 2.

| Opción | Qué hace |
| --- | --- |
| `--help`, `--version` | the usage with every option, or the version, and exit 0 |
| `--auto-enter` | enter the world with the first character as soon as the selection has its list, without clicks (it waits 120 steps first). It is for the crowd scene, `tools/crowd/README.md`; with `--auto-login` the client goes from the server list to the world by itself |
| `--auto-login` | with a server, pick the first one in the list and log in with the account and password from the environment, without the UI (the section below). Without a server, from the command line or `[Server] Host`, it is an error |
| `--host <host> --port <port>` | the ConnectServer, instead of `[Server] Host` and `Port`. The port goes from 1 to 65535, and the host from 1 to 255 bytes of visible ASCII: an IP or a name, which goes in punycode with accents (Q-C37). One without the other is an error |
| `connect /u<host> /p<port>` | Windows only: the server, as the launcher passes it. `connect` is optional, the letters go in any case and order, and the value is attached to the letter, with the same limits as `--host` and `--port`. One without the other, a repeat, `/y`, `/z` or this form together with `--host` is an error (Q-C36). Linux ignores it |
| `--config <ruta>` | lee esa config en vez de `muret-client.ini`; si no existe, es un error que la nombra |
| `--data <ruta>` | la carpeta de datos del cliente original, en vez de `[Data] Path`; si no existe o no es una carpeta, es un error que la nombra (Q-C35) |
| `--display-mode <modo>` | cómo cubre la pantalla, en vez de `[Video] DisplayMode`: `windowed` (por defecto, la ventana con marco), `borderless` (sin bordes sobre el escritorio, al tamaño del escritorio, sea cual sea `--resolution`; si el escritorio pasa del tope de 1920 × 1080, pantalla completa al tamaño que toma su lugar) o `fullscreen` (la pantalla pasa al modo del monitor más cercano a `--resolution`) |
| `--resolution <W>x<H>` | el tamaño de la ventana, en vez de `[Video] Width` y `Height` (`1920x1080` o `1920×1080`); vale lo mismo que en la config |
| `--renderer <modo>` | con qué dibuja, en vez de `[Video] Renderer`: `opengl` (por defecto), `gpu` (SDL GPU, experimental) o `auto` (prueba SDL GPU y, si no abre, OpenGL). Para probar el experimental: `main --renderer gpu` |
| `--max-fps <N>` | el tope de FPS con VSync apagado, en vez de `[Video] MaxFps`: 0 (sin tope), o de 25 a 1000. Después de dibujar, `Main` duerme hasta la meta del frame: 1 s / N después de la del anterior, o de donde terminó el anterior si se pasó. Así lo que corre entre frames no se suma, y el tope nunca da menos FPS que no tenerlo. Con VSync no se usa. |
| `--render-scale <N>` | la parte de la ventana a la que se dibuja el 3D, en vez de `[Video] RenderScale`: de 50 a 100 (por defecto 100). Solo con SDL GPU: el mundo se dibuja más chico y se estira a la ventana, y la interfaz queda al tamaño de la ventana, como el RenderScale de MuMain. Con OpenGL se avisa en el log y se dibuja al 100 %. |
| `--sharpness <N>` | cuánto afila FSR 1 (su RCAS) el 3D, en vez de `[Video] Sharpness`: de 0 (por defecto, sin afilar) a 100. Solo con SDL GPU, como el Sharpness de MuMain; también al 100 % de escala. Con OpenGL se avisa en el log y no se aplica. |
| `--interface-scale <N>` | cuánto crece o se achica la interfaz, en vez de `[Video] InterfaceScale`: de 75 a 150 (por defecto 100), como el UIScalePercent de MuMain. Multiplica los techos: la barra y las ventanas del centro paran en 2×, las ventanas de los costados y las letras en 2,25×, y nunca pasan lo que entra en la pantalla (ADR 0031, decisión 10). A 1920 × 1080, con 115 o más la interfaz queda como antes del techo. |

Las rutas de `--config` y `--data` se toman desde la carpeta actual, como cualquier argumento.
En Windows llegan en UTF-8, como las de la config, así que andan aunque tengan letras que no están
en la página ANSI; en Linux van tal cual las da el sistema, también un nombre que no es UTF-8.
Cada opción va una vez: una repetida es un error. Dos límites de Windows:

- Una `\` justo antes de una comilla cuenta como una comilla de verdad, y la parte entre comillas
  sigue abierta: `--data "C:\MU\Data\" --frames 60` llega como un solo argumento,
  `C:\MU\Data" --frames 60`, y las opciones que siguen se pierden. Va `"C:\MU\Data\\"` (dos `\`)
  o `"C:\MU\Data"`, sin la última.
- Un nombre con una mitad de UTF-16 suelta (NTFS lo deja, pero no es texto) llega con esa mitad
  cambiada por U+FFFD, porque SDL la cambia al pasar a UTF-8: el error dice que la ruta no existe.

Por ejemplo:

```bash
./build/linux-x64-debug/bin/main --host 127.0.0.1 --port 44405 --data /path/to/Data
./build/linux-x64-debug/bin/main --config ~/mu/otra.ini
```

Sin host no es un error: `Main` no mira el entorno ni las claves, y corre sin un servidor, como en
CI.

### Con la carpeta de datos: la carga y el login

Con `--data` (o `[Data] Path`), `Main` lee `Local\Text.bmd` y elige la fuente antes de abrir la
ventana, y corre la carga y el login con las texturas de esa carpeta. Sin `Text.bmd`, o sin una
fuente, termina con un error que lo dice. La fuente va en `[Video] FontFile` de
`muret-client.ini`: en Linux siempre, y en Windows también con la de `assets/Data/`, cuya cara
está vacía. Por ejemplo, en Linux:

```ini
[Video]
FontFile = /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
```

```bash
./build/linux-x64-debug/bin/main --data /path/to/Data
```

Se ve la carga (cinco imágenes y la barra, que avanza una vez por paso, así que dura menos de
medio segundo) y el login: los fondos, la arena que corre y los tres textos de abajo, con la
versión del original, "1.02i" (la de MuRet la da `Main --version`). Una textura que falta corta
`Main` con su nombre. Con un host, además, la escena de login conecta al entrar y muestra su UI: la lista de servidores, un
clic en un grupo y otro en un servidor, y la ventana de la cuenta y la clave (Tab cambia de campo
y Enter manda). Con el login aceptado pasa a la selección, que pide la lista de personajes y los
muestra en sus lugares (CL6.3).

### Con un servidor: la cuenta y las claves

Con un host, de `--host` o de `[Server] Host`, `Main` necesita antes de abrir la ventana las claves
de la conexión y, con `--auto-login`, antes que ellas, la cuenta y la clave del entorno:

1. Solo con `--auto-login`: la cuenta y la clave del login, en `MU_CLIENT_ACCOUNT` y
   `MU_CLIENT_PASSWORD`. Sin `--auto-login` se teclean en la ventana de la cuenta y el entorno
   no se mira. No van en la config, que es un archivo, ni en la línea de comandos, que queda en el
   historial y en `ps`. Cada una va de 1 a 10 bytes, el campo del login: si falta, está vacía o
   pasa de 10, el error nombra la variable y nunca trae su valor. Se cargan sin que se vean en la
   pantalla:

   ```bash
   IFS= read -rs -p "cuenta: " MU_CLIENT_ACCOUNT; echo
   IFS= read -rs -p "clave: " MU_CLIENT_PASSWORD; echo
   export MU_CLIENT_ACCOUNT MU_CLIENT_PASSWORD
   ```

   ```powershell
   # -MaskInput es de PowerShell 7.1 o más nuevo.
   $env:MU_CLIENT_ACCOUNT = Read-Host "cuenta" -MaskInput
   $env:MU_CLIENT_PASSWORD = Read-Host "clave" -MaskInput
   ```

   Con `IFS=`, `read` no les saca los espacios del principio ni del final. Al terminar, la clave
   se borra del entorno de la consola: `unset MU_CLIENT_PASSWORD` en bash, o
   `Remove-Item Env:MU_CLIENT_PASSWORD` en PowerShell.

2. Las claves de la conexión con el GameServer, `Enc1.dat` y `Dec2.dat`, de la carpeta de datos
   (`--data` o `[Data] Path`), sin mirar mayúsculas. Sin carpeta, o si alguna no está o no carga,
   el error nombra las dos y dice qué pasó con cada una. No se versionan (D-C7).

Con eso, `Main` arranca la red del sistema y la sesión, y el log dice cada paso: "se conecta al
ConnectServer", "conectó con el ConnectServer", "la lista trae N servidores: se espera la
elección", "se elige un servidor: se pide su dirección", la dirección del GameServer (sin
decirla), "el GameServer saludó: se espera la cuenta y la clave", "se manda el login", "el
GameServer aceptó el login". "se encoló el keepalive para el GameServer" aparece cada 20 s con el GS
abierto, también esperando cuenta y clave, y una vez adicional al aceptar el login. La
lista y la cuenta esperan al jugador sin tope; las respuestas de los servidores, 30 s. Ni la
cuenta ni la clave ni las direcciones van al log, tampoco lo tecleado. Un login rechazado muestra
su aviso y, con su OK, la cuenta otra vez, con el foco donde va. Si la conexión falla (un servidor
que rechaza, otra versión, una conexión que se pierde, o 30 s sin respuesta), el log dice qué y
la escena muestra el aviso de la conexión: su OK cierra el juego, como el del original (Q-C69). La
sesión no se reconecta sola. Con un servidor ocupado, la lista vuelve a pedirse y se elige otro
(Q-C71); cancelar en la cuenta vuelve a la lista.

### Contra el servidor del laboratorio (a mano)

CI no tiene la VM del laboratorio, así que el login de punta a punta se prueba a mano. Son el paso
4 de la CL4.5, en el
[plan de la CL4](../docs/superpowers/plans/2026-11-02-ola-cl4-red-del-cliente.md), y el paso 10
de la CL6.3 y P-C16 de la CL6.5, en el
[plan de la CL6](../docs/superpowers/plans/2026-11-03-ola-cl6-modelos-y-seleccion.md). Lo que
falta correr está en P-C16 y P-C21 del [08](docs/research/08-pendientes.md).

1. Levantar la VM del laboratorio con el ConnectServer y el GameServer andando. La cuenta de
   prueba necesita personajes de clases distintas y con algo de equipo: se crean antes con el
   cliente original, porque los que crea MuRet salen sin equipo, como en el original (Q-C103).
2. Correr, con la IP del ConnectServer de la VM y la carpeta `Client/assets/Data`, que trae
   `Enc1.dat` y `Dec2.dat`:

   ```bash
   ./build/linux-x64-debug/bin/main --host <CS ip> --port 44405 --data Client/assets/Data
   ```

   En Windows, lo mismo con `build\windows-x64\bin\Debug\main.exe`, o con `[Server] Host`,
   `[Server] Port` y `[Data] Path` en el `muret-client.ini` junto al ejecutable. Desde la CL5.4,
   con la carpeta de datos corren la carga y el login, así que la config necesita
   `[Video] FontFile` (la sección de arriba), también en Windows.

3. En la lista, un clic en el grupo y otro en el servidor. En la ventana de la cuenta, teclear
   una cuenta del laboratorio con una clave mala y Enter: sale el aviso de la clave, y su OK
   vuelve a la cuenta con el foco en la clave. Teclear la buena y Enter: el log dice "el
   GameServer aceptó el login", "se pide la lista de personajes", "la lista trae N personajes: se
   espera la elección" y "la selección tiene N personajes". Con `--auto-login` y la cuenta en el
   entorno (la sección de arriba), lo mismo sin teclear, salvo la clave mala.
4. En la selección: cada personaje de la cuenta en su lugar, con su clase y su equipo, animado y
   parado; el que está bajo el mouse con el contorno; un clic lo elige (se ve más claro) y un clic
   en el vacío lo suelta.
5. Crear y borrar (P-C16, de la CL6.5), con nombres de prueba inventados para la ocasión. El botón
   de crear de la barra abre la ventana: elegir cada clase (la vista previa cambia y saluda) y
   anotar cuántos frames tarda el saludo. Un nombre de menos de 4 bytes y OK: sale el aviso del
   nombre corto, y su OK vuelve a la ventana. Uno que pase y OK: el log dice "se pide crear un
   personaje de la clase N" y "se creó el personaje del lugar X", o "el GameServer no creó el
   personaje: R", con su aviso. Repetirlo con un nombre que ya exista y anotar R. Elegir el nuevo y
   el botón de borrar: el aviso pide el código; con uno malo, anotar el resultado; con el bueno, el
   log dice "se pide borrar el personaje del lugar X" y "se borró el personaje del lugar X". Con el
   aviso del borrado abierto, probar un clic sobre otro personaje antes de que llegue la respuesta,
   y anotar cuál se borra. Capturar la barra, los avisos y la ventana con la vista previa en
   640 × 480 y en 800 × 600, y hacer lo mismo con el cliente original. El log no trae el nombre ni
   el código.
6. Con uno elegido, Enter: el log dice "se elige el personaje del lugar X para entrar al mundo" y
   "se entra al mundo con el personaje del lugar X", se ve un frame de la carga del mundo (las
   cuatro `LSBg`) y después el negro del juego. El log del GameServer muestra que ese personaje
   entró. Cerrar y repetirlo con doble clic en vez de Enter, y con el botón de conectar de la
   barra.
7. Sin `--auto-login`, dejar la ventana de cuenta y clave abierta durante dos minutos antes de
   escribir: debe conservarse y el log debe registrar "se encoló el keepalive para el GameServer" cada
   20 s. Repetir dejando abierto un aviso de cuenta/clave vacía y uno de login rechazado. Después
   autenticar: sale un keepalive inmediato y continúa el período anterior, por lo que el siguiente
   puede tardar menos de 20 s. No debe aparecer "se perdió la conexión con el GameServer" durante
   la espera normal. Use a build with `MU_XOR_REMAP` on, the default, which is what the lab's GS
   expects. Un cierre remoto todavía requiere revisar su causa en el servidor.
8. Cancelar: en otra corrida, en la ventana de la cuenta, el botón de cancelar (o Esc). El
   original cierra el GameServer, vuelve a conectar al ConnectServer y muestra la lista otra vez
   (06 § La cuenta y la clave). Anotar si MuRet vuelve a la lista o se cierra, y si antes sale un aviso.
   Hacer lo mismo con el cliente original en la VM.
9. Cerrar la ventana y, si se usó `--auto-login`, borrar la clave del entorno
   (`unset MU_CLIENT_PASSWORD`).

El log (`muret-client.log`, junto al ejecutable) no trae la cuenta, la clave ni las direcciones:
se puede compartir. Las capturas de pantalla quedan fuera de Git.

Si se captura el cable para comparar el login y el keepalive con los de la sesión real del 04
(P-C05), la captura queda fuera de Git, porque se descifra con las claves reales, y la comparación
se mira sin imprimir la cuenta. Acá se anota solo el resultado: todavía no se corrió. Sin la VM, la
UI de la CL5.5 se probó contra un ConnectServer y un GameServer falsos en 127.0.0.1 (la lista, la
elección, la cuenta, un login rechazado, cancelar y el aviso que cierra el juego), con las
capturas fuera de Git.

### `muret-client.ini`

`Main` lo busca junto al ejecutable (la carpeta que da `SDL_GetBasePath`), no en la carpeta
actual. Si no está, usa los valores por defecto; con `--config`, el archivo tiene que existir. Una
carpeta en su lugar, un archivo de más de 64 KiB o uno que no se puede leer son errores.
El panel de opciones (Esc → Opciones, en el login, la selección y el juego) aplica lo que se cambió
y lo guarda ahí, de una vez, solo al tocar Aceptar; Cancelar, Esc y la X lo descartan. La
resolución, el modo de pantalla, el tamaño de la interfaz, la sincronía vertical, el tope de FPS, la
escala de render, la nitidez y los gráficos modernos (con SDL GPU), el brillo, el volumen y los dragones de la barra se
aplican en el momento, con el juego andando, y los efectos y la música se apagan y se vuelven a
encender en el momento si el juego arrancó con ellos; los que arrancaron apagados (no se cargó nada
para ellos), al arrancar otra vez, igual que los gráficos modernos si el juego dibuja con OpenGL: entonces el panel dice
«Se aplica al reiniciar el juego.». Si
Aceptar cambió la resolución o el modo de pantalla y con eso la ventana cambió de tamaño o de modo,
una ventana pregunta «¿Mantener esta resolución?» durante 15 s: Mantener o Enter guardan el ancho, el
alto y el modo juntos, para que el próximo arranque abra esa pantalla; Volver, Esc, el tiempo, dejar
la escena o cerrar el juego vuelven a la pantalla de antes, y la config se queda con la de antes. Sin
bordes, la ventana cubre el escritorio con cualquier resolución: otra resolución no cambia nada en
pantalla, no pregunta y se guarda en el momento. Una pantalla que la ventana no puede tomar (un modo
que el monitor no tiene) no cambia nada ni se guarda, y el log dice por qué. La fila de resolución
muestra la elegida en ventana y sin bordes; en pantalla completa la ventana toma el modo del monitor
más cercano, que puede ser más grande, y la fila muestra el que quedó, también al arrancar ([ADR
0031](../docs/adr/0031-screen-layouts.md), decisión 11). Si no se puede escribir, lo dice el log y el
juego sigue.
Todas las claves son opcionales:

```ini
[Server]
Host = 127.0.0.1         ; de 1 a 255 bytes, sin espacios
Port = 44405             ; de 1 a 65535
Version = 10209          ; la versión que espera el servidor (su ClientExeVersion)
Serial = MULORDSVERSAO102 ; el serial que espera el servidor (su ClientExeSerial)
TextEncoding = windows-1252 ; la codificación de los textos del servidor (ver la tabla)

[Data]
Path = C:\MU\Data        ; la carpeta de datos del cliente original
TextEncoding = windows-1252 ; la codificación de los textos de los archivos de datos (ver la tabla)

[Video]
Width = 640
Height = 480
DisplayMode = windowed   ; windowed, borderless o fullscreen
VSync = on               ; on (por defecto), adaptive u off
MaxFps = 0               ; tope de FPS con VSync off: 0 (sin tope), o de 25 a 1000
RenderScale = 100        ; la parte de la ventana a la que se dibuja el 3D: de 50 a 100 (solo SDL GPU)
Sharpness = 0            ; cuánto afila FSR 1 el 3D: de 0 a 100 (solo SDL GPU)
InterfaceScale = 100     ; cuánto crece o se achica la interfaz: de 75 a 150
ItemGlow = 4             ; cuánto brillan los ítems: de 0 a 4
FontFile = letra.ttf     ; la fuente TrueType del texto
BoldFontFile = negrita.ttf ; su negrita (sin darla, se ensancha la de FontFile)

[Audio]
SoundOnOff = 1           ; efectos: 1 encendidos, 0 apagados
MusicOnOff = 1           ; música: 1 encendida, 0 apagada
Volume = 5               ; el volumen de los efectos: de 0 a 9
MasterVolume = 100       ; todo el sonido, de 0 a 100 (%)
MusicVolume = 100        ; la música, de 0 a 100 (%)
AmbienceVolume = 100     ; el ambiente (viento, pájaros, lluvia), de 0 a 100 (%)
InterfaceVolume = 100    ; los sonidos de ventanas y botones, de 0 a 100 (%)

[Interface]
Language = en            ; el idioma de los textos del juego: en o es; sin la clave, el del sistema si es uno de ellos

[Login]
ID = micuenta            ; la cuenta guardada con la que arranca el login

[Log]
Path = muret-client.log

[Diagnostics]
CrashReports = local     ; off (sin manejador), local (los reportes quedan en Crashes\<n>\) o send (también se suben)
; CrashUploadUrl = https://midb.bugsplat.com/post/bp/crash/crashpad.php ; adónde sube send (https://); sin la línea, no se sube nada

[Experimental]
ModernGraphics = 0       ; 1 dibuja la escena con los efectos de abajo (piden SDL GPU, ver la tabla)
SmoothEdges = 1          ; cada efecto, 1 o 0: también SharpTextures, LightGlow, RealShadows, DetailedLight,
                         ; ContactShadows, SoftEffects y MapColors
```

| Clave | Por defecto | Qué es |
| --- | --- | --- |
| `[Server] Host` | ninguno | el host del ConnectServer; lo pide la red (CL4) |
| `[Server] Port` | 44405 | el puerto del ConnectServer, el compilado en el original (`0x6d5dc4`) |
| `[Server] Version` | `10209` | la versión del cliente: la que tiene que traer el saludo del GameServer y la que manda el login. Tiene que ser la `ClientExeVersion` del servidor: 5 caracteres ASCII, y se puede copiar con los puntos (`1.02.09`). Con otra, el cliente no manda el login y el log nombra las dos ([ADR 0039](../docs/adr/0039-configurable-client-build.md)) |
| `[Server] Serial` | `MULORDSVERSAO102` | el serial que manda el login. Tiene que ser el `ClientExeSerial` del servidor: de 1 a 16 caracteres ASCII, sin espacios. Con otro, el GameServer rechaza el login con el resultado 6 |
| `[Server] TextEncoding` | `windows-1252` | la codificación de los textos del servidor (nombres, chat). El servidor 1.02 usa `windows-1252`; uno en UTF-8 como OpenMU, `utf-8`. Valen `windows-1252`, `windows-1250`, `windows-1251`, `windows-1253`, `windows-1254`, `windows-1257` y `utf-8` (sin mirar mayúsculas); otro nombre es un error que dice cuáles valen. Una letra que la página no tiene se manda como `?` ([ADR 0040](../docs/adr/0040-utf8-inside.md)) |
| `[Data] Path` | ninguna | la carpeta `Data\` de una instalación del cliente original |
| `[Data] TextEncoding` | `windows-1252` | la codificación de los textos de los archivos de datos del original (`Text.bmd` y los demás). Los mismos siete nombres que `[Server] TextEncoding`. Si las dos son distintas, los emotes que se piden con acento (textos 270 y 271) y la palabra prohibida en los nombres (457) ya no coinciden con lo que se escribe |
| `[Video] Width`, `Height` | 640, 480 | el tamaño de la ventana, que el jugador no arrastra; las opciones lo cambian con el juego andando. Tiene que ser una resolución común (las cinco del original y las usuales de 16:9, 16:10 y 21:9, `Platform::CommonResolutions`) o un modo del monitor, el del escritorio o uno de pantalla completa, de 640 × 480 a 1920 × 1080; si no, `Main` no abre la ventana y el log dice cuáles valen. **Por ahora el tope es 1920 × 1080** (`Platform::MaxResolution`, 2026-12-10; las más grandes quedan para más adelante): un tamaño más grande no es un error, `Main` abre la ventana en la resolución válida más grande de la forma más parecida (2560 × 1440 y 3840 × 2160 quedan en 1920 × 1080, 2560 × 1600 en 1680 × 1050) y lo avisa en el log. En todos los tamaños el 2D se ancla a los bordes con una sola escala y el mundo llega a toda la pantalla ([ADR 0031](../docs/adr/0031-screen-layouts.md)): las ventanas del juego a la derecha, la barra entera y centrada (con los dragones solo si llena el ancho, `[Video] BarDragons`), el chat a la izquierda, y el login, la selección, las pantallas de carga y los créditos en el centro, con la escena 3D del login y la selección a todo el ancho. El log dice el modo, el tamaño que quedó y la escala (`window: modo ancho × alto, s = escala`) |
| `[Video] DisplayMode` | `windowed` | como `--display-mode` |
| `[Video] VSync` | `on` | como `--vsync` |
| `[Video] MaxFps` | 0 (sin tope) | como `--max-fps` |
| `[Video] RenderScale` | 100 | como `--render-scale`: de 50 a 100, solo con SDL GPU |
| `[Video] Sharpness` | 0 | como `--sharpness`: de 0 a 100, solo con SDL GPU |
| `[Video] InterfaceScale` | 100 | como `--interface-scale`: de 75 a 150 |
| `[Video] ItemGlow` | 4 | cuánto brillan los ítems, de 0 a 4: el brillo de las opciones, con el que arranca el juego |
| `[Video] Renderer` | `opengl` | como `--renderer`: `opengl`, `gpu` (SDL GPU, experimental) o `auto` (SDL GPU y, si falla, OpenGL) |
| `[Video] GpuDriver` | `auto` | el driver que usa SDL GPU: `auto` (lo elige SDL), `vulkan`, `direct3d12` o `metal`. Solo cuenta con `gpu` o `auto` |
| `[Video] FontFile` | ninguna | la fuente TrueType (o una colección TTC: su primera cara) de todo el texto. El original pide la suya por nombre a Windows; MuRet necesita un archivo. Las cuatro fuentes del original salen de esta, cada una con su alto (`Render/Text/FontSet.h`). Sin la clave, en Windows se busca la cara del original en la lista de fuentes del sistema; en Linux, o si la cara está vacía (como en el `Text.bmd` del laboratorio), es un error. Una letra que le falta sale de la DejaVu Sans que va con el cliente ([Créditos](#créditos)) |
| `[Video] BoldFontFile` | ninguna | la de la negrita. Sin darla, la negrita es la de `FontFile` ensanchada un píxel, como la que simula Windows |
| `[Audio] SoundOnOff` | 1 | efectos de sonido; `0` los apaga sin cambiar el volumen configurado en las opciones |
| `[Audio] MusicOnOff` | 1 | música de fondo; `0` la apaga. Si música y efectos están apagados, no se abre el dispositivo de audio |
| `[Audio] Volume` | 5 | el volumen de los efectos, de 0 a 9: el de las opciones, con el que arranca el juego (el original lo leía del registro, `VolumeLevel`) |
| `[Audio] MasterVolume` | 100 | el volumen de todo el sonido, de 0 a 100 ([ADR 0037](../docs/adr/0037-audio-miniaudio.md)) |
| `[Audio] MusicVolume` | 100 | el de la música, de 0 a 100 |
| `[Audio] AmbienceVolume` | 100 | el del ambiente, de 0 a 100: los archivos con prefijo `a` (`aWind`, `aBird1`), `desert.wav` y los que dicen `ambi` sin prefijo (`RanAmbi1`, `aida_ambi`) |
| `[Audio] InterfaceVolume` | 100 | el de la interfaz, de 0 a 100: los archivos con prefijo `i` (`iButtonClick`, `iDuelWindow`). El nivel de efectos del juego (0 a 9, en las opciones) sigue por debajo de estos |
| `[Interface] Language` | el del sistema | el idioma de los textos del juego y de las ventanas: `en` (inglés) o `es` (español), sin mirar mayúsculas. Sin la clave, el primero de los idiomas preferidos del sistema que el cliente tenga y, si no hay ninguno, inglés. Con la clave manda la clave; con otro valor el log avisa y el juego queda en inglés. Las opciones lo cambian con el juego andando (pestaña Juego), y lo guardan acá al aceptar (antes de eso el cliente no escribe la clave). Lo que ya se dijo en el chat queda en el idioma en que se dijo |
| `[Login] ID` | ninguna | la cuenta guardada, el valor `ID` del registro del original: el login arranca con ella en la cuenta y el foco en la clave. Hasta 10 bytes en la codificación del servidor (`[Server] TextEncoding`); la clave no se guarda nunca |
| `[Log] Path` | `muret-client.log` junto al ejecutable | el archivo del log |
| `[Diagnostics] CrashReports` | `local` | los reportes de caída ([ADR 0033](../docs/adr/0033-crash-reports.md)): `off` no arranca el manejador, `local` deja cada minidump en `Crashes\<n>\` junto al log y `send` además lo sube; no distingue mayúsculas |
| `[Diagnostics] CrashUploadUrl` | ninguna | adónde sube `send`: tiene que empezar con `https://` (una URL de BugSplat, `https://<base>.bugsplat.com/post/bp/crash/crashpad.php`, da también la base). Sin ella, `send` se comporta como `local` y lo avisa una vez |
| `[Experimental] ModernGraphics` | 0 | los gráficos modernos de las opciones (pestaña Beta): con 1, la escena se dibuja con los efectos de las claves de abajo, sin tocar los archivos de `Data`; la interfaz queda igual. Los dibuja solo SDL GPU: con 1, el juego lo prueba primero aunque `[Video] Renderer` sea `opengl`, y si no abre sigue con OpenGL, sin ellos, y lo dice en el log. `--renderer` manda sobre esto. Están en prueba y le piden más a la placa de video |
| `[Experimental] SmoothEdges`, `SharpTextures`, `LightGlow`, `RealShadows`, `DetailedLight`, `ContactShadows`, `SoftEffects`, `MapColors` | 1 | qué efectos dibuja `ModernGraphics`, 0 o 1 cada uno: el borde suave de los modelos, las texturas nítidas de lejos, el resplandor de los fuegos y los hechizos, las sombras del sol, la luz por píxel (y la de las antorchas y los hechizos sobre lo que tienen cerca), la sombra donde dos cosas se tocan, el humo que no se corta contra el piso y el color de cada mapa |

Una ruta relativa de la config (`[Data] Path`, `[Log] Path` y las dos fuentes) se toma desde la
carpeta del ejecutable, no desde la actual; que una fuente exista lo mira FreeType al abrirla. Un
par de comillas dobles alrededor de una ruta o del host se saca (lo que da "Copiar como ruta" del
Explorador). El archivo es UTF-8, con o sin BOM, y con fin de línea `\n` o `\r\n`.

Las secciones, las claves y los valores de `VSync` no distinguen
mayúsculas. Un `;` al principio de la línea, o después de un espacio, empieza un comentario; `#`
no. Son errores, y el mensaje dice el archivo y la línea (`muret-client.ini, línea 3: ...`):

- una línea que no es `[Sección]` ni `Clave = valor`, o con texto después del `]`;
- una sección o una clave que no existen, una clave antes de la primera sección, repetida o sin
  valor;
- un valor que no se puede leer (un puerto de 0, un `VSync = sometimes`, un `Width = 480px`);
- una ruta que no es UTF-8 (el error termina con "guardalo como UTF-8") o que tiene caracteres de
  control, un host que no es ASCII visible, y un `\r` sin `\n`;
- un archivo guardado en UTF-16 (el "Unicode" del Bloc de notas, el `>` de PowerShell 5.1): se
  rechaza y el error dice que lo guardes como UTF-8.

### El log

`Main` escribe el log en `stderr` y en el archivo de `[Log] Path`, por defecto `muret-client.log`
junto al ejecutable (la carpeta de `SDL_GetBasePath`). Los errores de la línea de comandos y de la
config, que llegan antes de saber qué archivo es, van solo a `stderr`. Cada línea empieza con su
nivel: `[debug]`, `[info]`, `[warning]` o `[error]`; el mínimo es uno solo, `info`, para las dos
salidas. Los mensajes de SDL entran al mismo log, con `SDL: ` adelante y su prioridad pasada a uno
de esos cuatro. Si el archivo no se puede abrir, el log va solo a `stderr`, con un aviso que nombra
la ruta. Si después una escritura falla (un disco lleno), sale una sola vez a `stderr` un
`[warning]` que nombra la ruta, el archivo se cierra y desde ahí el log sigue solo en `stderr`. El
archivo no se empieza de nuevo: cada corrida agrega al final, desde una línea `[info] MuRet Client
arranca`, como el `MuError.log` del original, así el log de una caída sigue ahí al volver a abrir, y
dos clientes abiertos a la vez escriben los dos sin pisarse. Para que no crezca sin fin, al abrir se
vacía si ya pasa de 1 MiB (el original corta el principio, Q-C48). Si un segundo cliente lo abre
cuando ya pasó el tope, lo vacía también para el primero, que pierde lo que había escrito antes; lo
que escribe después sí queda.

Lo que conviene buscar ahí: el aviso de un frame de más de 1 s, que cuenta 1 s (un breakpoint, o
una ventana arrastrada en Windows, Q-C44), y que empieza con `[warning] un frame pasó de 1000 ms`;
y los errores del arranque.

### Si se cae

`Main` arranca, junto a sí mismo, `crashpad_handler` (el programa de Crashpad que viene al lado de `main`): si el
cliente se cae, el manejador escribe un minidump estándar en `Crashes\<n>\`, en la carpeta del log, y la próxima vez que
el cliente arranca el log dice `[warning] the last run crashed: its report is ...` con su ruta. Con
`[Diagnostics] CrashReports = send` y una `CrashUploadUrl`, el minidump también se sube, con el log de la sesión y
`Crashes\<n>\settings.txt` (los valores de `[Video]` y `[Diagnostics]`) y los campos propios de Crashpad; el log y el
minidump pueden nombrar rutas del jugador (la de instalación, que suele llevar el usuario del sistema). Nunca se sube una caída en la escena
del login, donde puede estar escrita la clave, ni la de una corrida con `--auto-login`, cuya clave viene del entorno:
quedan solo en `Crashes\<n>\`. El reporte no lleva memoria a la que apunten los punteros de la pila, ni la cuenta. Si el
manejador no arranca (falta o no se puede abrir la carpeta), sale un solo `[warning]` y el cliente sigue sin reportes
([ADR 0033](../docs/adr/0033-crash-reports.md)).

`<n>` es el número de carpeta: cada cliente toma la primera `Crashes\0`, `1`... (hasta `7`) que ningún otro cliente
tiene bloqueada mientras corre, para que dos clientes a la vez no compartan la base de Crashpad ni suban los reportes
del otro. Con las ocho tomadas, el cliente corre sin reportes y lo avisa una vez. Una caída la nombra el próximo
cliente que toma esa misma carpeta.

## Tests

Los death tests de Linux provocan fallos deliberados en procesos hijo. El helper de tests desactiva
sus reportes al sistema para evitar avisos de systemd-coredump/DrKonqi; las señales esperadas se siguen
comprobando, y los tests de los reportes de caída (`test_crash_reports`) arrancan el `crashpad_handler` de
vcpkg. El aislamiento no cambia la configuración del escritorio.

```bash
ctest --preset linux-x64-debug     # en Windows: ctest --preset windows-x64-debug
```

Cada `tests/<módulo>/test_<algo>.cpp` es su propio ejecutable (`test_packet_reader`), como en
MuMain, y cada `TEST` es un test de CTest con el nombre de su suite: `ctest -R PacketReader` corre
los del lector. Lo que comparten está en `tests/support/` (las bibliotecas `EngineTestSupport` y `GameTestSupport`).

Los tests golden leen archivos reales del cliente original: los de `Client/assets/Data/`, sin
nada que configurar, también en CI. Para probar con otra copia de `Data\` (`Enc1.dat`, `Player\`,
`World1\`…), `MU_CLIENT_GOLDEN_DIR` apunta a ella, al correr o al configurar:

```bash
MU_CLIENT_GOLDEN_DIR=/ruta/a/Data ctest --preset linux-x64-debug
cmake --preset linux-x64-debug -DMU_CLIENT_GOLDEN_DIR=/ruta/a/Data   # queda en la caché
```

Si la carpeta no existe, o le falta el archivo que el test pide, fallan.

Los OZJ, además, se comparan con lo que da la IJG libjpeg 6b del original, que no está en CI: el
tamaño y un hash de cada uno están en `tests/vectors/jpeg/lab-6b.txt`, y cómo se sacan, en el
README de esa carpeta. Es lo que hay que correr al cambiar de versión de libjpeg-turbo.

Los de la tela (`ClothTest` y `CharacterClothTest`, desde la CL6.6) comparan bit a bit con lo que
hizo el código real del `main.exe`, emulado con unicorn: cada paso de cada tela, cada triángulo y
cada `rand()`. Los vectores están en el repo (`tests/vectors/cloth`), así que corren también en CI;
cómo se sacan, en el README de esa carpeta.

Algunos además comparan con la memoria del `main.exe` original, con los archivos ya cargados: los
volcados de `client-research/mu-golden/memoria-cliente`, en el repo de research (fuera de Git).
La variable apunta a esa carpeta, la que tiene una carpeta por captura (`2026-10-09-devias`,
`2026-10-09-lorencia` y `2026-10-09-lorencia-obj`). Necesitan las dos carpetas, con la misma regla,
y la de los volcados va solo en el entorno:

```bash
MU_CLIENT_GOLDEN_DIR=/ruta/a/Data MU_CLIENT_MEMORY_DIR=/ruta/a/memoria-cliente ctest --preset linux-x64-debug
```

Los de la red leen el cable del laboratorio: el `muproxy.log` que su proxy escribió entre el
cliente original y los servidores, en `analysis/mainexe/evidence/` de `mu-online-reverse-lab`.
Lleva el login del jugador, así que queda fuera de Git, y los tests cuentan paquetes y no imprimen
un byte del cable, ni al fallar. `MU_CLIENT_WIRE_DIR` apunta a la carpeta que lo tiene, con la
misma regla, solo en el entorno, y no necesita las otras dos.

Desde la CL2.3, la carpeta del cable también tiene las claves del servidor con el que se capturó,
`Dec1.dat` y `Enc2.dat`, de `gameserver/evidence/keyfiles/` en `mu-server-repack-research-102i`:
con ellas el servidor descifra lo que manda el cliente y cifra lo que le contesta. Como `evidence/`
no las tiene, la carpeta se arma aparte, con enlaces a los tres archivos:

```bash
mkdir -p /ruta/a/cable
ln -s /ruta/a/mu-online-reverse-lab/analysis/mainexe/evidence/muproxy.log /ruta/a/cable/
ln -s /ruta/a/mu-server-repack-research-102i/gameserver/evidence/keyfiles/Dec1.dat /ruta/a/cable/
ln -s /ruta/a/mu-server-repack-research-102i/gameserver/evidence/keyfiles/Enc2.dat /ruta/a/cable/
MU_CLIENT_WIRE_DIR=/ruta/a/cable ctest --preset linux-x64-debug
```

Los tests que comparan estas claves con las del cliente, `Enc1.dat` y `Dec2.dat`, necesitan
también la carpeta golden, y no muestran un valor de una clave, ni al fallar.

El golden F3/10 de `GoldenEncryptedPacket` contrasta las siete capturas de inventario con una
referencia Python independiente, byte a byte y sin imprimir valores. Antes de correrlo, generar
sus sidecars privados en la carpeta del cable, con el entorno del laboratorio:

```bash
export MU_CLIENT_WIRE_DIR=/ruta/a/cable
export MU_C3C4_REFERENCE=/ruta/a/c3c4_reference.py
export MU_MAIN_EXE=/ruta/a/main.exe
python3 -I Client/docs/research/scripts/game/wire/inventory_fixture.py --output-dir "$MU_CLIENT_WIRE_DIR"
ctest --preset linux-x64-debug -R '^GoldenEncryptedPacket\.'
```

El [generador](docs/research/scripts/game/wire/README.md) solo lee el EXE como datos y escribe los
pares `inventory-capture-<index>.c4`/`inventory-reference-<index>.c2` (0 a 6) y un manifest local;
nunca van a Git. Sin la variable del cable, el test se saltea; con ella definida, un sidecar
ausente falla. Cubre estos siete paquetes reales, no una sesión viva ni la semántica del equipo.

Los del login (`GoldenLogin`, desde la CL2.5) usan solo la carpeta del cable, con `Dec1.dat`:
eligen del cable los login, los keepalive, los saludos y las respuestas, y miran cabeceras,
tamaños, opcodes y la versión. De la cuenta, la clave y el serial no miran nada.

Los de las trazas de GL (desde la CL6.2: `GoldenSkinningTrace`, `GoldenShineTrace`,
`GoldenPass3DTrace` y `GoldenCharacterDrawing`) comparan lo que MuRet hace con los modelos con lo
que el original le mandó a GL. Leen las trazas de GLIntercept de la selección y de Lorencia
(`character-selection-Frame_003207.txt` y `lorencia-Frame_016215.txt`, de `graphics-01/` en
`mu-online-reverse-lab`, descomprimidas con `gunzip -k`), que quedan fuera de Git.
`MU_CLIENT_GL_TRACE_DIR` apunta a la carpeta que las tiene, solo en el entorno: sin la variable
se saltean, y si no es una carpeta o le falta una traza, fallan. Necesitan también la carpeta golden:

```bash
MU_CLIENT_GL_TRACE_DIR=/ruta/a/trazas ctest --preset linux-x64-debug -R Trace
```

Los de `tests/render_gl/` (desde la CL5.1) abren una ventana escondida con un contexto 3.3 core
(`tests/support/GlTestContext.h`), dibujan en un framebuffer de 64 × 64 y leen los píxeles. Llevan
la etiqueta `gl`. Sin pantalla o sin OpenGL 3.3 se saltean, y con `MU_CLIENT_REQUIRE_GL=1`
fallan con el motivo: así los corre el CI, en Xvfb, junto con los del lab de la CL5.0:

```bash
MU_CLIENT_REQUIRE_GL=1 xvfb-run -a ctest --preset linux-x64-debug -L '^gl$' --no-tests=error
```

Los de FreeType (`FreeTypeRasterizerTest`, desde la CL5.3) necesitan una fuente TrueType, que
MuRet no versiona: `MU_CLIENT_FONT_FILE` apunta al archivo, con la regla de las carpetas (sin
la variable se saltean; si no es un archivo, o FreeType no lo abre, fallan). No comparan con GDI:
miden y dibujan con esa fuente y miran que no haya suavizado, el alto de la celda y los avances.
En CI es una fuente del runner:

```bash
export MU_CLIENT_FONT_FILE=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
ctest --preset linux-x64-debug -R FreeType
```

## Structure: the modules

The client is built from modules under three include roots in `src/` (ADR
[0023](../docs/adr/0023-client-module-architecture.md) and [0029](../docs/adr/0029-game-module-boundaries.md)):
`engine/` (layers 0 to 5, with no game knowledge), `game/` (layers 6 to 11) and `app/` (layer 12, `main.cpp` and the
composition root), plus `editor/` for the world editor. A module includes only lower layers and, inside its own layer,
the modules its `may_use` names. [`modules.tsv`](modules.tsv) is the table below, and
[`module-map.tsv`](docs/research/coverage/module-map.tsv) gives every source file its module.

CI checks the boundaries with the tools in [`tools/architecture/`](tools/architecture):

- `check_layers.py`: an include that breaks the layers, a file without a module, or a file of the game that names a
  text conversion from before [ADR 0040](../docs/adr/0040-utf8-inside.md) fails.
- `check_named_values.py`: a value of a home-only space (opcodes, subcodes, shared numbers) defined outside its home
  fails; in the other spaces, a literal outside the home that defines the value, or one value written as a literal in
  two files, fails. There is no baseline.
- `check_function_size.py`: a function over 60 lines fails; the switches transcribed from the original are listed
  exceptions. There is no baseline.
- `check_rounded_math.py`: math the C library or glm rounds is taken from `Math/RoundedMath.h` (ADR 0027).
- `check_comment_language.py`: a comment in `src/` or `tests/` with a Spanish character outside a cited research title
  fails (CODING_RULES §9).

Outside `src/`: `tests/` (GoogleTest), `tools/` (the architecture checks and `mutools`), `assets/` (the original's
`Data\`, as is, with its hash manifest) and `docs/research/` (what the original does, byte by byte).

| Module | Layer | What it holds |
| --- | --- | --- |
| `engine/Core` | 0 | Expected, ByteReader, Log and its sinks, IClock, text encodings, WrappingInt |
| `engine/Math` | 1 | the original's x87 math: Ftol, F32, Truncate, rotations, angles, retained math |
| `engine/Crt` | 1 | what mimics the MSVC 6 runtime: rand, Msvc6Sort, sprintf |
| `engine/Crypto` | 1 | SimpleModulus and its key file, Xor32, Xor3, K16 |
| `engine/Diagnostics` | 1 | the crash reporter's port and settings; the profiler's zones |
| `engine/Input` | 2 | keyboard and mouse per frame, without SDL |
| `engine/Audio` | 2 | plays effects and music with 3D position; does not know which sounds MU has |
| `engine/Audio/Miniaudio` | 3 | the miniaudio backend of Audio, played on SDL's device (MiniaudioAudio); the library Audio (ADR 0028, 0037) |
| `engine/Network` | 2 | socket, packet framing, Connection, the obfuscation contract |
| `engine/Data` | 2 | the Data formats: BMD, OZJ, OZT, JPEG, terrain, the table reader |
| `engine/Platform` | 3 | the window's contracts without SDL: WindowState, Resolution, VSyncMode, IClipboard |
| `engine/Platform/Sdl` | 4 | SDL3: window, GL context and its loader, events, clipboard, clock, display modes; the library Platform (ADR 0028) |
| `engine/Pathfinding` | 3 | the original's A* over the terrain wall grid |
| `engine/Network/XorRemap` | 3 | the lab server's XOR and remap layer, an optional library inside Network; removed at compile time (MU_XOR_REMAP) |
| `engine/Render` | 4 | SpriteBatch, ModelBatch, text, frame contracts |
| `engine/Render/Gl` | 5 | the OpenGL backend of Render; the library OpenGL (ADR 0028) |
| `engine/Models` | 5 | skeleton, pose, animation, skinning, cloth, IModelLibrary |
| `game/Protocol` | 6 | packet layouts and writers, per module |
| `game/Tables` | 6 | MU's tables: items, sets, skills, quests, gates, texts, NPC names |
| `game/Maps` | 6 | named map ids and predicates, each map folder and ambience |
| `game/Kernel` | 7 | GameContext, shared state (actor pool, player, current map) and the ports |
| `game/Assets` | 8 | game models and textures |
| `game/Terrain` | 8 | the terrain; does not know actors |
| `game/Sound` | 8 | sound catalog, per-map sounds, per-model sound table, the sound request |
| `game/Music` | 8 | MU's tracks, the map music and the world sweep, over the engine's music player |
| `game/Camera` | 8 | the camera |
| `game/Ui` | 8 | the widget kit |
| `game/Actors` | 9 | actors and character drawing |
| `game/Player` | 9 | the player state |
| `game/Hero` | 9 | the hero's attack and facing |
| `game/Monsters` | 9 | monsters and their drawing |
| `game/Pets` | 9 | pets |
| `game/Movement` | 9 | the player's path, gates, speed |
| `game/Skills` | 9 | the hero's skills and their replies |
| `game/Combat` | 9 | combat |
| `game/Items` | 9 | items and the inventory |
| `game/Tooltips` | 9 | item, skill and pet tooltips |
| `game/Npc` | 9 | NPC talk and the generic NPC windows |
| `game/Quests` | 9 | quests |
| `game/ChaosMix` | 9 | the Chaos Goblin machine and jewel mixes |
| `game/Warehouse` | 9 | the warehouse |
| `game/PetTrainer` | 9 | the pet trainer |
| `game/Party` | 9 | the party |
| `game/Social` | 9 | trade and duel |
| `game/Messenger` | 9 | friends and letters |
| `game/PersonalShop` | 9 | the personal shop |
| `game/Chat` | 9 | chat |
| `game/Guild` | 9 | guild, alliance and war |
| `game/Events` | 9 | Blood Castle, Devil Square and Chaos Castle around the object and windows they share, and what the events share; Kalima waits for AR4.3 (ADR 0029) |
| `game/Events/Crywolf` | 9 | the Crywolf event: its packets, contract, interface, music and camera tour (ADR 0029) |
| `game/CastleSiege` | 9 | Castle Siege |
| `game/WorldObjects` | 9 | world objects |
| `game/MapScripts/Aida` | 9 | what Aida does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Atlans` | 9 | what Atlans does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/CastleSiege` | 9 | what the Castle Siege map does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Crywolf` | 9 | what the Crywolf map does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Dungeon` | 9 | what Dungeon does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Icarus` | 9 | what Icarus does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Kalima` | 9 | what Kalima does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/LandOfTrials` | 9 | what the Land of Trials does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Noria` | 9 | what Noria does with the map as its gate: its object steps and services (ADR 0029) |
| `game/MapScripts/Tarkan` | 9 | what Tarkan does with the map as its gate: its object steps and services (ADR 0029) |
| `game/Fauna` | 9 | birds and fish |
| `game/Weather` | 9 | leaves, rain and clouds |
| `game/Particles` | 9 | particles |
| `game/Joints` | 9 | joints |
| `game/Effects` | 9 | model effects |
| `game/Hud` | 9 | the HUD and its dialogs |
| `game/FrontEnd` | 9 | login, server list, character selection and creation |
| `game/Session` | 10 | connection to the servers, keepalive, the opcode table and routing |
| `game/Scenes` | 11 | the frame scripts: Login, Selection, Loading, Game; SceneManager |
| `app` | 12 | main.cpp and App: config, command line, loop, the composition root |
| `editor/Document` | 12 | the install being edited: worlds, spawns, gates; commands and undo |
| `editor/Tools` | 12 | brushes and placement as commands, without input or drawing |
| `editor/App` | 12 | the composition roots: muworld and muworldeditor |
| `editor/Checks` | 12 | the rules that find problems before export |
| `editor/Cli` | 12 | muworld's adapter: CLI11 and JSON |
| `editor/Project` | 12 | the working copy: create, open, save, export; the only module that reads and writes files |
| `editor/ServerData` | 12 | the server's map files: Terrain<N>.att, MonsterSetBase.txt, gate.txt, Monster.txt |
| `editor/Session` | 12 | the open project, selection, tool input, problems, save and export; no Qt |
| `editor/TopView` | 12 | a world seen from above and the viewport; no Qt |
| `editor/Ui` | 12 | Qt widgets over the session |

## Créditos

El texto se dibuja con [FreeType](https://freetype.org), que se usa bajo la FreeType License (FTL),
y la FTL pide decirlo así en la documentación:

> Portions of this software are copyright © 2026 The FreeType Project (https://freetype.org). All
> rights reserved.

Las letras que le faltan a la fuente del juego (el cirílico de un nombre, por ejemplo) salen de
[DejaVu Sans](https://dejavu-fonts.github.io) 2.37 y su negrita, que van con el cliente en
`assets/Interface/skins/season1/`, con su licencia al lado (`DejaVu-LICENSE.txt`: Bitstream Vera y Arev; lo que
agregó DejaVu es de dominio público).

La interfaz de las skins usa [RmlUi](https://github.com/mikke89/RmlUi) 6.3, bajo la licencia MIT (ADR 0036).
