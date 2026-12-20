# Double Pacman Amiga — matriz de aceptación

> Nota (integración del motor literal): este documento describe el motor viejo (`src/game.c`), que fue retirado. Los comandos y resultados de abajo son históricos y no valen para el binario actual. Ver `docs/PLATFORM.md` y `tests/host/run.sh`.


Estado inicial: **PENDIENTE**, no hay certificación de A500/512 KB por inspección.
Guardar por ejecución: SHA del binario y assets, configuración exacta, ROM sólo por hash (nunca distribuirla), comando, resultado, captura/log y memoria mínima. Separar host unitario, binario emulado y hardware. Fuente de comparación: reference/original/src/PACMAN.PAS y PAC2.PAS; juego original oficial ZIP SHA256 a1d48a73ec21c267d032e5f5cf67b761d3147f7a4492fba371304d4f4126e2a7.

| ID | Prueba | Resultado requerido | Estado |
|---|---|---|---|
| BOOT-01 | Arranque frío A500 OCS, 68000 7 MHz, PAL, 512 KB Chip, 0 Fast/Slow/expansión | Menú y partida sin fallo de asignación, ROM estándar documentada | PENDIENTE |
| MEM-01 | Medir código/datos/BSS/pila, bitplanes, sprites, audio y buffers, más memoria residente del sistema | Máximo vivo total cabe en 524288 bytes; registrar mínimo libre, sin asumir que todo Chip está disponible | PENDIENTE |
| MEM-02 | Completar partidas, repetir menú/partida 20 veces y cambiar modos | Sin crecimiento permanente de asignaciones ni corrupción | PENDIENTE |
| VIDEO-01 | Render en OCS PAL 50 Hz, todos los niveles, HUD y títulos | Imagen sin recortes, paleta legible y sin dependencia RTG/AGA/68020 | PENDIENTE |
| PERF-01 | 2 jugadores, máximo de fantasmas y efectos en pantalla | Medir frames y ticks por segundo durante 60 s; lógica estable al cambiar carga, sin velocidad dependiente del CPU | PENDIENTE |
| INPUT-01 | Ambos jugadores por teclado, direcciones opuestas y simultáneas | Controles independientes, sin bloqueo persistente al soltar; documentar límites de rollover físico | PENDIENTE |
| INPUT-02 | Joystick digital puerto 1 y puerto 2 por separado y simultáneos | Direcciones y botón correctos, no confundir bits de ambos puertos ni colisión con mouse | PENDIENTE |
| INPUT-03 | Teclado + joystick, intercambiar asignación de jugador y joystick desconectado | Sin interferencias; menú permite recuperar control | PENDIENTE |
| INPUT-04 | Escape/pausa/reanudar, mantener tecla mientras se cambia estado | Sin teclas pegadas, audio/timers y restauración del sistema correctos | PENDIENTE |
| GAME-01 | Cargar 100 niveles originales | Conversión conserva tamaño, título, paredes, puntos, túneles, velocidades, duración de poder y posiciones iniciales | PENDIENTE |
| GAME-02 | Cooperativo: ambos comen puntos, una muerte, muerte simultánea, completar nivel | Vidas, puntos y avance coinciden con reglas originales; ninguno bloquea al otro | PENDIENTE |
| GAME-03 | Competitivo: A toma poder y alcanza B; repetir invertido; poder simultáneo | Predador/víctima y vencimiento conservan reglas originales | PENDIENTE |
| GAME-04 | Colisiones con paredes/esquinas/túneles, movimiento simultáneo y cruces entre celdas | Sin atravesar pared, salir del tablero ni saltarse colisiones | PENDIENTE |
| AI-01 | Fantasmas en las cuatro direcciones, persecución y huida, semillas fijadas | Todos se desplazan y persiguen; no reproducir defecto DOS de fantasmas inmóviles/movimiento inválido | PENDIENTE |
| GAME-05 | Fruta, bonus, vida extra, game over y nivel 100 → final | Puntuación y límites documentados, sin overflow ni leer nivel 101 del archivo | PENDIENTE |
| AUDIO-01 | Efectos y música originales cuando existan, eventos simultáneos | Sonido funcional Paula sin bloquear lógica; volumen y mezcla coherentes | PENDIENTE |
| DATA-01 | Archivo truncado, nivel fuera de rango y assets ausentes | Error legible y salida segura, sin lecturas fuera de límites | PENDIENTE |
| EXIT-01 | Salir después de jugar y tras error | Restaurar copper, interrupciones, audio, teclado y DMA que el programa haya tomado | PENDIENTE |
| LEGAL-01 | Entrega pública | GPL2, copyright Mauro/Breadbin, fuente correspondiente y procedencia de recursos conservados | PENDIENTE |

## Hallazgos comprobados por lectura

- ZIP oficial incluye `readme.txt`: EMS/EMM386 degrada rendimiento y altera fantasmas. Recomienda DOS puro sin EMS; parámetros de velocidad varían según DOSBox/FreeDOS/hardware. No tomar tiempos de espera de DOS como reloj portátil.
- Página oficial pide `LOADFIX` antes de `PACMAN.EXE` en DOSBox. AI-01 debe distinguir este defecto ambiental de las reglas de persecución.
- `PACMAN.PAS` termina partida al llegar `nivel = 101`; comprobar final después de 100 niveles, sin indexar 101.
- Memoria de pantalla: 320×256×4 planos = 40960 bytes; doble buffer = 81920. Cinco planos = 51200 por buffer/102400 doble. Estos importes NO incluyen HUD separado, copper/sprites, audio, programa, pila ni sistema. Se exige MEM-01 completo.
- El sitio oficial dice desarrollado en 286/1 MB en 1994, pero distribuye ZIP para 486/Pentium. Esto no certifica ni invalida el objetivo Amiga; sólo exige medición independiente.

No se arrancó emulador, no se ejecutó el juego DOS y no se hizo ninguna recuperación de almacenamiento durante esta revisión.

## Ejecución host — 18 diciembre 2026

Comando: `python3 tests/fixtures/QA-data/check_levels.py`. Resultado: **3 tests PASS**. Compila `src/game.c` con `cc -shared -fPIC` en temporal y declara la ABI ctypes explícitamente. Compara 100 registros jugables originales (índices1..100; archivo101×627), sus2000filas, duración, velocidades, ajuste fino y títulos contra un parser Python independiente. Rechaza tamaños0/626/628, filaPascal29 y título41. Verifica las512combinaciones byte/dirección de transitabilidad contra las condiciones de `PAC2.PAS` (asterisco sólo horizontal).

Esta evidencia valida el decodificador y transitabilidad host, **no cierra GAME-01 completo** (falta conversión/render y partida), ni AI/input/emulación/hardware. El parser puede modificar parcialmente el resultado antes de rechazar una fila malformada: el llamador debe descartar el resultado si retorna0.

## Oráculos adicionales host — 18 diciembre 2026

- `python3 tests/fixtures/QA-data/check_planar.py`: **4 PASS**, 101 SPF originales convertidos y reconstruidos exactamente. Unión global: **49 índices**. Rechazo explícito de color ausente y >32 entradas; stride/padding y bits comprobados con17píxeles. Esto no valida una escena conjunta4planos: sólo16colores simultáneos, requiere política explícita de paleta, sin truncamiento silencioso.
- `cc -fsanitize=address,undefined -g -I src src/game.c tests/fixtures/QA-data/game_invariants.c -o /tmp/doublepac-qa-invariants && /tmp/doublepac-qa-invariants`: **PASS**,20000ticks de invariantes host, límites de coordenadas/remaining, puntuación no decreciente, superposición cooperativa sin muerte y controles independientes. Parte de los ticks después de gameover son deliberadamente inertes; no cuentan como20000frames jugables. No es equivalencia de IA ni prueba de rendimiento68000.
- Revisión comunicada a engine: velocidades y ajuste fino estaban decodificados pero aún no regulaban movimiento en tick; debe documentarse/corregirse para no confundir estado/carga con fidelidad. Revisión comunicada a platform:49índicesglobales no caben sin decisión de paleta en4planos.

## Paridad estricta y HUNK — revisión posterior

**Fallo reproducido** con `collision_parity.c`: original `CICLO1.INC` exige colisión rectangular `abs(dx)<7 && abs(dy)<6`; candidata inicial usaba distancia Manhattan<8. Caso dx6/dy5 debería quitar vida, no lo hacía (lives5). CompiladoASan/UBSan, salida1. Engine notificado; conservar reproducción y repetir después del arreglo. No interpretar la prueba roja como regresión ya corregida.

Auditoría estructural independiente del HUNK `/tmp/dpac-playable/DoublePacman` observado SHA256 `0c0dd184d588a5e1b5756206dd7427907290fc71472cb039164e08185c9fd3f6`:144920bytes archivo,143824bytes asignación marcadaCHIP,261relocations alineadas y dentro de rango, destino0, sin duplicados, HUNK_END exacto. Resta380464bytes teóricos antes deOS/pila/otrasasignaciones; **no certifica ejecución ni512KB**. Estas cifras pertenecen sólo a eseSHA, no a futuras recompilaciones.

Velocidad: el original usa WaitRetraceVGA; exigir medición de su frecuencia efectiva y reproducción cronológica antes de llamar idénticos los tiempos50Hz. Ninguno de100niveles tiene fine0; borde0 en API requiere contrato pero no afecta archivo original observado. Revisar también vidaextra por6comidas a máximaescala, menú/texto/HUD/sonidos originales y correspondencia exacta de todos losíndicespaleta; pendientes de paridad.

`input_oracle.c` compilado conASan/UBSan:64casosPASS (16combinacionesdireccionales×2puertos×2estadosbotón). Genera JOYDAT mediante ecuación independiente y CIA activo-bajo, comprueba máscara y aislamiento del botón del otro puerto. Incluye combinaciones diagnósticas físicamente improbables; no sustituye teclado real, joystick físico, lectura raster ni prueba de interacciónOS.

**Seguimiento corregido:** después de engine implementar `overlap()` rectangular, se recompiló `collision_parity.c` conASan/UBSan y pasó el mismo caso dx6/dy5 que fallaba. Regresiones independientes repetidas:3niveles/transitabilidadPASS y4planarPASS. La corrección cierra esta desviación concreta de geometría de colisión, no la equivalencia completa de juego.


## Independent art-bank audit — 18 December 2026

`python3 tests/fixtures/QA-data/check_art_banks.py` compiles a native C reader of the actual generated sprites.h, then compares every pixel against original SPF bytes and PACMAN.COL without importing the generator. All 132 banks, normal/frightened art and simultaneous food/score records pass: 10,394 records and 1,773,390 pixels. Original index zero alone determines transparency. All second words in two-word mask/plane rows are zero. Mutable roles 146/158/248 have isolated slots with no static-pixel alias. Entry146 projects Pascal SetCol(146,25,15,2) to RGB12(6,3,0).

This proves static conversion and semantic slot isolation for the tested header. It does not prove blitter shifts, clipping, background restoration, overlap ordering, copper timing or temporal palette transitions. Partial ghosts/wall gaps remain a renderer/runtime investigation; no visual or hardware PASS inferred.


## Independent sound / finish / title audit — 18 December 2026

`check_sound_finish.py` reads the generated headers directly. Its PCM oracle advances rational Paula sample times and PIT reload events independently, without the generator's per-PIT-tick loop or floating-point accumulated times. Death (11,060 samples) and beep (2,644) matched. It found a real RED in ghost audio: Pascal increments f by3 BEFORE Sound, so each sweep is303..603 etc; generator used300..600 etc. Same11,126 samples, first disagreement at sample73. Platform notified; correction and rerun pending. No listening/hardware PASS claimed; 1ms sweep schedule and selected beep cadence are explicit model assumptions.

Independent FIN RLE expansion produces48,000 bytes. HAM6 decoded with control1 blue /2 red /3 green:53,832 of64,000 pixels equal original native RGB12, squared-error total26,879, mean0.419984375. This is a measured adaptation, not image identity. Title SALIDA and GAMEO each compare64,000 RGB12 pixels exactly against their own original palettes and pass.


### Sound correction rerun

After platform changed the ghost sequence to i=1..101 and regenerated sound.h, `check_sound_finish.py` passes all three PCM arrays against the independent rational PIT oracle. Recorded RED→GREEN: the former300Hz first ghost tone is now303Hz as Pascal specifies. Listening/analogue reconstruction is still untested.

### Real-blitter oracle prepared, not executed

`tests/amiga_blitter_test.c` supplies dp_amiga_main for an autonomous emulator build. A CPU golden framebuffer reads sprite words/masks directly and compares real backend RAM through dp_ocs_get_pixel. Covers all16 shifts, models0/76/25, opaque/transparency, overlap, word-rounded background restore/save, and right clipping at x304..319. Structured report: checks/errors/firstXY/freeChip, after closing OCS. Host C99 -Wall -Wextra -Werror syntax check passes. Platform owns compilation/execution; no Amiga PASS until that run reports zero errors. Restore oracle explicitly models the documented whole-word rectangle API rather than claiming pixel-granular restore.


### Blitter real RED — reported by platform, OCS A500512

Autonomous oracle returned CHECKS521600 / ERRORS2073 / FIRST_XY721200 (y11,x304), CHIP_FREE257320. This is actual pixel-RAM evidence, not screenshot ambiguity. First failure is second row at the right-edge one-word path: skipping the source's second zero word preserves shifter carry between rows. Platform is correcting the edge path and will rerun the same oracle. No GREEN claimed yet.

### Autonomous input collector prepared

`tests/amiga_input_test.c` builds in keyboard-only mode or with DP_QA_RAW_JOYSTICKS. Keyboard collector polls both players until Escape and expects masks63/63; raw collector polls physical ports independently and expects31/31, while still servicing keyboard Escape. Reports INPUT0_OR, INPUT1_OR, POLL_FRAMES, MISSING after closing OCS. Both C99 strict host syntax checks pass; execution delegated to platform. Full OR masks prove those bits were observed, not isolation: additionally run one channel at a time and check the untouched channel stays0. No input hardware/emulator PASS until reported.

### OCS blitter repeat, 2026-12-18

RED to GREEN: original 521600 checks / 2073 mismatches (first x304 y11); corrected final-word clipping and isolated reporter OS calls now produce 521600 checks / 0 errors, first-XY sentinel 4294967295, CHIP free after close 257176. Actual cold boot in FS-UAE A500 OCS PAL 68000 512KB Chip, zero slow/fast, CPU/memory/blitter cycle exact, followed by normal AmigaDOS prompt. HUNK SHA256 c99fdf3d031ada8aff61de5d821a82e842d3f867cf5b7937175b184b520872df. Covers shifts, transparency, overlaps, word-rounded backgrounds and right clipping; excludes full game, latest-main performance and physical controllers.

## A500 en emulación, 18 de diciembre de 2026

El [informe de arranque](../BOOT-AUDIT.md) y su [inventario SHA-256](../evidence/BOOT-AUDIT.json) identifican tres discos distintos. El disco llamado `DoublePacman-native-boot.adf` contiene una prueba gráfica. Ninguno de esos discos es una entrega final.

| Ensayo | Resultado observado | Límite |
| --- | --- | --- |
| Disco anterior en OCS, 512 KiB | F2, Escape, 1.238 cuadros en 1.341 campos PAL, 46,16 FPS. Máximo de dos campos por cuadro. | No alcanza 50 FPS. |
| Mismo disco en ECS, 512 KiB | F3, jugador amarillo en movimiento y 50 puntos. Escape, 638 cuadros en 705 campos, 45,25 FPS. Máximo de tres campos por cuadro. | Falta verificar el segundo jugador por separado. |
| Salida | En ambos casos volvió a DOS con 416.856 bytes de Chip libres, igual que antes de arrancar. | Las pruebas fueron en FS-UAE, sin Fast ni Slow. |
| Teclado | En el diagnóstico se observaron máscaras 63/63 con la asignación del joystick virtual desactivada. | Las máscaras acumuladas por sí solas no prueban independencia de cada tecla. |
| Joystick | [Cuatro ensayos](../evidence/JOYSTICK-68000-QA.json) sobre 68000 con registros simulados, incluidos 36 vectores de dirección y disparo. | Queda el uso de dos mandos reales. |
| Ritmo | Pasaron las 14 pruebas sintéticas de `test_validate_pal_fps.py`. La evidencia histórica no alcanza para certificar actividad durante todos los cuadros. | Exigir una traza activa vinculada al SHA-256 y al perfil exacto según [FPS-AUDIT.md](../FPS-AUDIT.md). |

Los valores de ambos arranques provienen de `existing_adf_readonly_repeat` y `ecs_existing_adf_retry` en [PLATFORM-EVIDENCE.json](../evidence/PLATFORM-EVIDENCE.json). Las pruebas de Pocket se registran por separado en `amigaide/docs/DOUBLE-PACMAN-INTEGRATION.md`. Un proceso de diagnóstico que vuelve a Pocket no demuestra que el juego completo entre en memoria o vuelva correctamente.
