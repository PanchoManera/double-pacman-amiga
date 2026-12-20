#!/bin/sh
# Banco de pruebas en la Mac de la plataforma Amiga (ver host_hw.c).
#   sh tests/host/run.sh [escenarios...]   (por defecto 0..7)
set -eu
cd "$(dirname "$0")/../.."
out=${DP_HOST_OUT:-${TMPDIR:-/tmp}/dpac-host}
mkdir -p "$out"
cc=${CC:-clang}
$cc -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter -DDP_HOST -Iplatform -Isrc/orig -Iassets \
  platform/main.c platform/vga.c src/orig/orig_core.c tests/host/host_hw.c -lm -o "$out/bench"
st=0
for s in ${@:-0 1 2 3 4 5 6 7}; do
  "$out/bench" "$s" || st=1
done
exit $st
