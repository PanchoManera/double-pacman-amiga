# Oráculo Pascal de Double Pacman

Ejecuta la lógica **original** de Turbo Pascal 7 (`reference/original/src/PACMAN.PAS`, `CICLO1.INC`, `MONSTER1.INC` y `PAC2.PAS`) compilada con Free Pascal `-Mtp`. Escribe la traza común definida en [`../TRACE-SPEC.md`](../TRACE-SPEC.md).

## Compilar y correr

```sh
tests/oracle/build_oracle.sh                 # -> tests/oracle/pascal/build/oracle
tests/oracle/build_oracle.sh --rangecheck    # -> .../build/oracle-rc (pac2 con -Cr)
tests/oracle/pascal/build/oracle tests/oracle/scenarios/l1_single_idle.scn -o /ruta/traza.txt
tests/oracle/run_scenarios.sh                # todos los escenarios contra scenarios/EXPECTED.sha256
```

Para compilar en otro lugar, usar `ORACLE_BUILD_DIR=<dir>`. El directorio `build/` está en `.gitignore`.

Opciones de `oracle <escenario>`:

| Opción | Efecto |
|---|---|
| `-o <archivo>` | Destino de la traza. Si se omite, usa la salida estándar. |
| `-d <dir>` | Directorio de datos con los nombres reales en mayúsculas (P9): `PACMAN.LVL`, `PACMAN.COL`, `PACMAN.INI`, `PACMAN.REC`, `PACMAN.DAT` y sus `.SPF`, `DPAC2.COL`, `GAMEO.COL`, `FIN.COL`, `SALIDA.VGA`, `GAMEO.VGA` y `FIN.VGA`. El valor por defecto es `reference/original/src`, fijado al compilar. |
| `--cs-hi <n>` | Byte residual que recibe `direccion` en `ciclo_Monstruos` (ver P8). El valor por defecto es 17. |
| `--seg-sprite <n>` | Segmento del primer bloque de píxeles de `ReadSprites`, que forma la fila 21 de `pantalla^` (ver «Memoria vecina»). El valor por defecto es `0x4989`. |

Requisitos: `/opt/homebrew/bin/fpc` 3.2.4 (`ppca64`), `python3` y Xcode CLT para enlazar. `build_oracle.sh` compila con `-n`, sin `fpc.cfg`. Así las unidades `crt` y `dos` de `stubs/` reemplazan a las de la RTL.

## Estructura

| Archivo | Función |
|---|---|
| `gen_patched.py` | Verifica el SHA-256 de los originales y aplica los parches P1–P8 por reemplazo exacto de bytes. Cada ancla debe aparecer una sola vez y ningún parche cambia la cantidad de líneas. Escribe `build/gen/{pacman_decls.inc,CICLO1.INC,monster1.inc,pac2.pas,patches.json}`. `pac2.pas` es una copia byte a byte. |
| `oracle.pas` | Programa principal. Incluye `pacman_decls.inc` (PACMAN.PAS sin su bloque principal), lee el escenario, prepara lo mismo que el bloque principal original antes de `players2`, aplica F1/F2/F3 y llama a `players2`. |
| `stubs/crt.pas` | `Sound`/`NoSound` emiten `E sound`/`E nosound`. `GotoXY` y `Write` sobre `Output`, mediante un driver de texto propio, emiten `E text x y cadena`. `KeyPressed` emite `E keypressed` y devuelve verdadero. `TextMode` emite `E textmode n` y lleva el cursor a (1,1). |
| `stubs/dos.pas` | `GetTime` avanza una centésima cada 4 llamadas, para que termine la calibración `getAverageTicks` del bloque principal. `GetDate` devuelve un valor fijo. `Get/SetIntVec` no hacen nada. `Port[]` es un objeto con propiedad por defecto: decodifica las escrituras al DAC VGA (`$3C8` índice, `$3C9` R, G, B con autoincremento) y emite `E setcol i r g b` por terna. Ignora el PIC (`$21`). |
| `stubs/fsprite3.pas` | Interfaz inferida (ver abajo). `Show` emite `E show <OS>` con `OnScreen[0..OS-1]`. Exporta `Random`/`Randomize` TP7, que emiten `E random` y `E randomize`. |
| `stubs/multitec.pas` | Expone `Presionada[0..127]` y la escribe el driver. |
| `stubs/otrace.pas` | Salida de la traza y ganchos. Todo identificador lleva prefijo `otr_`. Registra un `ExitProc` que, si el original termina con un error de ejecución (100 o 200), escribe `END runerror <n>` y sale con código 0. |
| `make_route_scenario.py` | Genera escenarios de prueba con un bot en lazo cerrado sobre el oráculo. |

## Parches al código original (todos mecánicos, en `gen_patched.py`)

Ningún parche modifica variables del juego ni el orden de sus operaciones. Sólo agregan llamadas a la traza, salvo estos casos: P2 y P6 sustituyen código sin estado de juego, P8 modela memoria de pila y P9 corrige mayúsculas en nombres de archivo.

| Id | Archivo | Cambio | Justificación |
|---|---|---|---|
| P1 | PACMAN.PAS | Agrega `,otrace` al final de `USES`. | Hace visibles los ganchos. Todo lo que exporta `otrace` empieza con `otr_`, así que no puede ocultar ningún identificador del original. Por la misma razón, la resolución de `random` y `randomize` sigue siendo la de FSPRITE3. |
| P2 | PACMAN.PAS `wait_ms` | `otr_wait(ms); exit;` al comienzo. | El original hace una espera activa calibrada con `GetTime` y sólo usa variables locales (`c2`, `i`, `ticks`, `dummy`). Se reemplaza por el evento `E wait <ms>`. Cubre `wait_ms`, `wait_a_little_bit` y `WaitRetrace`. |
| P3 | PACMAN.PAS `sonido_fantasma` | `otr_block_begin` al comienzo y `otr_block_end` después del `nosound` final. | Es la regla de TRACE-SPEC: suprime los `sound`, `wait` y el `nosound` internos, y emite `E block sonido_fantasma <pasos>`. |
| P4 | PACMAN.PAS `me_cagastes` | Lo mismo que P3. | `E block me_cagastes <pasos>`. |
| P5 | PACMAN.PAS `muestra_vidas` | `otr_muestra_vidas;` al comienzo. | Emite `E muestra_vidas`. |
| P6a–g | PACMAN.PAS | El bloque principal `begin; ticks := … end.` pasa a ser `procedure otr_programa; begin; … end;` (a, b). `getmem(Pantalla,…)` pasa a `otr_pantalla_hook_call`, que apunta `Pantalla` al arena (c, ver «Memoria vecina»). `paramstr(1)` pasa a `otr_param1` (d, e). `readln (nivini)` pasa a `nivini := otr_nivini` (f). `freemem(Pantalla,…)` se omite porque `Pantalla` no viene del heap (g). | Con `menu 1` el oráculo ejecuta el bloque principal original: presentación, menú, partidas encadenadas y salida. En el escenario clásico, `oracle.pas` repite sólo las asignaciones de estado previas a `players2` (`get_delay_params`, arena, `cheat_mode`, `conta_sonido`, `sonido_pastilla`, `c_principal`, `conta_intercambio`, `W_pantalla`, `salida`) y las de F1/F2/F3 (`competitive`, `vidas`, `vidas2`, `nivel`), y llama a `players2`. La calibración `getAverageTicks` corre, pero su resultado sólo alimenta a `wait_ms`, que está enganchado (P2). |
| P7 | CICLO1.INC `main_loop2` | `otr_iter_begin;` antes de `WaitRetrace` y `otr_iter_end;` antes del `until`. | En `iter_begin` se aplican las teclas de la iteración y se toma una instantánea del laberinto. En `iter_end` se escriben `I`, `O` y `M`, y se decide `END`. Ambos ganchos sólo leen el estado del juego, salvo `Presionada[]`, que es la entrada. |
| P9 | PACMAN.PAS | `'pacman.ini'`, `'pacman.rec'`, `'fin.col'`, `'fin.vga'`, `'gameo.col'`, `'gameo.vga'`, `'dpac2.col'` (2 veces) y `'salida.vga'` (2 veces) pasan a mayúsculas. | Son los nombres reales de los archivos. DOS no distingue mayúsculas; un volumen que sí las distingue, o un CI en Linux, daría error de E/S. El `'pacman.rec'` comentado de `Update_records` no se toca. |
| P10 | PACMAN.PAS `load_screen` | `otr_event('load_screen ' + nombre)` al comienzo. | Emite `E load_screen <ARCHIVO>`. |
| P11, P12 | PACMAN.PAS, menú | `otr_menu_begin` antes del `WaitRetrace` del menú y `otr_menu_end` antes de `until presionada[1]`. | Lo mismo que P7 para el menú: se aplican las teclas y se escriben `N` y `O`. |
| P13 | PACMAN.PAS `players2` | `otr_epilogo` después del `until` externo. | Desde ahí `players2` ya no lee `presionada[]`. El driver aplica las `epikeys` de esa partida. |
| P8 | MONSTER1.INC `ciclo_Monstruos` | `direccion := otr_tp_stack_byte;` al comienzo. | `direccion` es una variable local **sin inicializar**. `normal`, `cagado` y `ojitos` no la asignan en pasillos rectos (`a b ¬d ¬i`, `¬a ¬b d i`) ni sin salidas. El desensamblado de `reference/dpacman/PACMAN.EXE` muestra que `direccion` está en `[bp-1]`. La llamada lejana de verificación de pila `$S+` de TP7 (`call 06E6:0530`), ejecutada justo después de `mov bp,sp`, deja en `[bp-2..bp-1]` el CS de retorno. Ese CS es el segmento de código del programa principal, con desplazamiento 0 en la imagen. Por eso `direccion` empieza siempre con el **byte alto del segmento de carga**. Nada vuelve a escribir esa posición antes de llamar a `normal`, `cagado` u `ojitos`. Con FPC, la variable contendría basura distinta. |

### Sobre P8 y `--cs-hi`

Sólo cuentan los valores 1, 2, 3 y 4, porque la rutina compara `direccion = 1..4`. Cualquier otro valor equivale a "no cambiar la dirección en pasillos". El valor por defecto, 17, representa una carga en un segmento ≥ 0x1000. Eso ocurre en DOSBox con `LOADFIX`, que la página oficial exige (`dpacman.bat`: `-c loadfix`). Si el programa queda cargado más abajo y el byte alto es 1..4, el fantasma toma esa dirección en cada pasillo cuando está libre. El readme original lo describe con EMM386: "monsters will move in a strange manner". Ejemplo: `l1_single_idle` con `--cs-hi 0`, `5` o `200` produce una traza idéntica a la del valor por defecto. Con `1`, `2`, `3` o `4` produce trazas distintas, y el pacman inmóvil conserva sus 5 vidas.

Riesgo no modelado: si una interrupción de hardware llega exactamente entre el `retf` del chequeo de pila y el `sub sp,8`, escribe FLAGS en `[bp-2..bp-1]`. Es una ventana de una instrucción.

### Memoria vecina de `pantalla^` (filas 0 y 21)

Con `$R-`, el original lee fuera de `pantalla^`. Por ejemplo, en el nivel 88 un fantasma termina en la fila 20 (`px=275`, `py=180`) y `no_abajo` lee la fila 21. Lo detectó `fuzz.py` con `oracle-rc`. En FPC, esa lectura caería sobre basura del heap de FPC. Por eso `oracle.pas` ya no hace `getmem(Pantalla, …)`: apunta `Pantalla` dentro de un arreglo estático (`arena_init`) que reproduce el heap de TP7 de `PACMAN.EXE`. Ese heap tiene granularidad de 8 bytes y punteros normalizados:

- `HeapOrg = L + 17E2h`, donde `L` es el segmento de carga (SS `0BE2h` + 48 KB de pila).
- Dos bloques de `0FF00h` de la inicialización de FSPRITE3 (`501:151A`). Sus últimos 1280 bytes nunca se escriben y valen 0, así que la fila 0 queda en cero.
- `pantalla^` ocupa 580 bytes más 4 de relleno en cero.
- `ReadSprites` agrega, por cada línea de `PACMAN.DAT`, `GetMem(6)` con `[ancho, alto, ofs, seg]` y 2 bytes de relleno, y después `GetMem(ancho*alto)` con los píxeles del `.SPF`.

Resultado: la fila 21 es `00 00 00 00 0F 0D 00 00 seg_lo seg_hi 00 …` y la fila 22 vale cero. `--seg-sprite` fija `seg = L + 37E7h`. El valor por defecto es `4989h`, que corresponde a `L = 11A2h` con LOADFIX. Sólo `seg_lo` puede caer en `' '`, `','`, `'.'` o `'n'` y volver transitable la celda (21,8). El motor C reproduce lo mismo (`orig_memoria_vecina`, `--seg-sprite`). La RAM no escrita vale 0 porque DOSBox arranca con la memoria en cero.

## Ajustes de compilación (no son cambios de fuente)

- `{$PACKRECORDS 1}` en `oracle.pas`: TP7 nunca rellena registros. `registro` mide 627 bytes, igual que cada registro de PACMAN.LVL, y `rec1` mide 15. FPC alinearía `registro` a 628. `oracle.pas` verifica en tiempo de ejecución `SizeOf(registro)=627` y `SizeOf(tipo_pacman)=6`.
- La línea `{$F- $a+ $b- $g+ $i- $r- $s+ $x+}` no usa comas. FPC sólo aplica `$F-`, y TP7 hacía lo mismo. El EXE original no contiene llamadas de verificación de rango, pero sí la verificación de pila `$S+` por defecto. Tampoco contiene instrucciones 286 (`push imm`/`enter`), lo que indica `$G-` por defecto aunque la línea pida `$g+`. Por eso el oráculo compila con los valores por defecto equivalentes: rango y desbordamiento apagados, evaluación booleana corta y `$I+`.
- `-Mtp`: `Integer` es de 16 bits. Las expresiones `word ± constante` se evalúan con ancho mayor tanto en TP7 (longint) como en FPC, y se truncan al asignar.

## FSPRITE3 (sólo existe como TPU)

Interfaz inferida del uso y de la tabla de identificadores de `FSPRITE3.TPU`:

- `OnScreen_Part_Type` es empaquetado: `num: word` en 0, `on: boolean` en 2, `x: integer` en 3 e `y: integer` en 5, con 7 bytes en total. En el EXE se confirma así: `onscreen[0]` está en `DS:3022`, `on` en `3024` y `x`/`y` en `3025`/`3027`.
- Se declaran `OS`, `OnScreen[0..7]`, `Back`/`Mid: ^GraphicScreen`, `Act: GraphicScreen` (`array[0..199,0..319] of byte`), `SetGraph`, `ReadSprites`, `Compile` y `Show`.
- En el EXE, `Show` (`0501:1106`) y sus subrutinas sólo **leen** `OnScreen[]` con bases `3022`, `3024`, `3025` y `3027`. No hay ninguna escritura indexada sobre el arreglo y tampoco llaman a `Random`. El stub tampoco modifica nada.

## Aleatoriedad

`Random(Range: word): word` y `Randomize` están en `stubs/fsprite3.pas`. Ocultan a `System.Random` en `pac2`, que sólo usa `Fsprite3`, y en el programa, donde `FSPRITE3` es la última unidad del `uses` que los declara. `dos` no los exporta. El algoritmo es el de TP7: `RandSeed := RandSeed*134775813+1` (32 bits) y `(RandSeed sin signo * Range) shr 32`. Cada llamada a `Randomize` toma el siguiente valor de `seeds` y, cuando se acaban, repite el último. Sin `seeds`, usa 0.

## Decisiones de interpretación de TRACE-SPEC

- **Inicio de la traza**: escenario clásico, la llamada a `players2`. Antes del primer `I` aparecen los eventos de `cargar_nivel`, `Dibuja_laberinto` (562 `E show 2 …`), `muestra_vidas`, `Level n`, `inicializa_variables2`, `scoreme`, `fadein` (256 `E setcol` y un `E wait` por paso), `wait_ms(700)`, `sound 100`, `wait 3` y `nosound`. Con `menu 1`, el bloque principal desde `get_delay_params`.
- **Iteraciones**: numeradas desde 1, globalmente a través de niveles, partidas y menú. Una línea `keys i` se aplica una vez, al empezar la iteración `i`. Si hay varias líneas con el mismo `i`, gana la última. Las teclas quedan aplicadas también para el código que corre entre iteraciones, salvo que una `epikeys` las cambie en el epílogo.
- **`KeyPressed`**: sólo lo llama `muestra_final` (`repeat until keypressed`). Esa espera no cambia ningún estado, así que el oráculo devuelve verdadero en la primera llamada y la traza marca el punto con `E keypressed`. En DOS la espera termina con la siguiente tecla que deja un carácter en el buffer del BIOS (la ISR de MULTITEC lo vacía y encadena al BIOS).
- **`muestra_vidas`**: emite `E muestra_vidas` y **además** las dos escrituras `E text 5 1 <vidas>` y `E text 25 1 <vidas2>`, porque son escrituras de HUD. La regla de bloque de TRACE-SPEC se limita a `sonido_fantasma` y `me_cagastes`.
- **`E text`**: hay un evento por sentencia `Write` (FPC vacía `Output` al final de cada `Write`). `x` e `y` indican dónde empieza el texto. El cursor avanza tras escribir. La cadena incluye los espacios finales, por ejemplo `E text 2 25 Level `.
- **`M`**: compara contra la instantánea tomada al inicio de la iteración. Al cargar un nivel no se emite el laberinto entero, porque esa carga no ocurre dentro de una iteración. Se escriben los 28 caracteres `fila[1..28]` como **bytes CP437 crudos**, sin recodificar.
- **`END`**: ver TRACE-SPEC v2. El escenario clásico deja correr `players2` hasta que vuelve, con el epílogo completo: `gameover` si `vidas=0` y `vidas2=0`, si no `until` (Esc o `nivel=101`). `menu 1` termina con `salida`. El tope `iterations` se revisa al empezar cada iteración. Los errores de ejecución del original terminan en `runerror <n>`. En el EXE, TP7 llama a `IOCheck` (`06E6:04F4`) después de cada operación de E/S, así que `$I+` está activo.
- Dentro de un bloque, `pasos` cuenta las llamadas a `wait_ms` hechas por `wait_a_little_bit`: 505 en `sonido_fantasma` y 502 en `me_cagastes`, lo mismo que DOS-ORACLE.md.

## Verificación hecha

- Los 13 escenarios de `../scenarios/` (8 clásicos y 5 `menu_*`) producen trazas idénticas con `oracle` y con `oracle-rc`, donde `pac2` compila con `-Cr`. Por lo tanto, ningún índice del laberinto sale de rango: lo que hubiera en memoria fuera del arreglo difiere entre TP7 y FPC.
- La cobertura incluye: puntos, pastillas, comer fantasmas, frutas, muertes por fantasma, sacrificio con `1`/`2`, inmunidad, modos cooperativo y competitivo, paso del nivel 9 al 10 con vida extra, game over, Esc y nivel 100.

- Paridad con el motor C (`src/orig`): `../run_diff.sh` corre los escenarios fijos, incluidos 5 `menu_*`, más 400 casos de `../fuzz.py`. Son 300 clásicos, uno por cada combinación de nivel y modo, y 100 de programa completo. `fuzz.py` genera partidas aleatorias reproducibles: un bot en C juega sobre el motor y produce el `.scn`, con teclas de ambos jugadores, diagonales, `1`/`2`, Esc, semillas, `--cs-hi` y `--seg-sprite` variables. Después compara las dos trazas byte a byte. Con `--rangecheck` usa `oracle-rc`: los únicos accesos fuera de rango encontrados son los del nivel 88 descriptos arriba.

## Limitaciones

- **No es el EXE.** El oráculo reproduce la semántica del fuente, más P8 para el único local sin inicializar que influye en la lógica. Revisé `ciclo_PACMAN` y `en_foco`/`posXY`, que siempre asignan. Los globales se inicializan en cero en TP y en FPC. No hubo comparación ejecutada contra PACMAN.EXE en DOSBox.
- En el escenario clásico, el estado inicial es el de la **primera partida tras arrancar el programa**: los globales que `players2` no reinicia valen 0. Son `c_principal`, `conta2`, `conta3`, `contam1..4`, `contador`, `contam`, `s`, `cuanto`, `conta_morfar` y `competitive`. `conta_morfados` sí se reinicia (PACMAN.PAS:676), y `conta_puntaje` también, en `inicializa_variables2`. Los escenarios `menu 1` cubren la herencia entre partidas.
- No hay tiempo real: `E wait` registra los milisegundos pedidos. Si `Show` de FSPRITE3 espera el retrazo vertical internamente, eso tampoco aparece.
- Las teclas sólo cambian al empezar una iteración o en el epílogo (`epikeys`). En DOS cambian en cualquier momento.
- La memoria fuera de las filas 1..21 de `pantalla^` no se modela. La fila 0 da la vuelta en 16 bits hasta 64 KB después y las filas ≥ 22 son píxeles de sprites. Ningún actor llega ahí. El motor C cuenta cualquier acceso en `G.fuera_modelo`, y `trace_c` sale con código 3 si ocurre.
- El valor de `--cs-hi` en DOS real depende del entorno. 17 sólo representa la clase de valores ajenos a 1..4.
- `make_route_scenario.py` vuelve a simular toda la partida en cada decisión, con costo cuadrático. Los escenarios largos tardan minutos.
