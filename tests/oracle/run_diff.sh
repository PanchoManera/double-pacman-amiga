#!/bin/sh
# Regresion rapida de paridad oraculo Pascal <-> motor C (src/orig).
#
#   tests/oracle/run_diff.sh [--no-build] [--count N] [--seed S] [--jobs J]
#
# 1. Compila el oraculo (build_oracle.sh) y el motor C + generador
#    (build_c.sh, en $OUT; por defecto ${TMPDIR:-/tmp}/double-pacman-oracle).
# 2. Compara con diff exacto las trazas de los escenarios fijos de
#    tests/oracle/scenarios/*.scn en ambos lados.
# 3. Corre tests/oracle/fuzz.py con semilla fija (por defecto 2026) y 400
#    casos = un bloque completo de fuzz.py: 300 escenarios clasicos (las 300
#    combinaciones nivel x modo, 3000..12000 iteraciones, 10 % con 'param
#    cheat', epilogo de game over / Esc incluido) y 100 escenarios 'menu 1'
#    (programa completo: presentacion, menu, 1..4 partidas encadenadas con
#    estado heredado, epilogos, 'epikeys', param cheat/test con nivini,
#    Runtime error 100/200, salida con Esc). Traza v2: paleta (E setcol),
#    estado de onscreen en cada E show. Tarda del orden de 25 s con 8 nucleos.
# Los escenarios fijos incluyen 5 'menu_*' (dos o tres partidas encadenadas,
# muestra_final dos veces, cheat, test con nivel 0 y 150).
# Sale con 1 si hay alguna diferencia.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=${OUT:-${TMPDIR:-/tmp}/double-pacman-oracle}
export OUT
BUILD=1
COUNT=400
SEED=2026
JOBS=""
while [ $# -gt 0 ]; do
  case "$1" in
    --no-build) BUILD=0 ;;
    --count) shift; COUNT=$1 ;;
    --seed) shift; SEED=$1 ;;
    --jobs) shift; JOBS="--jobs $1" ;;
    *) echo "run_diff: opcion desconocida $1" >&2; exit 2 ;;
  esac
  shift
done

if [ "$BUILD" = 1 ]; then
  "$HERE/build_oracle.sh" >/dev/null
  sh "$HERE/build_c.sh" >/dev/null
fi
ORACLE=${ORACLE_BUILD_DIR:-$HERE/pascal/build}/oracle
[ -x "$ORACLE" ] && [ -x "$OUT/trace_c" ] && [ -x "$OUT/fuzz_bot" ] || {
  echo "run_diff: faltan binarios (correr sin --no-build)" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/run_diff.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM
fail=0
cd "$REPO"
for s in "$HERE"/scenarios/*.scn; do
  n=$(basename "$s" .scn)
  "$ORACLE" "$s" -o "$TMP/p" || { echo "FAIL $n (oraculo rc=$?)"; fail=1; continue; }
  "$OUT/trace_c" "$s" > "$TMP/c" || { echo "FAIL $n (trace_c rc=$?)"; fail=1; continue; }
  if cmp -s "$TMP/p" "$TMP/c"; then
    echo "ok   $n"
  else
    echo "DIFF $n"
    diff "$TMP/p" "$TMP/c" | head -5 | cut -c1-200
    fail=1
  fi
done
rm -f "$TMP/p" "$TMP/c"

# shellcheck disable=SC2086
TMPDIR="$TMP" python3 "$HERE/fuzz.py" --seed "$SEED" --count "$COUNT" --quiet $JOBS || fail=1
if [ "$fail" = 0 ]; then echo "run_diff: OK"; else echo "run_diff: HAY DIFERENCIAS"; fi
exit $fail
