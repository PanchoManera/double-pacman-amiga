# Tiempos medidos en un video del original

Referencia elegida por el usuario: https://www.youtube.com/watch?v=V-B99V8uqqM ("Double Pacman by Breadbin Games (2 player cooperative mode)", 30:38, 30 fps). Es una partida cooperativa del ejecutable original de PC. Las mediciones se hicieron el 18 de diciembre de 2026 sobre tramos descargados a 480×360 (velocidad) y 192×144 (brillo). Los videos y scripts quedaron fuera del repo.

## Ritmo de la lógica

- Seguimiento del pacman azul en 11 pasillos horizontales rectos de 40 cuadros o más (niveles 2, 4 y alrededor de 10 y 20; `velp`=1, `ret_fino_p`=14). Sin un valor atípico de 62,9, la media da **68,7 px/s**, con rango 67,5–69,2.
- Con cadencia de 13/14, eso equivale a **74,0 iteraciones/s, 13,51 ms por iteración**. El port usa `DP_STEP_HALF_MS=27` (13,5 ms).
- En niveles con `velp`=2 y fino 14 se midieron unos 31,5 px/s. Coincide con 6 avances cada 14 iteraciones: 74 × 6/14 = 31,7.

## Transición entre niveles

Brillo medio del área de juego, medido en 45 transiciones:

| Tramo | Mediana | Rango típico |
|---|---:|---|
| Negro total entre el fundido de salida y el de entrada | 1,23 s | 1,13–1,30 s |

Para la duración de cada paso de fundido se tomó el cuadro previo, se pasó a 6 bits y se simuló el fundido aditivo del original (±1 por canal por paso, PACMAN.PAS:452-578). Después se ajustó la duración del paso a la curva de brillo medida, en 20 transiciones:

| Fundido | ms por paso (mediana) | Rango intercuartil |
|---|---:|---|
| `Fade_to_black2` (salida) | 17,25 | 16,2–17,5 |
| `fadein` (entrada) | 19,4 | 18,9–19,8 |

Con esos ajustes, entre el último paso del fundido de salida y el primero del de entrada hay **0,70 s** de negro real (mediana; rango intercuartil 0,68–0,76). Ese tiempo corresponde a la carga y el dibujo del nivel siguiente en esa PC, y el port debe esperarlo en negro.

Cada paso suma el `WaitRetrace` (10 ms) más la reprogramación de los 256 colores. La cantidad de pasos es el canal máximo de la paleta más uno, porque el bucle repite hasta que no cambia nada y espera también en la última vuelta.

## Espera y clic al empezar cada nivel

En el audio capturado, el parlante tiene un nivel de continua que salta al ejecutarse `sound(100)`. Ese salto marca el inicio de `main_loop2`. Midiendo en 19 transiciones desde el inicio ajustado del `fadein`:

- Del inicio del fundido al clic pasan 1,93 s (mediana).
- Descontando 64 pasos de fundido, `wait_ms(700)` dura **0,71 s** (rango 0,60–0,79). Es decir, en esta máquina los milisegundos de `wait_ms` son reales.

## Sonidos bloqueantes

A partir de la frecuencia dominante cada 5 ms:

- `sonido_fantasma` (505 pasos): **0,53 s** en 85 casos, muy estable. Da 1,05 ms por paso.
- `me_cagastes` (502 pasos): **0,525 s** en 11 casos. Da 1,05 ms por paso.

Cada paso es `wait_ms(1)` más la llamada a `sound`.

## Coherencia

Con `wait_ms` real, la iteración de 13,5 ms se reparte en 10 ms de `WaitRetrace` y unos 3,5 ms de lógica y dibujo. Las cuatro mediciones independientes (velocidad, espera de 700 ms, fundidos y barridos) son compatibles entre sí.

## Limitaciones

Todo sale de una sola máquina y de un video comprimido a 30 fps: cada evento tiene ±33 ms de error, que se reduce al promediar muchos eventos. El audio de YouTube está remuestreado y el análisis espectral usa ventanas de 20 ms.
