# Primera ejecución emulada — 18 diciembre 2026

Banco privado a500-512-qa, FS-UAE.app, Kickstart1.3 originallocal, A50068000,chip512KB,slow0,fast0,cicloexacto. No hardware.

La candidataHUNK193898bytesasignaciónaproximada arrancó manualmente desdeDOS1.3:menú2Pacmans,Spaceentró aljuego,tablero/sprites originales yfantasmasenmovimiento,teclaWmoviójugadorazul. ESCrestauróDOSconpromptymouse,C:Avail funcionódespués:Chip417536available,98328inuse,515864maximum,416736largest;Fast0. Cerró normalelúnicoemuladorA500. EstasobservacionesNOmiden50Hz ni paridadtotal. Audioemuladorsilenciado; noaudioPASS.

Bugsdelbanco:startup intentóStacksinC/Stack yseparó; juego lanzadomanualmenteconpilaDOSpredeterminada. PrimerregistroLVLesdummy; candidatausaba0..99 ymostró002enprimerreal. Corregidofuente a1..100DESPUÉSdeestaejecución; nuevaSHAnecesitarepetición. Paleta32reducía32píxeles yHUDnuméricoeraotraapariencia: NOidénticooriginal. Usuarioexigióidentidad,requierepaletaCopper/diseñosinrecolor yHUDoriginal.

Backendusa5planos ybackbuffer51KBparadirtyrect, nofullclearporframe. Sólofullsnapshotcambiandonivel,dirtybackgroundalcomerpuntos. NuevaversiónCIAregistrosSDR/ICR/CRA corregidosantesprueba. BuildHUNKrompeaislamientoW^XnormaldeELFporqueAmigaOSclásiconoMMU; no es ejecutableELFredistribuible.

## Subsequent automatic boot and measurement

The playable range was corrected to records1..100 and automatic boot displayed001. The nativeRGB12 palette-bank candidate has0 recolored pixels at hardware precision (supersedes the earlier32-pixel nearest-color prototype). CIA TOD instrumentation measured120frames/480PALticks/maxgap4 after cachedHUD integration; this fails50Hz. It exited automatically to DOS and Avail matched416856before/after,Fast0. A new blitter sprite candidate is undergoing measurement; do not extend the prior result to this changed binary.
