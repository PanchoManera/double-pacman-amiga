# Double Pacman para Amiga · PAL a 50 Hz

> Nota (integración del motor literal): este documento describe el motor viejo (`src/game.c`), que fue retirado. Los comandos y resultados de abajo son históricos y no valen para el binario actual. Ver `docs/PLATFORM.md` y `tests/host/run.sh`.

> Entrega actual (motor literal): `images/DoublePacman-final-1/DoublePacman.adf` (descargable en https://palnstudios.com/double-pacman). [PLAY-ADF.json](../evidence/PLAY-ADF.json) tiene sus hashes (ADF `af36f1b4…`, programa `04f2ede4…`, 224.200 bytes, 380.636 bytes de Chip). Arrancó desde DF0 y se jugó en WinUAE con A500 PAL, Kickstart 1.3, 512 KB de Chip sin Fast y ciclo exacto.


Juego original de Mauro Cifuentes. Esta copia privada de prueba incluye los 100 mapas jugables. La imagen autónoma arranca con una disquetera, sin disco rígido, bibliotecas de terceros ni ampliación de memoria. No incluye ROM, Workbench ni las preferencias o partidas guardadas del original de DOS.

## Cómo jugar

Poné `DoublePacman.adf` en DF0 y arrancá en PAL. Con F1 jugás solo, F2 inicia una partida cooperativa y F3 una competitiva. El amarillo se mueve con las flechas y el azul con W, A, S y D. F5 en la portada alterna teclado, teclado más joystick y dos joysticks. En el modo de dos joysticks se usa el puerto habitual del joystick para el amarillo y el del mouse para el azul. 1 y 2 sacrifican una vida del jugador correspondiente. Esc en partida vuelve a la portada tras el cierre de la ronda. Esc en la portada sale del programa.

Usá el disquete para probar con 512 KiB. Pocket Launcher utiliza un Amiga ampliado para cargar el lanzador y extraer el programa temporalmente en RAM. La variante de Pocket para esta prueba es privada y está en inglés.

## Identificación de la entrega

El archivo [PLAY-ADF.json](../evidence/PLAY-ADF.json) identifica los tres archivos del disquete, sus tamaños y hashes. El HUNK reserva 338.688 bytes de Chip RAM. En el ADF de juego no se define ninguna macro de ensayo. La imagen de 880 KiB usa DOS0, boot1x, un lanzador propio en C/Execute y la orden DoublePacman en la secuencia de inicio.

El mismo ADF de juego, protegido contra escritura, arrancó en frío en FS-UAE 3.2.35 con Kickstart 1.3. Se probaron F2 en OCS y F3 en ECS, teclas de ambos jugadores y Esc. En ambos casos se vio la partida y la captura de retorno al menú del juego coincidió con la portada inicial. El SHA-256 se mantuvo al cerrar ambos emuladores. La salida de audio del emulador estaba silenciada.

## Qué cambió

- Las posiciones de los personajes usan tablas de alineación de 11 por 9 píxeles. Las decisiones en cruces siguen leyendo el mapa de la partida. Cada fantasma conserva su demora y su contador de movimiento.
- El borrado del cuadro anterior omite la fruta ausente y a los jugadores ocultos. La fruta se pinta únicamente al componer el cuadro nuevo. Antes también se dibujaba durante el borrado.
- Al comer un punto se pone en negro su celda exacta en los cinco planos de pantalla y fondo. Se evita arrancar diez operaciones de blitter. La última palabra de cada línea tiene un camino acotado para no tocar la línea siguiente.
- El marcador dibuja los dígitos que cambian. Mantiene la alineación original, acarreo, reducción de la cantidad de dígitos y el rango de 32 bits. Los actores se dibujan después de guardar el marcador en el fondo.

## Cómo se midió

Los datos de [PAL-GAME-QA.json](../evidence/PAL-GAME-QA.json) corresponden a juegos instrumentados con los mismos motores de dibujo y lógica. Para registrar 3.000 cuadros sin agregar memoria, el ensayo usa el primer nivel y destina a la traza el espacio que la entrega utiliza para los 99 restantes. Se eligió una secuencia reproducible de direcciones que recorre el laberinto y mantiene viva la partida durante un minuto. Conserva las lecturas de puertos antes de aplicar esas direcciones. El recorrido no está incluido en el disco jugable.

El contador TOD de CIA-A y el haz vertical miden el comienzo y final de cada cuadro. Se valida también el comienzo del campo siguiente al último. Se comprueban 3.000 muestras seguidas en la línea 250, dos llamadas de 10 ms por cuadro, actividad de actores, pausas por sonido, vidas y estados no terminales. Las cargas y fundidos se dejan fuera. La captura se escribe en QA:ACTIVE.BIN después de restaurar AmigaOS. El validador rechaza pausas, juego terminado, movimientos incongruentes, tiempo pendiente, cuadros fuera de presupuesto y cambios de nivel. Los perfiles son PAL de 312 líneas, 68000 a velocidad real, ciclos exactos de CPU, memoria y blitter, 512 KiB Chip y cero Fast o Slow.

En los controles de lógica se usó como referencia el motor del port anterior. La simulación independiente de 68000 pasó 1.570.525 pasos en 100 mapas y tres modos sin cambios de estado y con 29,62 % menos ciclos medios en lógica. Esa cifra excluye el dibujo. Los resultados de FPS tienen el alcance de las partidas y configuraciones registradas. Quedan fuera del ensayo el hardware físico, los tiempos de todos los niveles, la paridad completa con la versión DOS, la escucha de audio y la comprobación visual exhaustiva de cada barrido.

## Mediciones por partida

| Modo | Chipset | Cuadros | Campos | FPS | Máximo en líneas | Fuera de plazo |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| F2 cooperativo | OCS | 3000 | 3000 | 50.00 | 250 | 0 |
| F2 cooperativo | ECS | 3000 | 3000 | 50.00 | 250 | 0 |
| F3 competitivo | OCS | 3000 | 3000 | 50.00 | 250 | 0 |
| F3 competitivo | ECS | 3000 | 3000 | 50.00 | 250 | 0 |
| F1 individual | OCS | 3000 | 3000 | 50.00 | 219 | 0 |
| F1 individual | ECS | 3000 | 3000 | 50.00 | 219 | 0 |


Cada fila corresponde a un minuto del nivel 1 en FS-UAE. Para cada modo coinciden los estados observados en OCS y ECS. Con las direcciones leídas de los registros, el motor previo del port reprodujo en cada partida las 18.000 posiciones de los seis personajes, los eventos, las vidas y los contadores finales. No se ejecutó el EXE de DOS en esta comparación.

En el HUNK de entrega se inyectaron los índices del 0 al 99 en dos direcciones de carga y se ejecutó su decodificador en un 68000 simulado. Los [100 niveles](../evidence/HUNK-LEVELS-50.json) coincidieron con los 62.700 bytes jugables de DOS. También se probaron [los puertos y el teclado](../evidence/JOYSTICK-PLAY-50.json) y [el borrado de celdas](../evidence/EMPTY-CELL-50.json) con los registros de hardware simulados. Estos controles no sustituyen la prueba en una Amiga física.

## Repetir las pruebas

Ejecutá desde el repo con GCC m68k-elf, Python con amitools y machine68k. El banco de emulación, fuera del repo, debe tener los perfiles a500-512-qa/a500.fs-uae y ecs-512.fs-uae con las ROM locales del usuario.

```sh
python3 -B -m unittest discover -s tests -p 'test*.py'
python3 -B tests/run_engine_tests.py
python3 -B tests/test_empty_cell_68000.py
clang -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc -Iassets tests/test_hud.c -o "$TEMP_QA/hud"
"$TEMP_QA/hud"
sh tools/build-boot.sh "$TEMP_QA"
sh tools/build-amiga.sh "$TEMP_QA" platform/main.c src/game.c
python3 -B tests/hunk_levels_68000.py --hunk "$TEMP_QA/DoublePacman" --elf "$TEMP_QA/DoublePacman.elf" --levels reference/original/src/PACMAN.LVL
python3 -B tests/boot_launcher_test.py "$TEMP_QA/Execute"
python3 -B tests/joystick_68000_test.py --hunk "$TEMP_QA/DoublePacman" --elf "$TEMP_QA/DoublePacman.elf"
```

Definí TEMP_QA como una carpeta propia para las pruebas pequeñas y BANCO como la carpeta del banco de emulación. El orden de modos de la línea de comando es 0 cooperativo, 1 competitivo, 2 individual. El runner imprime la ruta única de la prueba. Al terminar, definí MODO con la carpeta mode-0, mode-1 o mode-2 del ensayo.

```sh
python3 -B tests/run_pal_capture.py "$BANCO" 3000 012 OCS ECS
python3 -B tests/decode_capture.py "$MODO/OCS" "$MODO/ECS"
clang -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc tests/active_replay.c src/game.c -o "$TEMP_QA/replay"
"$TEMP_QA/replay" reference/original/src/PACMAN.LVL "$MODO/OCS/qa/ACTIVE.BIN"
"$TEMP_QA/replay" reference/original/src/PACMAN.LVL "$MODO/ECS/qa/ACTIVE.BIN"
```

Para generar la versión jugable definí IMAGEN como la ruta de un archivo .adf nuevo y usá los dos ejecutables compilados sin banderas de ensayo.

```sh
python3 -B tools/build-adf.py "$IMAGEN" --game "$TEMP_QA/DoublePacman" --launcher "$TEMP_QA/Execute"
python3 -B tests/check_boot_adf.py "$IMAGEN" --launcher-sha256 "$(shasum -a 256 "$TEMP_QA/Execute" | cut -d' ' -f1)" --program-sha256 "$(shasum -a 256 "$TEMP_QA/DoublePacman" | cut -d' ' -f1)"
```

El empaquetador incluye fechas del sistema de archivos. Dos ADF de fechas distintas pueden contener exactamente el mismo ejecutable con distinto hash de disco. La copia del original adjunto queda excluida de Git. El manifiesto reference/dpacman.sha256 permite verificar sus 118 archivos desde reference/.
