# Arranque y controles del banco A500

18 de diciembre de 2026. La identidad de cada imagen se guarda en [BOOT-AUDIT.json](evidence/BOOT-AUDIT.json). Cada resultado corresponde a su propia compilación. Los nombres en el volumen del laboratorio se reutilizaron entre ensayos.

## Qué se probó

| Disco en el laboratorio privado | Programa cargado | Observación |
| --- | --- | --- |
| `input-diagnostic.adf` | Diagnóstico de entrada, lanzador revisado | A500 OCS 512 KiB. Con el teclado asignado al joystick virtual se perdían las flechas. Al desactivar esa asignación se recibieron ambas máscaras 63, sin bits faltantes, en 1.913 sondeos. Escape volvió a DOS. |
| `DoublePacman-native-boot.adf` | Diagnóstico gráfico, lanzador previo | A500 OCS 512 KiB. 521.600 comparaciones de píxeles, cero diferencias y retorno normal a DOS. Pese al nombre, la imagen contiene el diagnóstico. |
| `doublepac-qa.adf` | Juego instrumentado anterior y utilidades de Workbench | Arrancó en frío en A500 OCS 512 KiB. F2 abrió cooperativo, Escape regresó a DOS. 1.238 cuadros en 1.341 campos PAL, máximo dos campos entre cuadros. Quedaron libres los mismos 416.856 bytes tras salir. El verificador rechaza esta imagen como disco nativo por las utilidades externas y la secuencia de arranque. |

En la repetición sobre A500+ ECS con el mismo disco anterior, F3 abrió el modo competitivo. Se observaron 638 cuadros en 705 campos PAL (45,25 FPS) y un intervalo máximo de tres campos. Escape devolvió el control a DOS con los mismos 416.856 bytes de Chip libres. El jugador amarillo llegó a 50 puntos. Queda por aislar el movimiento del azul.

Las tres imágenes son internas de QA. Ninguna acredita una versión final. Las pruebas de teclado y gráficos se hicieron con programas separados. Hay además cuatro ensayos de puertos con registros simulados, descritos en [JOYSTICK-68000-QA.json](evidence/JOYSTICK-68000-QA.json).

## Cambio en el arranque

En el lanzador anterior faltaba cerrar `dos.library` si fallaba `LoadSeg`. La rutina de inicio sobrescribía además el código de retorno con cero. Ahora el lanzador usa `DP_BOOT_LAUNCHER` para conservar el resultado, devuelve 20 si no puede abrir DOS o cargar el segmento y respeta el código del programa si éste lo proporciona. El inicio de aplicaciones sin ese define conserva el comportamiento previo. La prueba de hijo con error usa un sustituto que devuelve 10.

Con `machine68k 0.5.3` se ejecutó el HUNK de arranque sobre una CPU 68000 con 512 KiB y llamadas de sistema simuladas. En la versión anterior fallaron tres de cuatro casos. La nueva pasó los cuatro, incluida la comprobación de orden de llamadas, puntero de pila y registros preservados.

```sh
sh tools/build-boot.sh "$OUT"
python3 -B tests/boot_launcher_test.py "$OUT/Execute"
```

Usar un directorio de compilación propio. Para los disquetes, trabajar sobre imágenes cerradas o montadas sólo para lectura. Con `amitools 0.10.2`, ejecutar lo siguiente con los hashes independientes de la compilación que se busca probar.

```sh
python3 -B tests/check_boot_adf.py "$DISK" --launcher-sha256 "$LAUNCHER_SHA256" --program-sha256 "$PROGRAM_SHA256"
```

El control lee el disco sin escribir. Comprueba tamaño, DOS0, suma del bloque de arranque, bloque raíz, identidad de boot1x, inventario, startup-sequence y SHA-256 de ambos programas. El negativo con hashes cruzados debe fallar aunque la imagen arranque. El resultado prueba identidad de archivos y estructura. Para acreditar ritmo sostenido se necesita además la traza descrita en [FPS-AUDIT.md](FPS-AUDIT.md).
