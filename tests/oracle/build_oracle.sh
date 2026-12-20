#!/bin/sh
# Build the Pascal oracle (original TP7 game logic compiled with FPC -Mtp).
#
#   tests/oracle/build_oracle.sh [--rangecheck]
#
# Output: $ORACLE_BUILD_DIR/oracle (default tests/oracle/pascal/build/oracle).
# --rangecheck builds oracle-rc where only pac2.pas (en_foco, posXY, no_*,
# borra_punto: every neighbour lookup into the maze) is compiled with -Cr.
# A run that hits an out-of-range maze index then stops with runtime error
# 201 instead of silently reading memory whose contents differ between TP7
# and FPC. The rest keeps $R- (byte counters such as c_principal wrap on
# purpose in the original).
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
SRC="$REPO/reference/original/src"
PAS="$HERE/pascal"
BUILD=${ORACLE_BUILD_DIR:-$PAS/build}
FPC=${FPC:-/opt/homebrew/bin/fpc}
NAME=oracle
RC=0
if [ "${1:-}" = "--rangecheck" ]; then RC=1; NAME=oracle-rc; fi

UNITS="/opt/homebrew/Cellar/fpc/$("$FPC" -iV)/lib/fpc/$("$FPC" -iV)/units/$("$FPC" -iTP)-$("$FPC" -iTO)"
[ -d "$UNITS/rtl" ] || { echo "build_oracle: RTL not found in $UNITS" >&2; exit 1; }
SDK=$(xcrun --show-sdk-path 2>/dev/null || echo /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk)

OBJ="$BUILD/obj-$NAME"
rm -rf "$OBJ"
mkdir -p "$OBJ"

python3 "$PAS/gen_patched.py" "$SRC" "$BUILD/gen"
printf "const ORACLE_DATA_DIR = '%s';\n" "$SRC" > "$BUILD/gen/oracle_config.inc"

COMMON="-n -Mtp -O- -g -gl -Fu$PAS/stubs -Fu$BUILD/gen -Fi$BUILD/gen -Fu$UNITS/rtl -Fl$SDK/usr/lib -FD/Library/Developer/CommandLineTools/usr/bin -FU$OBJ -vw-n-h-"
if [ "$RC" = 1 ]; then
  # shellcheck disable=SC2086
  "$FPC" $COMMON -Cr "$BUILD/gen/pac2.pas"
fi

# -n: ignore fpc.cfg so that our stub units crt/dos shadow the RTL ones.
# -Mtp: Turbo Pascal mode (16-bit Integer). Range/overflow checks stay off
# (FPC default), matching the original EXE (no range-check calls in it).
# shellcheck disable=SC2086
"$FPC" $COMMON -o"$BUILD/$NAME" "$PAS/oracle.pas"
echo "build_oracle: $BUILD/$NAME"
