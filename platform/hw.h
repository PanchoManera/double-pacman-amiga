/* GPL-2.0-or-later.  Acceso a registros del chipset y de las CIA.
 *
 * En el Amiga son escrituras directas; con -DDP_HOST (banco de pruebas en
 * tests/host) van a un emulador de blitter/copper/CIA/beam escrito en C, para
 * que el mismo codigo de plataforma se pueda probar pixel a pixel en la Mac. */
#ifndef DP_HW_H
#define DP_HW_H
#include <stdint.h>
#include "chipmem.h"

/* Registros custom (desplazamiento desde 0xdff000) */
enum {
    R_DMACONR = 0x002, R_VPOSR = 0x004, R_JOY0DAT = 0x00a, R_JOY1DAT = 0x00c,
    R_INTENAR = 0x01c,
    R_BLTCON0 = 0x040, R_BLTCON1 = 0x042, R_BLTAFWM = 0x044, R_BLTALWM = 0x046,
    R_BLTCPT = 0x048, R_BLTBPT = 0x04c, R_BLTAPT = 0x050, R_BLTDPT = 0x054,
    R_BLTSIZE = 0x058, R_BLTCMOD = 0x060, R_BLTBMOD = 0x062, R_BLTAMOD = 0x064,
    R_BLTDMOD = 0x066, R_BLTCDAT = 0x070, R_BLTBDAT = 0x072, R_BLTADAT = 0x074,
    R_COP1LC = 0x080, R_COPJMP1 = 0x088, R_DIWSTRT = 0x08e, R_DIWSTOP = 0x090,
    R_DDFSTRT = 0x092, R_DDFSTOP = 0x094, R_DMACON = 0x096, R_INTENA = 0x09a,
    R_INTREQ = 0x09c, R_AUD0LC = 0x0a0, R_AUD0LEN = 0x0a4, R_AUD0PER = 0x0a6,
    R_AUD0VOL = 0x0a8, R_BPL1PT = 0x0e0, R_BPLCON0 = 0x100, R_BPLCON1 = 0x102,
    R_BPLCON2 = 0x104, R_BPL1MOD = 0x108, R_BPL2MOD = 0x10a, R_COLOR00 = 0x180
};
/* Registros de CIA (numero 0..15) */
enum { CIA_PRA = 0, CIA_PRB = 1, CIA_SDR = 12, CIA_ICR = 13, CIA_CRA = 14,
       CIA_TODLO = 8, CIA_TODMID = 9, CIA_TODHI = 10 };

#ifdef DP_HOST
#include <stdint.h>
void host_w16(unsigned reg, uint16_t v);
uint16_t host_r16(unsigned reg);
void host_ptr(unsigned reg, const void *p);
unsigned host_line(void);
uint8_t host_cia_r(int b, unsigned reg);
void host_cia_w(int b, unsigned reg, uint8_t v);
#define HW_W(r, v) host_w16((r), (uint16_t)(v))
#define HW_R(r) host_r16(r)
#define HW_PTR(r, p) host_ptr((r), (p))
#define CIAA_R(r) host_cia_r(0, (r))
#define CIAA_W(r, v) host_cia_w(0, (r), (uint8_t)(v))
#define CIAB_R(r) host_cia_r(1, (r))
#define CIAB_W(r, v) host_cia_w(1, (r), (uint8_t)(v))
/* Direccion de 32 bits para listas de copper (en la Mac solo se usa como
 * etiqueta; el interprete de copper del banco no la sigue). */
#define HW_ADDR(p) ((uint32_t)(uintptr_t)(p))
static inline unsigned hw_line(void) { return host_line(); }
#else
#define HW_W(r, v) (*(volatile uint16_t *)(0xdff000UL + (r)) = (uint16_t)(v))
#define HW_R(r) (*(volatile uint16_t *)(0xdff000UL + (r)))
#define HW_PTR(r, p) (*(volatile uint32_t *)(0xdff000UL + (r)) = (uint32_t)(p))
#define CIAA_R(r) (*(volatile uint8_t *)(0xbfe001UL + ((uint32_t)(r) << 8)))
#define CIAA_W(r, v) (*(volatile uint8_t *)(0xbfe001UL + ((uint32_t)(r) << 8)) = (uint8_t)(v))
#define CIAB_R(r) (*(volatile uint8_t *)(0xbfd000UL + ((uint32_t)(r) << 8)))
#define CIAB_W(r, v) (*(volatile uint8_t *)(0xbfd000UL + ((uint32_t)(r) << 8)) = (uint8_t)(v))
#define HW_ADDR(p) ((uint32_t)(p))
/* VPOSR/VHPOSR: el MOVE.L son dos lecturas de palabra (V8 y V7..0 pueden
 * venir de lineas distintas en 255->256 o 312->0); se repite hasta que dos
 * lecturas coincidan. */
static inline unsigned hw_line(void) {
    unsigned a, b = (unsigned)((*(volatile uint32_t *)0xdff004UL >> 8) & 511u);
    do {
        a = b;
        b = (unsigned)((*(volatile uint32_t *)0xdff004UL >> 8) & 511u);
    } while (a != b);
    return a;
}
#endif
#endif
