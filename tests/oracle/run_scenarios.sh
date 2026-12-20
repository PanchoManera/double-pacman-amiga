#!/bin/sh
# Run every tests/oracle/scenarios/*.scn through the oracle and compare the
# SHA-256 of each trace with scenarios/EXPECTED.sha256.
#
#   tests/oracle/run_scenarios.sh [--update] [--keep DIR]
#
# Uses $ORACLE (default $ORACLE_BUILD_DIR/oracle-rc, else .../oracle). Traces
# go to a temporary directory (or DIR with --keep).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=${ORACLE_BUILD_DIR:-$HERE/pascal/build}
ORACLE=${ORACLE:-}
if [ -z "$ORACLE" ]; then
  if [ -x "$BUILD/oracle-rc" ]; then ORACLE=$BUILD/oracle-rc; else ORACLE=$BUILD/oracle; fi
fi
[ -x "$ORACLE" ] || { echo "run_scenarios: build first (tests/oracle/build_oracle.sh)" >&2; exit 1; }
UPDATE=0
OUT=""
while [ $# -gt 0 ]; do
  case "$1" in
    --update) UPDATE=1 ;;
    --keep) shift; OUT=$1 ;;
    *) echo "run_scenarios: unknown option $1" >&2; exit 1 ;;
  esac
  shift
done
if [ -z "$OUT" ]; then OUT=$(mktemp -d "${TMPDIR:-/tmp}/oracle-traces.XXXXXX"); fi
mkdir -p "$OUT"
EXP="$HERE/scenarios/EXPECTED.sha256"
NEW="$OUT/EXPECTED.sha256"
: > "$NEW"
fail=0
for s in "$HERE"/scenarios/*.scn; do
  n=$(basename "$s" .scn)
  if ! "$ORACLE" "$s" -o "$OUT/$n.trace"; then
    echo "FAIL $n (oracle exit $?)"; fail=1; continue
  fi
  h=$(shasum -a 256 "$OUT/$n.trace" | cut -d' ' -f1)
  echo "$h  $n.trace" >> "$NEW"
  if [ "$UPDATE" = 0 ]; then
    want=$(grep "  $n.trace\$" "$EXP" 2>/dev/null | cut -d' ' -f1 || true)
    if [ "$want" = "$h" ]; then echo "ok   $n  $(tail -1 "$OUT/$n.trace")"
    else echo "DIFF $n  got $h want ${want:-<none>}"; fail=1; fi
  fi
done
if [ "$UPDATE" = 1 ]; then cp "$NEW" "$EXP"; echo "run_scenarios: wrote $EXP"; fi
echo "run_scenarios: traces in $OUT"
exit $fail
