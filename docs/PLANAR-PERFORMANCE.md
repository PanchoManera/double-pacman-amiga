# Tiempo de dibujo en el A500 PAL

Prueba aislada de las rutinas gráficas en FS-UAE 3.2.35. No se enlazaron el juego, sus gráficos, niveles ni sonido. El tiempo de dibujo no predice por sí solo la cadencia de una partida.

## Qué se midió

Se arrancó desde cero cada ADF de diagnóstico en dos perfiles, A500 OCS y A500+ ECS. Ambos con Kickstart 1.3, 68000 a velocidad real, CPU, memoria y blitter en modo de ciclos exactos, 512 KiB de Chip RAM, sin Fast ni Slow. Cada par utilizó el mismo binario y la misma imagen en ambos perfiles. Los datos se escribieron en una carpeta QA vacía después de cerrar la pantalla de prueba.

Cada carga se repitió 128 veces. Se midió desde la línea 250 o 251 hasta el final del último dibujo, incluidas las esperas del blitter. Se registraron las dos líneas y el incremento del contador vertical. Las medias usan la convención de 312 líneas por campo y 20 ms por campo. El inicio varía hasta una línea, así que los milisegundos son aproximados. El verificador rechaza finales ambiguos cerca del cambio de campo.

- **Normal**. Restaurar y dibujar siete rectángulos de 15 × 13 con máscara en cinco planos. Los desplazamientos recorren las 16 alineaciones posibles.
- **Con marcador**. La misma carga, dos bloques opacos de 8 × 8 y una copia de ida y vuelta del fondo. Después de cronometrar se altera una fila y se vuelve a restaurar para comprobar el contenido guardado.
- **Borde derecho**. El séptimo bloque aparece en las posiciones 304 a 319 con recorte de la última palabra.

La verificación recorre una fila cambiante de cada bloque y contrasta los píxeles visibles con una referencia calculada por CPU. Son 41.528 comparaciones por arranque. No mide toda la pantalla ni detecta desgarros.

## Cambios de la segunda variante

Se fijan una sola vez las máscaras, controles y saltos de línea comunes a los cinco planos. Se seleccionan origen y destino antes del bucle. Las escrituras de punteros y algunos registros consecutivos utilizan MOVE.L en 68000. Se conservan las esperas de terminación y se descarta la primera lectura de DMACONR por compatibilidad con Agnus antiguos, como recomienda el [Amiga Hardware Reference Manual, capítulo 6](https://www.amigascene.nl/AmigaDevDocs/Hardware_Manual/Hardware_Manual_guide/node0123.html). Las copias vacías se descartan y los rectángulos se acotan antes de sumar sus dimensiones. La ruta de recorte por CPU se mantiene.

## Evidencia

Los valores siguientes corresponden a la segunda comparación, en la que se arrancó primero la candidata y después el control. El archivo PLANAR-PERFORMANCE.json contiene las medidas, los percentiles y los SHA-256 de imagen, programa, configuración y datos brutos. Los ADF de diagnóstico no son disquetes de distribución.

| Perfil | Prueba | Media previa | Media nueva | Ahorro | Peor caso previo → nuevo |
|---|---|---:|---:|---:|---:|
| OCS | Normal | 8,60 ms | 6,72 ms | 21,9 % | 136 → 106 líneas |
| OCS | Con marcador | 11,23 ms | 8,91 ms | 20,7 % | 177 → 140 líneas |
| OCS | Borde derecho | 9,49 ms | 7,93 ms | 16,4 % | 154 → 129 líneas |
| ECS | Normal | 8,60 ms | 6,72 ms | 21,9 % | 136 → 106 líneas |
| ECS | Con marcador | 11,23 ms | 8,91 ms | 20,7 % | 177 → 140 líneas |
| ECS | Borde derecho | 9,49 ms | 7,93 ms | 16,4 % | 154 → 129 líneas |

Los cuatro arranques de esta comparación completaron 1.536 muestras en total sin diferencias en los píxeles comprobados. Los tiempos excluyen la simulación, el audio, la lectura de mandos, la comprobación de píxeles y las operaciones de disco. El ancho de banda disponible durante la combinación de esas tareas puede cambiar.

## Validación pendiente

Para una medición de juego, usar el mismo ejecutable en ambos perfiles y repetir por separado los modos cooperativo y competitivo, con el mismo nivel, semilla y entradas grabadas. Registrar 3.000 campos activos por sesión. Separar restauración, lógica, audio, dibujo y marcador. Un campo extra aumenta la lógica pendiente de dos pasos de 10 ms a cuatro. Revisar en especial esos picos y el primer cuadro que exceda el plazo. Conservar el ritmo original. Validar la última muestra y evitar contar menús o fin de partida. Las herramientas tests/validate_pal_fps.py y tests/compare_pal_runs.py sirven para la comprobación final.
