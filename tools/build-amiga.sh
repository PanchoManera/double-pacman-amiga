#!/bin/sh
# Compila el ejecutable del Amiga: hunk CODE, datos y BSS en memoria Chip sólo
# para lo que lee el DMA (ver platform/chipmem.h y docs/WORKBENCH.md).
#   sh tools/build-amiga.sh DIR_SALIDA platform/main.c [fuentes extra] [-Dflags]
# Siempre agrega start.S, ocs.c, vga.c, runtime.c y el motor src/orig/orig_core.c.
set -eu
: "${1:?output directory}";out=$1;shift
: "${1:?app main defining dp_amiga_main}"
mkdir -p "$out"
m68k-elf-gcc -m68000 -mshort -O2 -Wall -Wextra -Wno-unused-parameter -ffreestanding -fno-builtin -fno-pic -fno-common -nostdlib -Wl,--emit-relocs,-T,platform/amiga.ld -Iplatform -Isrc -Isrc/orig -Iassets platform/start.S platform/ocs.c platform/vga.c platform/runtime.c src/orig/orig_core.c "$@" -lgcc -o "$out/DoublePacman.elf"
python3 tools/elf_to_hunk.py "$out/DoublePacman.elf" "$out/DoublePacman"
m68k-elf-size "$out/DoublePacman.elf"
