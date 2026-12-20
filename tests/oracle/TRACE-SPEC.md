# Traza común: oráculo Pascal y motor C — versión 2

Las dos implementaciones escriben la misma traza de texto, una línea por evento, para comparar sin interpretación (`diff` exacto).

Cambios respecto de la versión 1:

- La línea `I` agrega `conta_puntaje`, `conta_intercambio` y `competitive` al final.
- `E show` incluye `os` y el estado de `onscreen[0..os-1]`.
- Se traza la paleta: `E setcol`, decodificado de lo que `setCOL` escribe en los puertos `$3C8/$3C9`, con los fades incluidos.
- El epílogo de `players2` después de game over y de Esc ya no se corta: se traza completo (`Fade_to_black2`, apagado de `onscreen`, `gameo.vga`, `wait_ms(2500)`, fades, `salida.vga`).
- Escenarios `menu 1`: el programa completo con el menú y partidas encadenadas que heredan el estado.
- Opciones `param cheat|test` y `nivini`; `level` acepta 0..255.
- Nuevos eventos `E load_screen`, `E keypressed` y `E textmode`. Líneas `N` (iteración de menú). Finales `END salida` y `END runerror <n>`.
- El tope de `iterations` se revisa al **empezar** una iteración, no al terminarla.

## Entrada del escenario

Un archivo de texto plano. `#` comienza un comentario.

```
level <0..255>              # escenario clásico: nivel inicial (como nivini)
mode <single|cooperative|competitive>   # escenario clásico: F1, F2 o F3
menu 1                      # escenario de programa completo (ignora level/mode)
param <none|cheat|test>     # paramstr(1) del original (por defecto none)
nivini <0..255>             # con 'menu 1' y 'param test': lo que lee readln (nivini)
iterations <N>              # tope de iteraciones (por defecto 1000)
seeds <s0> <s1> ...         # valor que toma RandSeed en cada Randomize, en orden; si se agotan, se repite el último
keys <i> <scancode>* ...    # desde la iteración i quedan presionadas exactamente esas teclas
epikeys <n> <scancode>*     # teclas presionadas desde el epílogo de la partida n (1, 2, ...)
```

Scancodes PC del original:

- Jugador 1: arriba 72, abajo 80, izquierda 75, derecha 77.
- Jugador 2: W 17, S 31, A 30, D 32.
- `1` = 2 y `2` = 3 (sacrificar vida).
- Esc = 1. Menú: F1 = 59, F2 = 60, F3 = 61.

### Iteraciones y teclas

Una **iteración** es una vuelta del `repeat` de `main_loop2` o una vuelta del `repeat` del menú del bloque principal. Se numeran desde 1, de forma global a través de niveles, partidas y menú.

Al comenzar cada iteración, antes de su `WaitRetrace`:

1. Si ya se ejecutaron `iterations` iteraciones, la traza termina con `END iterations`. Todo lo que el original ejecuta entre dos iteraciones (subir de nivel, epílogos, fades) se traza antes del `END`.
2. Se aplica cada línea `keys i` con `i` igual o menor que el número de la iteración que todavía no se aplicó, en orden. Cada línea reemplaza todo `presionada[]`. Entre líneas, `presionada[]` queda como está.

`epikeys n` reemplaza `presionada[]` en el epílogo de la partida número `n`: después del `until` externo de `players2` (PACMAN.PAS:755). Desde ahí `players2` ya no lee `presionada[]`, así que da lo mismo que el jugador cambie las teclas en cualquier momento del epílogo. Sirve para soltar Esc o las teclas F antes de volver al menú, o para dejarlas apretadas. Las teclas no cambian en ningún otro momento: en DOS la ISR de MULTITEC puede cambiarlas en cualquier instante, incluso durante `sonido_fantasma` o entre `ciclo_PACMAN` y `ciclo_PACMAN2`. Es un límite del modelo.

### Escenario clásico (sin `menu 1`)

Corre `players2` como si se hubiera pulsado F1, F2 o F3 en el menú de un programa recién arrancado. Las globales empiezan en cero, con `nivel := level` y las vidas del modo. Si `param cheat`, entonces `cheat_mode := true`. Sigue hasta que `players2` vuelve, epílogo incluido.

### Escenario de programa completo (`menu 1`)

Corre el bloque principal original desde `get_delay_params`, con el menú, sin la calibración de tiempos y sin las esperas. Incluye:

- La presentación: `salida.vga` y `fadein(presen_col)`.
- Cada iteración del menú (`WaitRetrace`, `inc(conta_intercambio)`, F1/F2/F3 en ese orden y `until presionada[1]`).
- Cada `players2` con el estado que hereda de la partida anterior.
- La salida: `Fade_to_black`, `textmode(3)` y `writeln('Ahhh!!! DOS Again!...')`.

Con `param test`, `write('Nivel inicial:')` se traza y `readln(nivini)` toma `nivini`.

## Aleatoriedad

`Random` debe ser el de Turbo Pascal 7: `RandSeed := RandSeed * 134775813 + 1` (32 bits) y resultado `(RandSeed_nuevo_sin_signo * rango) shr 32`. Ver docs/RNG-ORACLE.md. `Randomize` asigna `RandSeed` desde `seeds`. En DOS ese valor es `CX:DX` de `GetTime`: `(hora shl 24) or (min shl 16) or (seg shl 8) or centésimas`, entre 0 y `$173B3B63`. `fuzz.py` genera sólo semillas de esa forma y crecientes.

## Líneas de traza

Al final de cada iteración de `main_loop2`, justo antes de evaluar el `until`:

```
I <iter> <campo>=<valor> ...
```

Al final de cada iteración del menú, justo antes de su `until presionada[1]`, va la misma lista de campos con `N` en lugar de `I`. `<iter>` es el contador global en ese momento: si en esa iteración del menú se jugó una partida, ya incluye sus iteraciones.

Los campos van en este orden exacto. Los enteros van en decimal con signo según su tipo Pascal: byte 0..255, shortint −128..127, word 0..65535 y longint con signo. Los booleanos van como 0 o 1.

```
nivel c_principal conta2 conta3 contam1 contam2 contam3 contam4
velp velp2 velm velm2 velm3 velm4 guarda_velm
avanzap avanzap2 avanzam avanzam2 avanzam3 avanzam4
vidas vidas2 puntaje puntaje2
p1.px p1.py p1.dx p1.dy p2.px p2.py p2.dx p2.dy
m.px m.py m.dx m.dy m2.px m2.py m2.dx m2.dy m3.px m3.py m3.dx m3.dy m4.px m4.py m4.dx m4.dy
posm posm2 posm3 posm4 st st2 st3 st4 posicion posicion2
conta_morfar cuanto conta_morfados ultimo
perdi_vida perdi_vida2 cm1 cm2 conta_inmunidad_1 conta_inmunidad_2 s
conta_mientras_fruta conta_fruta aparece_fruta fruta_on
cantidad contam contador divimons divisor
sonido_pastilla conta_sonido contasalida dificultad randseed
conta_puntaje conta_intercambio competitive
```

`randseed` y `conta_intercambio` se escriben como longint con signo.

A continuación, en la misma iteración:

```
O <k> <on> <num> <x> <y>       # para k = 0..7 (onscreen[k]), siempre las 8 (también tras N)
M <fila> <cadena de 28>        # sólo tras I: filas del laberinto que cambiaron en esta iteración
```

Los eventos se escriben en el orden en que ocurren, intercalados con las líneas anteriores:

```
E sound <hz>
E nosound
E wait <ms>          # cada wait_ms / wait_a_little_bit / WaitRetrace (también el de cada iteración y el de cada paso de fade)
E show <os> <on>,<num>,<x>,<y> ...   # cada llamada a show, con onscreen[0..os-1]
E setcol <i> <r> <g> <b>             # cada terna escrita en el DAC (setCOL: setzeros, fades, 248, 158, 146)
E randomize
E random <rango> <resultado>
E muestra_vidas
E text <x> <y> <cadena>  # escrituras de texto (gotoxy/write; también 'Nivel inicial:' y el mensaje final)
E load_screen <ARCHIVO>  # load_screen: SALIDA.VGA, GAMEO.VGA o FIN.VGA (va directo a la pantalla visible)
E keypressed             # el 'repeat until keypressed' de muestra_final: la plataforma espera una tecla
E textmode <modo>        # textmode(3) al salir del programa
```

Regla obligatoria para que la traza no crezca de más: dentro de `sonido_fantasma` y `me_cagastes` no se emiten sus `sound` ni sus `wait` internos. En su lugar va una sola línea al terminar, `E block sonido_fantasma <pasos>` o `E block me_cagastes <pasos>`, donde `pasos` es la cantidad de `wait_a_little_bit` ejecutados. Su `nosound` final tampoco se emite.

`Fade_to_black` (menú y game over) y `Fade_to_black2` producen los mismos `setcol` y `wait`. La variable `vol` de `Fade_to_black` no tiene efecto.

## Fin de la traza

La traza termina con `END <motivo>`:

| Motivo | Cuándo |
|---|---|
| `gameover` | Escenario clásico: `players2` volvió con `vidas = 0` y `vidas2 = 0`, después del epílogo. |
| `until` | Escenario clásico: `players2` volvió por Esc o por `nivel = 101`, después del epílogo. |
| `salida` | `menu 1`: el programa terminó (Esc en el menú), después de `textmode` y del mensaje final. |
| `iterations` | Se alcanzó el tope de iteraciones (ver arriba). |
| `runerror <n>` | El original terminó con "Runtime error n". 200: división por cero en `c_principal mod velp` (nivel 0, cuyo registro tiene `velp = 0`, en la primera iteración y sin línea `I`). 100: lectura de `PACMAN.LVL` más allá del registro 100 (nivel inicial 101..255). |
