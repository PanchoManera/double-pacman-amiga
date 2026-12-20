# High-score compatibility, not a new original feature

> Retirado: el port ya no incluye `src/highscore.*`. Como el original, no muestra ni guarda puntajes. El análisis de abajo queda como referencia de por qué.

Canonical `PACMAN.PAS` lines304–315 reads `pacman.rec` with `file of hof`. Its `rec1` is `string[10]` plus signed Turbo Pascal `longint`, with five entries. The released file is exactly75bytes: perentry, eleven shortstring bytes (length0..10 plus ten raw bytes) and four little-endian signed-score bytes. Names retain their original codepage bytes and inactive shortstring padding; the codec performs no UTF-8 conversion. In-memory C struct padding is never serialized.

`src/highscore.h/c` exposes transactional decode/encode (exact75bytes), sorting with the exact nested descending loops and strict score comparison of `PACMAN.PAS`335–352, and an optional insertion helper. Insert sorts first, places a new tie after existing tied scores, preserves only the topfive and rejects nonqualifying scores. This insertion policy is an extension, not recovered original behavior.

Important source evidence: `Update_records`319–331 has its entire file-writing body inside a Pascal comment. `Sort_records` is defined but never called from `PACMAN.PAS`. `open_records` is called atstartup and aftergameplay, but no gameplay call inserts records and no UI reads their names or scores. `MAKEREC.PAS` is a separate file-generation utility. Therefore there are no original ranking-screen positions, colours, name-entry controls or save prompts to reproduce. The Amiga platform should leave this module unreferenced by normal gameplay. Do not invent a ranking UI or claim the original saves scores.

The officialZIP fixture's scores are300000,200000,115650,100000,92260. Tests roundtrip all75bytes, reject malformed lengths without output mutation, verify ordering/ties, ten-byte names, invalid input and signed32-bit extrema under ASan/UBSan. This preserves ability to read original data if a separate optional feature is authorized later; it adds no platform I/O and no resident gameplay state.
