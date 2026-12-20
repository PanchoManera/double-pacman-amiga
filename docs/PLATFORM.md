# Plataforma Amiga OCS/ECS (motor literal)

Objetivo: A500 PAL, 68000, 512 KB de Chip en total, sin Fast, AmigaOS 1.3 desde disquete. Toda la lógica y la secuencia de pantallas salen de `src/orig/orig_core.c` (traducción literal de PACMAN.PAS, validada contra el oráculo FPC en `tests/oracle/`). La plataforma sólo ejecuta los eventos del motor (`orig_evento_t`) en una línea de tiempo virtual DOS. Las mediciones históricas del motor viejo están en `evidence/PLATFORM-EVIDENCE.json` y en los demás JSON de `evidence/`, y no valen para este binario.

## Compilación

```
python3 tools/generate_assets.py          # assets/dpac_assets.h y assets/dpac_assets-report.json
sh tools/build-amiga.sh OUT platform/main.c
sh tools/build-boot.sh OUT                # lanzador c/Execute
```

`build-amiga.sh` compila con m68k-elf-gcc (`-m68000 -mshort -O2`, freestanding) start.S, ocs.c, vga.c, runtime.c, `src/orig/orig_core.c` y main.c. `tools/elf_to_hunk.py` genera un HUNK_CODE (texto, rodata y data) en cualquier memoria, un HUNK_DATA y un HUNK_BSS MEMF_CHIP con lo que lee el DMA (pantallas, copper, sprites, bloque de la fruta y onda de Paula, marcados con `DP_CHIP`/`DP_CHIP_BSS` de `platform/chipmem.h`) y un HUNK_BSS para el resto. Sin secciones Chip, como en el lanzador, todo va a Chip y un BSS de hasta 256 bytes se rellena con ceros dentro del código para que quede un solo hunk. Ver [WORKBENCH.md](WORKBENCH.md).

## Archivos

| Archivo | Contenido |
|---|---|
| `platform/main.c` | Línea de tiempo, eventos del motor, parlante, teclado y joysticks, Randomize, CLI (`cheat`, `test`), secuencia de `PACMAN.PAS`. |
| `platform/vga.c/.h` | VGA 320x200 emulado en 5 planos entrelazados. FSPRITE3 (Show), Dibuja_laberinto/fondo, borra_punto(_GROSO), texto BIOS, load_screen, DAC de 256 entradas, copper y bancos de paleta. |
| `platform/ocs.c/.h` | dos.library (Write/Read de la consola, argumentos), battclock/DateStamp, tomar y devolver el hardware (Forbid/Disable, LoadView, DMA), filtro del LED apagado mientras corre el juego y motores de disquetera apagados al tomar el hardware. |
| `platform/hw.h` | Acceso a registros. Con `DP_HOST` llama al emulador de `tests/host/host_hw.c`. |
| `platform/input.h` | Decodificador de JOYxDAT. |
| `platform/start.S`, `boot.c`, `runtime.c`, `amiga.ld` | Entrada del HUNK (guarda a0/d0 de la línea de comandos), lanzador del disco, memcpy/memset/división. |
| `tools/generate_assets.py` | Lee `reference/original` (PACMAN.LVL, *.COL, *.SPF, SALIDA/GAMEO/FIN.VGA) y la fuente BIOS 8x8 de `tests/fixtures/engine-oracle/`, y genera `assets/dpac_assets.h`. |

## Video

- Pantalla: 320x200 en las líneas 72..271 (DIWSTRT 0x4881, DIWSTOP 0x10C1), 5 planos entrelazados de 40 bytes (200 bytes por fila).
- Buffers en Chip: VGA (lo que muestra el original), MID y BACK (FSPRITE3) y DISP (lo que ve el Amiga).
- Copia a DISP según el haz, como la VRAM del original (lo que se escribe se ve en la próxima pasada del haz):
  - `vga_flush_safe`, después de cada dibujo (SHOW, TEXT, borrado de puntos, FONDO), copia ya los rectángulos sucios que están lejos de la línea que se está mostrando (más de 24 líneas debajo o ya pasados).
  - Los que cruzan el haz quedan para `vga_flush`, en el borrado vertical (línea ≥ 272 o < 40), para no cortar la imagen.
  - No copia mientras haya un cambio de paleta pendiente (`pal_dirty`): los colores de la banda de la fruta sólo cambian con el copper en `vga_flush`.
  - Medido en WinUAE (A500 PAL ciclo exacto, partida de nivel 1, 475 cuadros): 446 cuadros tuvieron dibujo y 434 mostraron su imagen en ese mismo cuadro. Los otros 12 cruzaban el haz y se vieron en el cuadro siguiente. Antes, sólo con la copia en el borrado vertical, eran unos 36 cuadros por segundo.
- COP1LC se escribe con `cop1_set`, fuera de las líneas 309..312, para que el reinicio del copper al empezar el cuadro no caiga entre las dos palabras del `move.l`.
- Show de FSPRITE3 replicado desde el desensamblado:
  1. Dibuja en MID cada sprite con `on`, con transparencia y recorte.
  2. Copia MID a VGA por bandas `y div 20` con la misma aritmética de rectángulo: alto recortado, (1,1) para fuera de pantalla, ancho completo con stride 320.
  3. Restaura BACK sobre MID.
- El blitter hace los sprites sin recorte, la copia de rectángulos y el borrado. Los casos recortados los hace la CPU.
- Texto: fuente BIOS 8x8, color 79, opaco, posiciones de gotoxy, salto a la línea siguiente pasada la columna 40.
- `muestra_vidas` y 'Level N' salen del motor como eventos TEXT, así que el dígito viejo queda igual que en el original.
- El sprite por blitter pone en 0 BLTADAT y BLTBDAT antes de cada blit: los bits que entran por el desplazamiento en la primera palabra salen de ahí y fuera del sprite no se toca nada (el banco verifica que el dato viejo de A sea 0 en todo blit desplazado).
- Cartel de FSPRITE3 sin registrar: al final de cada Show, si en el byte de shift del BIOS (0040:0017) están los dos Shift, Ctrl, Alt, Bloq Despl, Bloq Num y Bloq Mayús, el original pasa a modo texto, pone el cartel (DS:0006 de PACMAN.EXE con XOR 0xFF, 4000 bytes a B800:0000), GotoXY(1,24) y Halt(1). El port lo dibuja en 640x200 hires de 4 planos con la fuente 8x8, los colores del modo texto, el parpadeo de los atributos con bit 7 (cada 16 cuadros VGA) y el cursor (cada 8), espera una tecla y vuelve al CLI con código 1.

## Paleta

- Cada `setcol` actualiza un DAC de 6 bits por canal. A OCS se pasa con `(v*15+31)//63`.
- Los fades son los del motor, paso por paso. El motor los manda compactos (`ORIG_EV_FADE_PASO`, `G.fade_compacto`): un evento por paso en vez de 256 `setcol`, con el mismo resultado (el oráculo lo verifica expandiéndolo). `vga_fade_step` es perezoso: mientras los pasos de un mismo fundido llegan seguidos, el DAC es f(dac, k) y el copper calcula sólo los colores que usa. Antes un paso costaba unos 58 ms en el 68000 y los fundidos duraban varios segundos.
- Paleta en negro: si los 256 colores dan 0 en 12 bits, el copper apaga los planos (`BPLCON0 = 0x0200`, se ve COLOR00 = negro) y el flush no copia a DISP. La imagen es la misma (negra), pero el 68000 recupera el bus y el blitter queda libre mientras se dibuja el laberinto. Lo pendiente se copia entero al empezar el negro (`vga_commit_dark`), antes del primer paso visible.
- Pantalla de juego:
  - 29 registros base, que unen las entradas de PACMAN.COL que tienen la misma terna, salvo 146, 158 y 248, que cambian en el juego.
  - Una banda de copper en las líneas 99..111 para los colores propios de la fruta. Para cada fruta se eligen registros libres en esa banda: los no usados por el fondo, ni por los actores, ni por los colores base de la fruta.
- SALIDA y GAMEO tienen su propia tabla de representantes.
- El DAC arranca con la paleta por defecto del modo 13h (16 EGA, 16 grises, 216 tonos), como tras `setgraph`: SALIDA.VGA se ve con esos colores un cuadro, hasta el primer paso del fadein (en DOSBox, el `blockread` es instantáneo y pasa lo mismo).
- Las pantallas SALIDA, GAMEO y FIN se guardan en PackBits; desempacar SALIDA tarda 86 ms en el 68000 (medido en WinUAE), del orden de leer 64 KB del disco rígido en una PC de 1994.
- FIN.VGA (73 colores en algunas líneas, contra 32 registros) cambia colores a mitad de línea con el copper:
  - El generador (`tools/generate_assets.py`) usa un modelo de tiempos del copper calibrado en WinUAE: el ciclo 0xE2 no lo puede usar, y tras un WAIT la condición se cumple en h−2 más un ciclo de despertar. Reparte los registros con el criterio de Belady: 349 WAIT y 2970 instrucciones.
  - Dos listas sobre MID y BACK (no se dibuja en ellas mientras se ve FIN): se escribe la que no está en uso y se cambia COP1LC.
  - Los fundidos usan una rutina 68000 generada que parcha sólo los valores de color (4 a 10 ms por paso); el generador la verifica con un intérprete.
  - Medido en WinUAE: 99,19 % de los píxeles exactos (antes 94,6 %); durante el fundido de salida, entre 98,3 y 98,8 %. Es la única pantalla que no es exacta: algunas líneas piden más cambios de color de los que el copper llega a hacer.
  - Cada paso de fundido de FIN se ve unos 2 cuadros después de calcularse.

## Línea de tiempo

`vnow` es la hora virtual DOS en µs. La hora real sale del TOD de la CIA-B (líneas de 64 µs) y, si no avanza, del contador de beam. Cada WAIT suma su costo y espera a que la hora real lo alcance; si el atraso pasa de 250 ms, se reancla.

| Evento | Costo |
|---|---|
| `wait n` | n ms |
| WaitRetrace en main_loop2 | 13,5 ms (`DP_STEP_HALF_MS = 27`) |
| Paso de fadein (WaitRetrace con `c = ORIG_RETRACE_FADEIN`) | 19,4 ms |
| Paso de Fade_to_black / Fade_to_black2 (`c = ORIG_RETRACE_FADEOUT`), incluido el primero | 17,25 ms |
| Paso de sonido_fantasma y me_cagastes (`ORIG_EV_BLOCK`) | 1,05 ms (`wait ms_beep` + 0,05) |
| Negro entre niveles y del menú al juego | 700 ms desde el último paso del fundido de salida hasta el primer paso del fadein (medido en WinUAE: 0,70 s; antes el dibujo del laberinto lo llevaba a 0,82–0,88 s) |

Los cambios de sonido se escriben en Paula en el momento real que les corresponde, dentro del bucle de espera, y no quedan cuantizados al VBlank. La única demora posible es la copia de un cuadro que coincida con ese momento, de alrededor de 1 ms.

## Sonido

El parlante de PC se emula con una onda cuadrada unipolar de 2 muestras en bucle (+127 y 0; reposo en 0, el "bajo" del 8253), en los canales 0 y 1:

- AUDxPER = `round(div*3546895/1193182/2)` con `div = 1193181 div hz`.
- `nosound` pone AUDxVOL en 0 (corta en el acto, como el puerto 61h), después apaga el DMA y deja AUDxPER en 124. Paula termina la palabra en curso; si un `sound` llega antes de que quede libre, se espera (como mucho dos muestras) para que la fase arranque en alto como el modo 3 del 8253.
- Cuando ya suena, sólo se cambia AUDxPER, así que la fase sigue como en el PIT.
- `sound(hz)` con hz ≤ 18 no hace nada, como en TP7.

Ya no hay PCM precalculado.

- El filtro del LED se apaga mientras corre el juego (CIAA PRA bit 1) y se restaura al salir. El filtro RC fijo de unos 4,4 kHz del A500 no se puede quitar: los armónicos altos de los tonos quedan algo atenuados respecto del parlante del PC.

## Entrada

- `presionada[]` usa scancodes de PC. Las teclas del Amiga se traducen con `pc_of_amiga[]`: letras, números, F1-F10, flechas (72/80/75/77), teclado numérico (71..83), Esc, Enter, Shift, Ctrl, Alt, Bloq Mayús, las dos teclas ISO (0x2B = 43, 0x30 = 86), y `(` y `)` del teclado numérico como Bloq Num (69) y Bloq Despl (70), que el Amiga no tiene.
- `KeyPressed` queda verdadero si la última tecla pulsada no es un modificador ni un Bloq.
- Se lleva el byte de shift del BIOS (0040:0017): Shift, Ctrl y Alt mientras están apretados; Bloq Num (arranca prendido) y Bloq Despl conmutan al apretar; Bloq Mayús sigue la luz del teclado del Amiga.
- F5 es también la tecla F5 del PC (63, cuenta para KeyPressed) y además rota entre tres modos, sin mostrar nada en pantalla:
  - sólo teclado;
  - teclado más joystick en el puerto 2, que maneja las flechas (modo por defecto);
  - dos joysticks: el puerto 2 maneja las flechas y el puerto 1, WASD.

## Arranque, CLI y semilla

- Al arrancar se borra la consola (`clrscr` de PACMAN.PAS:843), y antes de tomar la máquina se espera `Delay(10)` para que se suelte el Return del comando (si no, el CLI lo repite al volver).
- Al tomar la máquina se apagan los sprites del hardware (puntero del mouse) y se lee la hora con timer.device (TR_GETSYSTIME). Al devolverla se ajusta la hora con TR_SETSYSTIME más el tiempo jugado (líneas del TOD de la CIA-B), porque con las interrupciones apagadas el reloj del sistema no avanza. Verificado en WinUAE.
- El TOD de la CIA-B se lee HI→MID→LO (la lectura de HI congela la cuenta), así que se acepta todo delta: una espera larga sin muestrear (por ejemplo, dejar la pantalla FIN esperando una tecla) no congela el reloj.

- `DoublePacman cheat` y `DoublePacman test` funcionan como `paramstr(1)` del original; lo que sigue se ignora. `test` siempre pregunta "Nivel inicial:" por la consola y lee el número con la semántica de Read de TP (`test 5` también pregunta).
- Errores de ejecución, medidos con el original en DOSBox 0.74-3 (salida estándar redirigida para la dirección):
  - 106 (nivel no numérico): `Runtime error 106 at 0000:3A91.` en la consola.
  - 200 (nivel 0: `c_principal mod velp` con el registro 0): `Runtime error 200 at 0000:1830.` escrito por el teletipo del BIOS sobre la pantalla del juego, en el cursor que dejó el último Write del HUD, índice 15 sobre 0, celda entera, corte a las 40 columnas.
  - 100 (nivel ≥ 101): `Runtime error 100 at 0000:1570.` dos veces, con el DAC en negro (no se ve).
  
  El port lo dibuja igual (`vga_tty`, slot 29 con el color del índice 15), deja la pantalla hasta una tecla (el original vuelve al prompt de DOS sin cambiar de modo) y escribe el mismo texto en el CLI. El código de retorno es el número de error.
- La salida normal imprime `Ahhh!!! DOS Again!...`.
- Randomize toma la hora de battclock.resource si existe, si no de DateStamp. La convierte a ticks del BIOS y a h:m:s.cs, como GetTime en DOSBox.
- No hay highscore: el original sólo lee PACMAN.REC y el port no muestra ni guarda nada.

## Memoria

- HUNK_CODE: 214.104 bytes. HUNK_BSS: 166.204 bytes. En total son 380.308 bytes de Chip.
- Archivo en disco: 223.916 bytes.
- Con 416.856 bytes de Chip libres medidos después del arranque de 1.3, quedan unos 36 KB de margen. El ADF arranca y juega en WinUAE con A500 PAL, Kickstart 1.3 y 512 KB de Chip sin Fast.

## Pruebas

- `sh tests/host/run.sh [escenarios]`: compila main.c, vga.c y orig_core.c para el host, con hardware emulado (blitter, copper, CIA, Paula, teclado, joysticks), y corre 8 escenarios:
  - F1 con juego con teclado, keypad y joystick
  - F3 con 3 niveles
  - test 100 (por consola) hasta FIN, que se cierra con F5
  - `test 5` con 0 por consola: error 200
  - error 100
  - `test 7` con `abc` por consola: error 106
  - cheat
  - cartel de FSPRITE3 (Shift, Ctrl, Alt y los tres Bloq durante el juego)

  En cada copia a pantalla compara todos los píxeles contra un modelo de referencia chunky 320x200 hecho con los archivos originales y la paleta de 4 bits. También mide la línea de tiempo: iteración, pasos de fade (incluido el primero de cada fundido de salida, y que el tipo de los setcol coincida con la marca del motor), clic (en los eventos y como pulso alto a la salida de Paula), bip, negro entre niveles y paso de barrido. Paula se modela con su máquina de estados de palabra: falla si el DMA se corta con volumen o si se reactiva con la palabra anterior en curso. El blitter conserva los datos viejos de A y B entre blits.
- Variables: `DP_HOST_OUT` es el directorio de salida y `DP_HOST_TRACE=1` muestra la posición, el puntaje y las teclas cada segundo.
- `tests/oracle/run_diff.sh`: motor contra el oráculo FPC.
- `tests/validate_pal_fps.py`, `compare_pal_runs.py` y `planar_timing.py`, con sus pruebas unitarias.
- `tests/boot_launcher_test.py` necesita machine68k.

## Diferencias con el original

Corregibles pero pendientes:

- Carga de SALIDA, GAMEO y FIN: el port tarda lo que lleva desempacar (86 ms SALIDA); el tiempo de lectura del disco del original depende de la PC y no se modela.
- No se modela la repetición automática de teclas.
- Al volver del cartel de FSPRITE3 y de los Runtime error 100/200, el original deja la pantalla con el prompt de DOS debajo; el port la muestra hasta una tecla y vuelve al CLI.

Inherentes al hardware (documentadas, sin arreglo exacto):

- El cartel de FSPRITE3 usa la fuente 8x8: la 8x16 del modo texto VGA en 200 líneas necesitaría entrelazado, que parpadea.
- FIN.VGA: 99,19 % de píxeles exactos (ver Paleta); algunas líneas piden más cambios de color de los que entran en el copper.
- Cadencia: VGA a 70 Hz contra PAL a 50 Hz. Cada `Show` se ve en la próxima pasada del haz de 50 Hz y cada `setcol` en el VBlank siguiente; cerca de un tercio de los Show no llega a verse y dos pasos de fade pueden caer en el mismo cuadro. La lógica y el sonido siguen la hora DOS.
- Proporción: 200 líneas de las 256 de PAL (píxel de unos 1,07:1 contra 1:1,2 en VGA): la imagen se ve más baja, con franjas de DAC[0]. Estirarla duplicaría líneas de forma no uniforme.
- Paleta de 4 bits por canal: los fades de 64 pasos cambian de brillo cada unos 4 pasos. Un dithering temporal agregaría parpadeo que el original no tiene.
- Frecuencias por debajo de unos 28 Hz quedan en el período máximo de Paula.
