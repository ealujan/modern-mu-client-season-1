# Lo que queda de la VM, sin la VM

El 2026-12-30 se repasaron las 268 filas abiertas de [08-pendientes](../../../Client/docs/research/08-pendientes.md): 163
que nombran la VM y 105 que no. La pregunta fue qué cambia hoy si nunca se mide, con dos reglas: el cliente es moderno y
único ([ADR 0032](../../adr/0032-no-original-mode.md)), y lo que ve el servidor tiene que estar bien.

| Resultado | Filas |
| --- | --- |
| Solo exactitud con el original (azar, bits, restos de la pila): nadie lo nota | 114 |
| Ya resueltas en el código; el texto quedó viejo | 119 |
| Todavía importan | 35: 15 arregladas ese día, 13 leídas sin nada que cambiar, 4 que esperan un servidor y 3 por hacer |

Ninguna de las que importan necesita la VM. La clasificación salió de leer cada fila y buscar en el código, sin ejecutar
nada: cada una se confirma al hacerla.

## Cómo está cada una (2026-12-30)

| Estado | Filas |
| --- | --- |
| Arregladas | P-C151, P-C421, P-C299, P-C53, P-C480, P-C08, P-C171, P-C28, P-C293, P-C535, P-C176, P-C07 (el sonido de la muerte), P-C160, P-C190 y P-C290 (con los idiomas) |
| Leídas contra el original o el servidor, sin nada que cambiar | P-C296, P-C05, P-C31, P-C16, P-C275, P-C282, P-C23, P-C58, P-C74, P-C72, P-C172, P-C270 y P-C283 |
| Esperan un servidor que las tenga | P-C249 (Crywolf), P-C313 (tienda personal), P-C184 y P-C214 (amigos y cartas) |
| Probadas con el cliente real | P-C21 (Cancelar vuelve siempre a la lista; lo que cierra el juego es el corte del servidor a los 30 s sin entrar) y P-C55 (todos los mapas, equipos, clases, monstruos y eventos) |
| Bug del original, anotado para que Emanuel decida | P-C30 (Q-C1850: el servidor rechaza una caminata larga y el cliente sigue solo) |

P-C30: el servidor rechaza una caminata que termina a 15 celdas o más de donde terminó la anterior. MuRet manda lo mismo
que el original; cortar el camino en `SendThePath` (`GameMovement.cpp`) lo mejoraría.

El servidor es el GameServer 0.97 reconstruido con su DLL, que pasa casi todos los paquetes a 1.02. Los que no pasa y el
cliente descartaba son el `45`, el `12` de quien se saca el anillo, el `31` de la caja del caos y el `2C`: ahora se leen.

## Lo que todavía podía cerrar el juego: hecho

P-C299 (el recorrido de cámara solo corre en Crywolf), P-C53 (el animal mercader y el objeto de Devias casi
transparentes) y P-C480 (el final del grito del cuervo sin el cuervo dibujado). Apareció uno más, Q-C1340: el estado de
Crywolf que llega en otro mapa buscaba archivos que no existen y cerraba el juego con el aviso fatal.

## Lo que se ve o se oye

| Fila | Qué está en duda | Cómo se resuelve |
| --- | --- | --- |
| P-C535 | En Chaos Castle los jugadores no se desvanecen ni pierden la sombra como los monstruos; el original ya está leído, falta escribirlo. | leer el ASM |
| P-C23 | Según la fila falta el fuego que aparece cada 8 segundos sobre el castillo del login (no lo encontré en el código); el resto es comparar a ojo. | leer el ASM |
| P-C176 | Los modelos cargan y se dibujan, pero los cambios de malla que anota el alta no los lee nadie: el Drakan de Icarus (monstruo 73) puede verse distinto. | leer el ASM |
| P-C58 | Casi todos los cortes ya se resolvieron. Falta confirmar si las grietas del terremoto del Dark Lord se dibujan como en el original. | leer el ASM |
| P-C74 | Un ítem con brillo en el inventario podría verse sin sus destellos, porque van a la lista del mundo; hay que ver cuándo la dibuja el original. | leer el ASM |
| P-C290 | El aviso de Devil Square y Blood Castle puede salir sin el nombre ni los minutos; ver el texto real y decidir mostrarlos igual. | correr nuestro cliente |
| P-C249 | Los textos del contrato de Crywolf faltan en el archivo de textos del repo; ver con nuestro cliente y el archivo real que la ventana no salga vacía. | correr nuestro cliente |
| P-C171 | El servidor manda la lista de misiones sin datos y el original usaba restos del paquete anterior; MuRet pone cero: confirmar que las misiones se ven bien así. | leer el código del servidor |
| P-C08 | El Enter del teclado numérico no hace nada en MuRet (en el original vale igual que el otro); con NumLock apagado tampoco andan sus flechas. Es arreglar código, no medir. | escribir el código |
| P-C07 | Puede faltar o sonar mal algún efecto de sonido: falta revisar qué dispara cada uno. La comparación fina de audio no hace falta. | leer el ASM |
| P-C21 | No consta que Cancelar en la ventana de la cuenta se haya vuelto a probar contra el servidor; una vez el cliente se cerró. | correr nuestro cliente |
| P-C55 | Casi todo se dibuja; falta recorrer con nuestro cliente todos los mapas y equipos para ver que ninguno se corte o salga incompleto. | correr nuestro cliente |

## Lo que recibe el servidor, o lo que leemos de él

| Fila | Qué está en duda | Cómo se resuelve |
| --- | --- | --- |
| P-C28 | El original pide las misiones al entrar al mundo y nuestro cliente no manda ese pedido, solo al hablar con un NPC. El resto es de cuadros y azar. | leer el ASM |
| P-C293 | El servidor manda el tiempo de guerra de gremios con 6 bytes y nosotros pedimos 8, así que lo descartamos; el código del servidor ya lo muestra. | leer el código del servidor |
| P-C30 | Caminar: un clic durante un camino largo y el paso de atrás tras caminar mucho cambian lo que recibe el servidor; hoy están deducidos del código. | leer el ASM |
| P-C31 | Nunca se vio pasar por un portal caminando: hay que confirmar qué contesta el servidor, con nivel bajo o con un portal que él no tenga igual. | leer el código del servidor |
| P-C16 | Crear y borrar personaje nunca se comparó con el cable: el código del servidor dice qué recibe y qué contesta ante nombre repetido o código errado. | leer el código del servidor |
| P-C72 | Falta comparar el paquete de mover ítems con la captura real, y ver qué se manda al soltar uno apilable sobre el borde de la grilla. | correr nuestro cliente |
| P-C275 | No se leyó qué contesta el servidor al usar libros, esferas y joyas; se puede ver en su código. | leer el código del servidor |
| P-C282 | El original espera medio segundo antes de pedir otra vez la alianza y nosotros no; ver si el servidor puede devolver la lista vieja. | leer el código del servidor |
| P-C296 | Confirmar en el código del servidor que lee como mandamos la entrada a Devil Square y Blood Castle (cuadrado, puente y casilla). | leer el código del servidor |
| P-C05 | Falta cotejar campo por campo el login y el latido que mandamos, sobre todo el reloj. Riesgo bajo: basta mirar qué controla el servidor y una captura de nuestro cliente. | leer el código del servidor |

## Lo que depende del servidor que se use

| Fila | Qué está en duda | Cómo se resuelve |
| --- | --- | --- |
| P-C160 | En la VM el servidor mandó otros jugadores con registros más cortos que los que MuRet lee; hay que probar MuRet contra ese servidor para ver si los lee bien. | correr nuestro cliente |
| P-C172 | Hay dos formatos para los monstruos que entran (el del cliente y uno más corto del servidor); probar MuRet contra el servidor en uso para ver si llega traducido. | correr nuestro cliente |
| P-C190 | Tienda, almacén y caja del caos esperan ítems en formato 1.02; hay que confirmar que el servidor que se use los manda así y no en formato 0.97. | leer el código del servidor |
| P-C270 | Hay que ver si el servidor que se use manda los ítems del piso con los largos 1.02 o los cortos 0.97; con los cortos, algún aviso o el zen podría no aplicarse. | leer el código del servidor |
| P-C283 | La lista del gremio se lee con el formato 1.02 y el servidor 0.97 la manda con otro tamaño; falta ver qué manda el servidor real y la alianza. | leer el código del servidor |
| P-C313 | Los mensajes de la tienda personal salen solo de leer el original; ningún servidor de los nuestros la tiene, así que se revisan contra el original o quedan para un servidor que la tenga. | leer el ASM |
| P-C184 | Amigos: los mensajes salen solo del original porque nuestro servidor no los tiene; hará falta un servidor con amigos para probarlos. | leer el ASM |
| P-C214 | Cartas y chat con amigos: los mensajes salen solo del original; ningún servidor nuestro los tiene para confirmarlos. | leer el ASM |

## Las que se dejan

Solo exactitud:

P-C13, P-C14, P-C15, P-C17, P-C18, P-C19, P-C20, P-C22, P-C24, P-C26, P-C27, P-C29, P-C34, P-C36, P-C38, P-C39,
P-C40, P-C41, P-C42, P-C43, P-C46, P-C48, P-C49, P-C51, P-C54, P-C57, P-C60, P-C61, P-C80, P-C85, P-C89, P-C96,
P-C97, P-C103, P-C104, P-C121, P-C123, P-C125, P-C140, P-C150, P-C267, P-C256, P-C259, P-C347, P-C323, P-C177,
P-C242, P-C243, P-C244, P-C330, P-C335, P-C337, P-C352, P-C353, P-C356, P-C200, P-C206, P-C207, P-C342, P-C280,
P-C286, P-C181, P-C186, P-C217, P-C359, P-C247, P-C294, P-C297, P-C298, P-C328, P-C329, P-C341, P-C366, P-C303,
P-C402, P-C521, P-C522, P-C523, P-C524, P-C536, P-C542, P-C543, P-C544, P-C545, P-C548, P-C32, P-C50, P-C73, P-C83,
P-C88, P-C98, P-C111, P-C120, P-C122, P-C135, P-C146, P-C260, P-C262, P-C245, P-C221, P-C164, P-C170, P-C173, P-C205,
P-C370, P-C343, P-C332, P-C271, P-C401, P-C411, P-C413, P-C430, P-C440, P-C541.

Ya resueltas:

P-C04, P-C33, P-C35, P-C37, P-C44, P-C45, P-C47, P-C52, P-C82, P-C90, P-C136, P-C246, P-C269, P-C358, P-C220, P-C223,
P-C224, P-C252, P-C258, P-C231, P-C345, P-C152, P-C162, P-C163, P-C179, P-C240, P-C336, P-C203, P-C208, P-C209,
P-C312, P-C362, P-C364, P-C182, P-C187, P-C218, P-C192, P-C193, P-C194, P-C195, P-C197, P-C198, P-C338, P-C339,
P-C340, P-C367, P-C368, P-C300, P-C02, P-C03, P-C09, P-C10, P-C11, P-C12, P-C25, P-C59, P-C62, P-C63, P-C70, P-C71,
P-C77, P-C78, P-C79, P-C81, P-C91, P-C95, P-C99, P-C102, P-C116, P-C117, P-C261, P-C264, P-C265, P-C266, P-C268,
P-C222, P-C250, P-C251, P-C253, P-C255, P-C257, P-C346, P-C360, P-C230, P-C326, P-C327, P-C344, P-C233, P-C161,
P-C175, P-C178, P-C204, P-C235, P-C273, P-C274, P-C288, P-C241, P-C334, P-C363, P-C272, P-C284, P-C369, P-C285,
P-C291, P-C292, P-C295, P-C191, P-C199, P-C301, P-C302, P-C400, P-C410, P-C412, P-C420, P-C422, P-C460, P-C470,
P-C540, P-C550.
