# Assets

`Client/assets/Data/` es la `Data\` entera del cliente original, los 5726 archivos tal cual: el
original que MuRet reimagina y la base de los tests golden y de memoria (decidido por Emanuel el
2026-11-04, `AGENTS.md` y D-C7 del roadmap). Los nombres van como vienen, con mayúsculas mezcladas
(`player\`, `World7\`): MuRet los busca sin mirarlas, como Windows.

Nada de adentro se toca. El `.gitattributes` de la raíz la marca `-text`, para que git no le
cambie un fin de línea a `Macro.txt` ni a un `.bmd` sin un byte 0. `Data.sha256` tiene el hash
de cada archivo.

`Data/MuRet/` es la excepción: es de MuRet, no del original, y no está en `Data.sha256`. En `MuRet/Lang/` van las
traducciones de `Local/Text.bmd` (`game.pot` y los `.po`), que arma `mutools text` (su
[README](../tools/mutools/README.md#translations)). El paquete de Windows la lleva porque copia `Data` entera.

## Verificarla

```bash
cd Client/assets/Data && sha256sum -c --quiet ../Data.sha256
```

Sin salida es que están todos y son iguales. Un archivo que falta o que cambió sale con `FAILED`.
Los que sobran no se ven: los del original son 5726 (`find . -type f -not -path './MuRet/*' | wc -l`). Sirve también para una `Data\` de
otra instalación, con los nombres con las mismas mayúsculas.

## Usarla

Es la base del proyecto: no hace falta otra copia (2026-11-04). Los tests la leen solos, sin
`MU_CLIENT_GOLDEN_DIR` (D-C9). A `Main` se le pasa como cualquier carpeta de datos:

```bash
./build/linux-x64-debug/bin/main --data Client/assets/Data
```

O en `muret-client.ini`, con `[Data] Path`. Una ruta relativa ahí se toma desde la carpeta del
ejecutable, no desde la actual (el [README del cliente](../README.md)): mejor la absoluta.

## Regenerar el manifiesto

Solo si cambia la `Data\` que usa el proyecto, y en el mismo PR que lo explique:

```bash
cd Client/assets/Data && LC_ALL=C find . -type f -not -path './MuRet/*' -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > ../Data.sha256
```

## ServerData

`Client/assets/ServerData/` holds the map files of the server MuRet plays against (the repack's GameServer 1.02 with
MyDll), from the clean copy of its `data` folder Emanuel sent on 2026-11-27: the 18 `Terrain<N>.att` MyDll loads
(1 to 12, 19, 25, 31, 32, 34 and 35), `MonsterSetBase.txt`, `gate.txt` and `Monster.txt`, as they came. The rest of
that folder (addresses, configuration, shops) stays out. The world editor's tests read them; nothing writes them.
`ServerData.sha256` has each file's hash, checked and regenerated as above:

```bash
cd Client/assets/ServerData && sha256sum -c --quiet ../ServerData.sha256
cd Client/assets/ServerData && LC_ALL=C find . -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > ../ServerData.sha256
```
