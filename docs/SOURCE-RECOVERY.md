# Recuperación de fuentes originales de Double Pacman

Recuperado18dic2026 desde https://github.com/moonorongo/doublePalman . La página oficial https://breadbingames.itch.io/double-pacman enlaza explícitamente ese repo. Su anuncio https://itch.io/t/863971/double-pacman-my-first-release de8jul2020 también lo identifica como fuente. No se reemplazó `reference/original` usado por el port.

## Entrega preservada local

En `recovery/` (copia local de rescate, fuera del repositorio público; el historial completo del original está en el submódulo `reference/original`):

- `source-20160323.zip`: primer snapshot con código, commit `aeb8320a14eca6625794317aa079c18d20df8cc2`,23mar2016 19:59:48−03.134archivos,6PAS,2INC y3TPU.220903bytes,SHA256 `7f7d7cc01f77be769fbefff8422966d49e10efad73e8df851f527a459cef6953`.
- `source-20200723.zip`: último commit `5ff6fa4c92ef187cf11834337abd175e1214061d`,23jul2020 21:37:18−03.156archivos,7PAS,2INC y3TPU.321374bytes,SHA256 `5ea64572f0ea79461bbee994bc7e0709483a775bd3636741e55dbfe60014d2cc`.
- `doublePalman-all-history.bundle`: historial completo de30commits,570056bytes,SHA256 `64001a203793ce779475dc733c53b6396f93ee1591efe0a4c4ea3147bf3175b8`. Verificado con git bundle verify. Mirror bare separado `doublePalman.git`660KB, no shallow; `history.txt` conserva fechas/mensajes.
- `MANIFEST.json` y `critical-hashes.json`: tamaños/hashes y archivos fundamentales para comparar sin ambigüedad.
- `dosgames-dpacman.zip`: copia independiente desde https://dosgames.com/files/dpacman.zip ,73756bytes,SHA256 `a1d48a73ec21c267d032e5f5cf67b761d3147f7a4492fba371304d4f4126e2a7`. **Idéntico** al ZIP oficial itch.io ya recuperado.118miembros, integridadZIP comprobada; no es otra versión shareware.

## Material histórico realmente recuperado

El snapshot2016 conserva `src/REGISTER.TXT` y `src/LEAME!.TXT`, documentos de registro que fueron eliminados del repo el22nov2017 (commits `f018275` y `9a56492`). Se preservaron íntegros en el snapshot para el autor; no se copiaron sus datos personales históricos a este informe ni a la web. Esto recupera documentación ausente del árbol2020, pero **no prueba una distribución shareware1994 diferente**.

Primer commit `d1b5fda`23mar2016 sólo inicia el repo; el siguiente `aeb8320` incorpora código. La historia posterior registra cambiosDOSBox2jul2020, GPL2el4jul2020, correcciones13jul2020 y ajuste develocidad/configuración23jul2020. No hay commits de1994: origen del juego y fecha del snapshot son hechos distintos.

## Completitud y límite importante

Los2includes del programa `MONSTER1.INC` y `CICLO1.INC` están presentes (resolución case-insensitive DOS). También están `PACMAN.PAS`, unidades `PAC2.PAS`, `MULTITEC.PAS`, herramientas `LABEDIT.PAS`, `MAKEREC.PAS`, `SETSOUND.PAS`, niveles, sprites, paletas y pantallas. Última versión suma `TIMER2.PAS` y configuraciónDOSBox.

**Falta fuente `FSPRITE3.PAS`**: ambos árboles sólo incluyen `FSPRITE3.TPU`, unidad gráfica compilada de TurboPascal. `PACMAN.PAS` y `PAC2.PAS` la usan. El historial completo no contiene esePAS bajo ningún nombre observado; búsqueda web exactaFSPRITE3/FSPRITE3.PAS no encontró fuente recuperable. Por tanto no afirmar “todo fuente sin dependencias binarias”, ni que el código DOS ya fue recompilado. `CRT` y `DOS` son unidades del compilador, no fuentes del juego. No se recuperó aquí TurboPascal ni se distribuyen herramientas propietarias.

## Búsqueda de otras copias

- DOSGames ficha https://dosgames.com/game/double-pacman/ añade29jul2020, llamaFreeware y enlaza al autor; ZIPidéntico demostrado, no copiaantigua diferente.
- Búsqueda web de DoublePacman/shareware/Mauro y repos/FSPRITE3 no encontró otra fuente independiente ni archivoFTP verificable. Resultados que mezclan shareware suelen corresponder a juegos adyacentes en listados, no DoublePacman.
- Consulta catálogoInternetArchive por título exacto: timeout20s, sin resultado verificable. No equivale a ausencia del archivo.
- Wayback/FTP: no se recuperó una captura o paquete verificable en esta pasada. Pendiente pesquisa específica si Mauro recuerda nombre del ZIP/BBS/sitio anterior; no se necesita eso para preservar los30commits ya recuperados.

No hubo publicación, ejecución del juego DOS ni cambios del original activo. Todas las entregas son pequeñas(<1MBcadauna) y se conservaron localmente con hashes.
