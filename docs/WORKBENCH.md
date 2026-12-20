# Double Pacman desde Workbench

`sh tools/build-workbench.sh DIR` deja `DoublePacman` y `DoublePacman.info` en `DIR`.
Hay que copiar los dos juntos al mismo cajón. El disquete de arranque (ADF) sigue igual y no usa Workbench.

## Arranque

[platform/start.S](../platform/start.S) detecta el arranque desde Workbench (`pr_CLI` = 0) y hace lo siguiente:

1. Espera el mensaje WBStartup en `pr_MsgPort`.
2. Corre el juego sin argumentos. Con un mensaje WBStartup no existen los modos `cheat` ni `test`, que sólo se pasan desde el CLI.
3. Al salir, devuelve el mensaje con `Forbid` + `ReplyMsg`.

Desde Workbench no hay consola, así que el texto final y los errores de ejecución no se escriben en ningún lado.

## Memoria

[tools/elf_to_hunk.py](../tools/elf_to_hunk.py) separa el ejecutable en cuatro hunks. Sólo lo que lee el hardware pide memoria Chip. Esos datos se marcan con `DP_CHIP` o `DP_CHIP_BSS` ([platform/chipmem.h](../platform/chipmem.h)): pantallas, listas del copper, bloque de la fruta, sprites, onda de sonido y la lista nula del copper.

| Hunk | Bytes | Memoria |
|---|---:|---|
| CODE (código y datos del CPU) | 191.024 | cualquiera |
| DATA chip (sprites, onda, copper nulo) | 23.488 | Chip |
| BSS chip (pantallas, copper, fruta) | 160.824 | Chip |
| BSS | 5.384 | cualquiera |

En total ocupa 380.720 bytes, de los cuales 184.312 tienen que estar en Chip.

| Máquina | Desde Workbench |
|---|---|
| A500 con 512 KB Chip, sin ampliación | No arranca: Workbench 1.3 deja 345.784 bytes libres y el juego necesita 380.720. Workbench muestra "Error while opening DoublePacman: 103". En esa máquina se juega desde el ADF. |
| 512 KB Chip + 512 KB de ampliación (lenta o Fast) | Arranca. |
| 1 MB Chip o más | Arranca. |

Un programa sin datos `DP_CHIP` sale igual que antes. El lanzador `Execute` del ADF no cambia: sha256 `ced40e6b…`.

## Ícono

[tools/make_icon.py](../tools/make_icon.py) arma el ícono a partir del original de Windows, `reference/dpacman/dpacman.ico` (48×48, 16 colores). Trae dos imágenes:

- **Clásica**, que se ve en Workbench 1.3 y posteriores. Tiene 96×48 píxeles y 2 planos: ancho doble porque los píxeles de Workbench PAL de 640×256 son el doble de altos que de anchos. Los colores están pensados para la paleta de 2.x/3.x (gris, negro, blanco y azul). En 1.3 el blanco y el negro salen invertidos, porque esa paleta los tiene en otro orden.
- **GlowIcon** (`FORM ICON`), para OS 3.5 en adelante, 3.2, AROS, MorphOS y OS4. Usa los píxeles y los 13 colores exactos del original, sin marco agregado y con transparencia. En estado seleccionado la paleta se aclara un 35 %.

Pila: 8192 bytes. Tipo: herramienta (WBTOOL).

## Pruebas (2026-12-19)

- **WinUAE, A500 con KS 1.3 y Workbench 1.3.3, doble clic real:**
  - con 512 KB, error 103 sin colgarse;
  - con 512 KB + 512 KB de memoria lenta, el juego arranca y la portada se ve bien.
- **Sin ventana** (SDL dummy), con [tests/amiga/wbrun.c](../tests/amiga/wbrun.c), que hace lo mismo que Workbench: LoadSeg, CreateProc y WBStartup. Se usa con una compilación `-DDP_AUTOTEST`, que aprieta F1, mueve, sale con Esc e informa en qué direcciones quedó cada hunk.
  - **KS 1.3, 512 KB Chip + 512 KB lenta.** Los datos Chip quedan en `$016174` y `$016288`; el código y el BSS, en `$C1xxxx` y `$C3xxxx`. WBStartup se devuelve bien. La Chip libre vuelve exacta y el total queda 24 bytes abajo, igual que con un programa vacío: es el CreateProc de 1.3, no el juego.
  - **KS 3.1, 1 MB Chip.** `icon.library` v40 lee el `.info`. El juego corre y sale, y la memoria vuelve exacta.
- **GlowIcon:** sólo se comprobó en la Mac, comprimiendo y descomprimiendo la imagen RLE. No se probó en un Workbench 3.5 o posterior real.
