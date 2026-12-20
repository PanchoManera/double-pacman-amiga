/* GPL-2.0-or-later.  Datos que leen el blitter, el copper o Paula: van a
 * hunks con MEMF_CHIP (tools/elf_to_hunk.py).  El resto del programa puede
 * cargarse en memoria de expansion.  En el banco de la Mac no hacen nada. */
#ifndef DP_CHIPMEM_H
#define DP_CHIPMEM_H
#ifdef DP_HOST
#define DP_CHIP
#define DP_CHIP_BSS
#else
#define DP_CHIP __attribute__((section(".chipdata")))
#define DP_CHIP_BSS __attribute__((section(".bss.chip")))
#endif
#endif
