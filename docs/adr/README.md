# Decisiones de arquitectura (ADR)

Un ADR registra una decisión global: qué hacía el original, qué hace MuRet y por qué, con el test
que la sostiene ([`CODING_RULES.md` § 11](../CODING_RULES.md#11-documentar-el-uso-no-las-tripas) y
[`AGENTS.md`](../../AGENTS.md)). Sirve para reconocer una diferencia aceptada cuando ya no está
quien la decidió.

Este archivo es el índice. La tabla del cliente es el inventario que pidió AUD-C04 de la
[auditoría del 2026-11-03](../audits/2026-11-03-cliente-cpp20.md), y sus seis ADR ya están
escritos, del 0003 al 0008: con ellos, AUD-C04 queda cerrado. Los 0001 y 0002, del servidor, no son
de la auditoría y siguen pendientes. Los que vinieron después, del 0009 en adelante, son de la CL7 y
están en [su tabla](#los-de-la-cl7). La evidencia está en el research y en los planes, y cada ADR
la enlaza sin copiarla.

## Cómo se escribe uno

- **Archivo:** `NNNN-tema-corto.md`, con el número siguiente libre. Un concepto por ADR y por PR.
- **Secciones:** Contexto (qué hace el original, con su dirección y su fila: Q-C en el 07 del
  cliente, Q-nn en el 08 del DataServer), Decisión (qué hace MuRet y por qué), Consecuencias (qué se
  gana, qué se pierde, qué test lo fija) y Estado (propuesto, aceptado o reemplazado por otro ADR).
  El Estado va arriba, como en los de MuMain, con quién lo decidió y cuándo.
- **Al escribirlo:** sumar su enlace en la tabla, y en esa fila del 07 o del 08.

## Números reservados

| ADR | Tema | Quién | Estado |
| --- | --- | --- | --- |
| 0001 | El contrato wire y SQL del servidor se respeta al byte | Emanuel, ola 0.3 ([guía](../learning/ola-0-fundaciones.md#03-documentación-base) y [plan de la ola 0](../superpowers/plans/2026-10-26-ola-0-fundaciones.md), paso 2) | pendiente |
| 0002 | IOCP y epoll a mano, Asio como comparación opcional | ola 0.3 ([plan de la ola 0](../superpowers/plans/2026-10-26-ola-0-fundaciones.md), paso 3); el plan de la auditoría la deja a Emanuel | pendiente |

Son del servidor y son ejercicios del camino de aprendizaje: no se reasignan ni se dan por
resueltos. Los del cliente empiezan en el 0003.

## Inventario del cliente

Las decisiones que la auditoría encontró documentadas en el research y en los planes, pero sin su
ADR. Todas tienen la fila en el [07 del cliente](../../Client/docs/research/07-quirks-y-bugs.md) y
tests que las fijan, y la última columna enlaza su ADR.

| Decisión | Research | Tests | Quién | Estado |
| --- | --- | --- | --- | --- |
| El serial de recepción se resincroniza, y el C3 rearmado declara lo que ocupa | Q-C04 y Q-C10 | `PacketSerialsTest.ResyncsWithTheOneThatCame`, `EncryptedPacketTest.TheRebuiltPacketDeclaresWhatItMeasures` | Claude | [0003](0003-serial-de-recepcion-y-rearmado.md) |
| JPEG con libjpeg-turbo y no con la 6b del original (lo decidió Emanuel), con los casos donde difieren | Q-C33, la [pregunta 1 del roadmap](../superpowers/specs/2026-10-30-cliente-design.md#preguntas-abiertas-se-deciden-al-arrancar-la-ola-que-las-necesita), la [CL1.4 del plan de la CL1](../superpowers/plans/2026-11-01-ola-cl1-formatos-sin-ventana.md#sub-ola-cl14-texturas-ozt-y-ozj) y la [regla 10](../CODING_RULES.md#10-pensar-antes-de-agregar) | `JpegImageTest.DecodesLikeTheLibjpeg6b`, `WhatThe6bCannotReadIsInvalidData`, `GoldenJpegImage.DecodesEveryOzjOfTheLabLikeTheLibjpeg6b` (con la carpeta de datos) y los vectores de [`Client/tests/vectors/jpeg`](../../Client/tests/vectors/jpeg) | Claude | [0004](0004-jpeg-con-libjpeg-turbo.md) |
| El ritmo: lógica a 25 pasos por segundo, dibujo desacoplado por defecto con un tope de 1 s por frame, y el modo fiel, sin tope, como opción | Q-C44 y D-C4 del [roadmap](../superpowers/specs/2026-10-30-cliente-design.md) | `ConfigTest.DefaultsWhenAKeyIsMissing`, `GameLoopTest.AHitchRunsAtMostOneSecond`, `FixedStepTest.TheCapIsOneSecond`, `FaithfulPacerTest.HasNoCap` | Claude | [0005](0005-ritmo-del-bucle.md) |
| El log: agrega, se vacía al pasar 1 MiB, en claro, y avisa si deja de poder escribirse | Q-C48, AUD-C01 y AUD-C02 | `FileSinkTest.AppendsFromIndependentSinksAfterTheCap`, `EmptiesAFileOverTheCap`, `ReportsAWriteFailureOnce` | Claude | [0006](0006-el-log.md) |
| La sesión: el keepalive desde el login aceptado y las esperas con tope de 30 s | Q-C53 y Q-C56 | `ServerSessionTest.NoKeepaliveBeforeTheLogin`, `KeepaliveEveryTwentySecondsAndNotBefore`, `EachWaitCountsFromItsStart` | Claude | [0007](0007-keepalive-y-esperas-de-la-sesion.md) |
| El wrap `GL_CLAMP`, que el perfil core no tiene, como `GL_CLAMP_TO_EDGE` | Q-C73 | `GlTextureTest.RepeatWrapsAndClampDoesNot` | Claude | [0008](0008-gl-clamp-como-clamp-to-edge.md) |

"Quién" sigue la decisión del 2026-11-02: Claude escribe hasta que Emanuel diga que participa, y
marca lo que resolvió. Si Emanuel toma uno, lo cambia acá.

## Los de la CL7

Los ADR que siguieron al 0008, todos de la CL7. Título y estado, como los dice cada archivo en `main`
(`7d21bbc`, 2026-11-09). Los números 0011 y 0013 no tienen archivo.

| ADR | Título | Estado |
| --- | --- | --- |
| [0009](0009-errores-del-trapecio.md) | errores explícitos fuera del dominio portable del trapecio | aceptado para CL7.5E (2026-11-06) |
| [0010](0010-inventario-truncado.md) | Un inventario F3/10 incompleto devuelve TooShort | aceptado en CL7.L3, lector puro del wire (2026-11-06) |
| [0012](0012-perfil-fp-del-movimiento-original.md) | Perfil FP explícito para el movimiento del cliente original | adoptado para el port de valores; validación de sesión XP pendiente (2026-11-07) |
| [0014](0014-perfil-matematico-retenido.md) | Perfil matemático retenido de CreateAngle y las hojas Wave | aceptado; lo decidió Emanuel el 2026-11-09: el modelo portable y documentado (phi64 es el atan64 bien redondeado, no FPATAN) y una aritmética propia en lugar de Boost.Multiprecision |

## Las otras filas de diseño

Las otras filas de clase *diseño* del 07 son Q-C13, Q-C34, Q-C46, Q-C47, Q-C49, Q-C50, Q-C54,
Q-C55, Q-C62, Q-C69, Q-C70, Q-C71, Q-C72, Q-C76 y Q-C79. Cada una dice qué hace MuRet, y casi todas
son una diferencia elegida con su test en la fila. Las excepciones: Q-C69 no se aparta, reproduce
el original. Q-C13, Q-C34 y Q-C70 no citan un test, y Q-C49 no lo tiene porque CI no puede
arrastrar una ventana. Q-C47 y Q-C70 dejan una parte para la CL5 y la CL9. Queda por decidir cuáles
merecen un ADR propio y cuáles alcanzan con la fila de 07; hasta entonces, la fila es el registro.

## Los de la CL9

| ADR | Título | Estado |
| --- | --- | --- |
| [0015](0015-colisiones-de-ids-de-ventanas.md) | Identidad de asignación de las ventanas con ID repetido | propuesto e implementado en la rama de cierre H1/H9; Q-C1364 |
| [0017](0017-viewport-truncado.md) | Registros de viewport incompletos conservan TooShort, sin inventar los campos faltantes | documenta el lector existente y la prueba de frontera de H1 (2026-11-15); enmendado: las formas cortas del servidor se leen aparte (2026-12-30) |
| [0018](0018-macros-en-cambio-de-servidor.md) | El cambio de servidor continúa si falla el guardado de macros | propuesto en H13 (2026-11-18) |
| [0022](0022-subida-de-nivel.md) | Campos de subida de nivel en el wire | propuesto para el complemento de CL9 (2026-11-18) |

Los números 0019 y 0020 no tienen archivo: eran las señales propias del asedio y de Crywolf, que la CL11 reemplazó
por los efectos originales (2026-11-19, decisión de Emanuel).

## Los de la CL10

| ADR | Título | Estado |
| --- | --- | --- |
| [0021](0021-audio-sdl3.md) | Audio del cliente con SDL3_mixer | propuesto en CL10 (2026-11-18); su librería la reemplaza [0037](0037-audio-miniaudio.md) |

## Client libraries

| ADR | Title | Status |
| --- | --- | --- |
| [0026](0026-keep-the-standard-library.md) | The client keeps the C++ standard library | accepted, decided by Emanuel (2026-11-21) |
| [0027](0027-correctly-rounded-math.md) | The client's math is correctly rounded | accepted, decided by Emanuel (2026-11-21) |

Numbers 0023 to 0025 are taken by open branches (the refactor's module architecture and CL11 drafts).

## Codificación occidental

| ADR | Título | Estado |
| --- | --- | --- |
| [0016](0016-texto-occidental-en-windows-1252.md) | entrada y dibujo occidental con Windows-1252 de XP; activos y wire en bytes | propuesto junto con la corrección de entrada y rasterizador, 2026-11-15 |

## The client refactor

| ADR | Title | Status |
| --- | --- | --- |
| [0023](0023-client-module-architecture.md) | The client in modules: three roots, layers and one handler per packet | accepted in AR7.1 (2026-12-03); proposed in AR0.1 (2026-11-21) |
| [0028](0028-shared-library-modules.md) | The engine ships as four shared libraries | accepted, the shape decided by Emanuel (2026-11-25); AR1 Task 8 builds it |
| [0029](0029-game-module-boundaries.md) | The game's module boundaries: who may use whom, the state, the rows, the library | accepted with the AR4 plan's seven recommendations (2026-11-27); AR4 Task 1 applies the rows |
| [0031](0031-strong-item-code-and-model-slot.md) | Item codes and model slots as types of their own | accepted, the form decided by Emanuel (2026-12-07) |

## The client's pace

| ADR | Title | Status |
| --- | --- | --- |
| [0030](0030-sixty-fps-and-original-pace.md) | Two paces: the original's and 60 FPS (experimental), with the logic at 60 | proposed with the 60 FPS plan (2026-12-04); amends [0005](0005-ritmo-del-bucle.md) |

## The client's screen

| ADR | Title | Status |
| --- | --- | --- |
| [0031](0031-screen-layouts.md) | Two screen layouts: the original's stretch and anchored canvases | accepted with the wide screens plan's first milestone (2026-12-07) |

## The client's direction

| ADR | Title | Status |
| --- | --- | --- |
| [0032](0032-no-original-mode.md) | No original mode: the client is modern by default and only | accepted, decided by Emanuel (2026-12-08); amends [0005](0005-ritmo-del-bucle.md), [0030](0030-sixty-fps-and-original-pace.md) and [0031](0031-screen-layouts.md) |
| [0033](0033-crash-reports.md) | Crash reports: Crashpad and BugSplat, with the password kept out | accepted as the engine upgrade's P2 (2026-12-08); carries out [0032](0032-no-original-mode.md) Decision 5 and amends [0028](0028-shared-library-modules.md) |
| [0034](0034-sdl-gpu-backend.md) | SDL's GPU API as a second graphics backend | accepted as the engine upgrade's P3 (2026-12-10), with P4's decisions (2026-12-10); amends [0028](0028-shared-library-modules.md) |
| [0035](0035-gpu-skinning.md) | GPU skinning: both backends skin animated models in their vertex shaders | accepted as the GPU skinning spec's design, approach A chosen by Emanuel (2026-12-11); builds on [0034](0034-sdl-gpu-backend.md) |
| [0036](0036-rmlui.md) | RmlUi in the Engine library | accepted as the first step of the interface-as-data spec (2026-12-12); amends [0028](0028-shared-library-modules.md) |
| [0037](0037-audio-miniaudio.md) | Audio with miniaudio, played through SDL's audio device | accepted, the route chosen by Emanuel (2026-12-12); replaces [0021](0021-audio-sdl3.md)'s library and amends [0028](0028-shared-library-modules.md) |
| [0038](0038-skin-art-png.md) | A skin's art is PNG, through stb_image | accepted as step 5 of the interface-as-data spec (2026-12-14); amends [0028](0028-shared-library-modules.md) |
| [0039](0039-configurable-client-build.md) | The version and the serial come from the config | accepted, asked by Emanuel (2026-12-28) |
| [0040](0040-utf8-inside.md) | UTF-8 inside: bytes for the rules, letters for the eyes | accepted as parts B to D of the UTF-8 and translation spec (2026-12-30); replaces part of [0016](0016-texto-occidental-en-windows-1252.md) |
