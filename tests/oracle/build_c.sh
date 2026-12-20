#!/bin/sh
# Compila el generador de traza del motor C literal (src/orig) para el host.
# Salida: $OUT/trace_c (por defecto ${TMPDIR:-/tmp}/double-pacman-oracle, fuera
# del repo).  Ademas verifica que el nucleo compile para 68000 con -mshort si
# hay m68k-elf-gcc.
# Uso de la traza: $OUT/trace_c [--direccion pila|cero|persiste] escenario.txt
# (ejecutar desde la raiz del repo o pasar --lvl/--col).
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${OUT:-${TMPDIR:-/tmp}/double-pacman-oracle}
mkdir -p "$out"
cc=${CC:-clang}
$cc -std=c99 -O2 -Wall -Wextra -Wconversion -Wno-sign-conversion -pedantic \
    -I"$root/src/orig" \
    "$root/src/orig/orig_core.c" "$root/tests/oracle/c/trace_main.c" \
    -o "$out/trace_c"
echo "$out/trace_c"
if command -v m68k-elf-gcc >/dev/null 2>&1; then
    m68k-elf-gcc -m68000 -mshort -O2 -std=c99 -Wall -Wextra -ffreestanding \
        -fno-builtin -c "$root/src/orig/orig_core.c" -o "$out/orig_core_68k.o"
    m68k-elf-size "$out/orig_core_68k.o"
fi
# Generador de escenarios de tests/oracle/fuzz.py (juega sobre el motor C).
$cc -std=c99 -O2 -Wall -Wextra -Wconversion -Wno-sign-conversion -Wno-float-conversion -pedantic \
    -I"$root/src/orig" \
    "$root/src/orig/orig_core.c" "$root/tests/oracle/c/fuzz_bot.c" \
    -o "$out/fuzz_bot"
echo "$out/fuzz_bot"
