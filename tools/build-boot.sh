#!/bin/sh
set -eu
out=${1:?Output directory required}
mkdir -p "$out"
m68k-elf-gcc -m68000 -DDP_BOOT_LAUNCHER -Os -ffreestanding -fno-builtin -fno-pic -fno-common -nostdlib -Wl,--emit-relocs,-T,platform/amiga.ld platform/start.S platform/boot.c -lgcc -o "$out/Execute.elf"
python3 tools/elf_to_hunk.py "$out/Execute.elf" "$out/Execute"
m68k-elf-size "$out/Execute.elf"
