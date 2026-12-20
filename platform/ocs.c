/* GPL-2.0-or-later.  Servicios de AmigaOS 1.3+ para Double Pacman: CLI
 * (Output/Input), hora del dia y toma/devolucion de la pantalla.  El resto
 * (blitter, copper, CIA, Paula) se programa directo en vga.c y main.c. */
#include "amiga_exec.h"
#include "ocs.h"
#include "hw.h"

const char *dp_arg_ptr;
uint32_t dp_arg_len;
static void *dos, *gfx, *oldview;
static uint32_t oldcop, con_out, con_in;
static uint16_t olddma, oldena;
static uint8_t active, old_pra;
static const uint16_t cop_null[2] DP_CHIP __attribute__((aligned(4))) = {0xffff, 0xfffe};
static uint32_t ds[3];

static void *open_lib(const char *name) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register const char *a1 __asm__("a1") = name;
    register uint32_t d0 __asm__("d0") = 0;
    __asm__ volatile("jsr -552(%%a6)" : "+d"(d0) : "a"(a6), "a"(a1)
                     : "d1", "a0", "cc", "memory");
    return (void *)d0;
}

static void close_lib(void *lib) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register void *a1 __asm__("a1") = lib;
    __asm__ volatile("jsr -414(%%a6)" : : "a"(a6), "a"(a1)
                     : "d0", "d1", "a0", "cc", "memory");
}

static void exec_void(int16_t offset) {
    register void *a6 __asm__("a6") = dp_exec_base();
    __asm__ volatile("jsr (%0,%1.w)" : : "a"(a6), "d"(offset)
                     : "d0", "d1", "a0", "a1", "cc", "memory");
}

/* dos.library sin argumentos: Input (-54) / Output (-60) */
__attribute__((noinline)) static uint32_t dos0(int16_t offset) {
    register void *a6 __asm__("a6") = dos;
    register uint32_t d0 __asm__("d0");
    __asm__ volatile("jsr (%1,%2.w)" : "=d"(d0) : "a"(a6), "d"(offset)
                     : "d1", "a0", "a1", "cc", "memory");
    return d0;
}

/* Read (-42) / Write (-48): d1 = handle, d2 = buffer, d3 = largo */
__attribute__((noinline)) static int32_t dos_rw(int16_t offset, uint32_t fh,
                                                 const void *buf, uint32_t len) {
    register void *a6 __asm__("a6") = dos;
    register uint32_t d1 __asm__("d1") = fh;
    register const void *d2 __asm__("d2") = buf;
    register uint32_t d3 __asm__("d3") = len;
    register int32_t d0 __asm__("d0");
    __asm__ volatile("jsr (%2,%6.w)" : "=d"(d0), "+d"(d1) : "a"(a6), "d"(d2), "d"(d3),
                     "0"(0), "d"(offset)
                     : "a0", "a1", "cc", "memory");
    return d0;
}

int dp_os_init(void) {
    dos = open_lib("dos.library");
    if (!dos)
        return 0;
    con_out = dos0(-60);
    con_in = dos0(-54);
    return 1;
}

void dp_os_exit(void) {
    if (dos)
        close_lib(dos);
    dos = 0;
}

void dp_os_write(const char *s, uint16_t n) {
    if (dos && con_out && n)
        dos_rw(-48, con_out, s, n);
}

int16_t dp_os_read(char *buf, uint16_t max) {
    int32_t n;
    if (!dos || !con_in)
        return -1;
    n = dos_rw(-42, con_in, buf, max);
    return n > 0 ? (int16_t)n : -1;
}

__attribute__((noinline)) static uint32_t battclock(void) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register const char *a1 __asm__("a1") = "battclock.resource";
    register uint32_t d0 __asm__("d0");
    __asm__ volatile("jsr -498(%%a6)" : "=d"(d0) : "a"(a6), "a"(a1)
                     : "d1", "a0", "cc", "memory");
    if (!d0)
        return 0xffffffffUL;
    {
        register uint32_t r6 __asm__("a6") = d0;
        register uint32_t s0 __asm__("d0");
        __asm__ volatile("jsr -12(%%a6)" : "=d"(s0) : "a"(r6)
                         : "d1", "a0", "a1", "cc", "memory");
        return s0;
    }
}

__attribute__((noinline)) static void datestamp(void) {
    register void *a6 __asm__("a6") = dos;
    register uint32_t *d1 __asm__("d1") = ds;
    __asm__ volatile("jsr -192(%%a6)" : "+d"(d1) : "a"(a6)
                     : "d0", "a0", "a1", "cc", "memory");
}

uint32_t dp_os_daytime(void) {
    uint32_t s = battclock();
    if (s != 0xffffffffUL)
        return (s % 86400UL) * 50UL;
    if (!dos)
        return 0;
    datestamp();
    return (ds[1] % 1440UL) * 3000UL + ds[2] % 3000UL;
}

void dp_os_delay(uint32_t ticks) {
    if (!dos)                     /* antes de las register: GCC lo borraba */
        return;
    register void *a6 __asm__("a6") = dos;
    register uint32_t d1 __asm__("d1") = ticks;
    __asm__ volatile("jsr -198(%%a6)" : "+d"(d1) : "a"(a6)
                     : "d0", "a0", "a1", "cc", "memory");
}

/* Hora del sistema: con Disable e INTENA en 0 timer.device no cuenta.  Se la
 * lee al tomar la maquina (TR_GETSYSTIME) y al devolverla se la adelanta lo
 * que midio la TOD de la CIA-B (TR_SETSYSTIME). */
static struct {
    uint8_t node[14];
    uint8_t flags, sigbit;
    void *sigtask;
    void *lh_head, *lh_tail, *lh_tailpred;
    uint8_t lh_type, lh_pad;
} __attribute__((packed, aligned(2))) tport;
static struct {
    uint8_t node[14];
    void *replyport;
    uint16_t length;
    void *device, *unit;
    uint16_t command;
    uint8_t flags, error;
    uint32_t secs, micro;
} __attribute__((packed, aligned(2))) treq;
static int8_t tsig = -1;
static uint8_t topen;
static uint32_t t0_secs, t0_micro;
#ifdef DP_TIMERDBG
uint8_t timer_dbg;
#endif

static int32_t exec_d0(int16_t off, uint32_t d0v) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register uint32_t d0 __asm__("d0") = d0v;
    __asm__ volatile("jsr (%1,%2.w)" : "+d"(d0) : "a"(a6), "d"(off)
                     : "d1", "a0", "a1", "cc", "memory");
    return (int32_t)d0;
}

static uint32_t exec_a1(int16_t off, void *a1v) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register void *a1 __asm__("a1") = a1v;
    register uint32_t d0 __asm__("d0");
    __asm__ volatile("jsr (%2,%3.w)" : "=d"(d0), "+a"(a1) : "a"(a6), "d"(off)
                     : "d1", "a0", "cc", "memory");
    return d0;
}

/* OpenDevice: los registros se cargan justo antes del jsr, sin otra
 * llamada en medio que los pise. */
static __attribute__((noinline)) int8_t open_dev(const char *name, uint32_t unit, void *req) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register const char *a0 __asm__("a0") = name;
    register uint32_t d0 __asm__("d0") = unit;
    register void *a1 __asm__("a1") = req;
    register uint32_t d1 __asm__("d1") = 0;
    __asm__ volatile("jsr -444(%%a6)" : "+d"(d0), "+a"(a1), "+d"(d1), "+a"(a0)
                     : "a"(a6) : "cc", "memory");
    return (int8_t)d0;
}

static void timer_open(void) {
    tsig = (int8_t)exec_d0(-330, (uint32_t)-1);              /* AllocSignal */
    if (tsig < 0)
        return;
    tport.node[8] = 4;                                       /* NT_MSGPORT  */
    tport.flags = 0;                                         /* PA_SIGNAL   */
    tport.sigbit = (uint8_t)tsig;
    tport.sigtask = (void *)exec_a1(-294, 0);                /* FindTask(0) */
    tport.lh_head = &tport.lh_tail;
    tport.lh_tail = 0;
    tport.lh_tailpred = &tport.lh_head;
    treq.node[8] = 5;                                        /* NT_MESSAGE  */
    treq.replyport = &tport;
    treq.length = sizeof treq;
    if (open_dev("timer.device", 1, &treq) != 0)            /* UNIT_VBLANK */
        return;
    topen = 1;
    treq.command = 10;                                       /* TR_GETSYSTIME */
    treq.flags = 0;
    (void)exec_a1(-456, &treq);                              /* DoIO        */
    t0_secs = treq.secs;
    t0_micro = treq.micro;
#ifdef DP_TIMERDBG
    timer_dbg = 1;
#endif
}

static void timer_close(uint32_t lines) {
    if (topen) {
        uint64_t us = (uint64_t)lines * 64u + t0_micro;
        treq.command = 11;                                   /* TR_SETSYSTIME */
        treq.flags = 0;
        treq.secs = t0_secs + (uint32_t)(us / 1000000u);
        treq.micro = (uint32_t)(us % 1000000u);
        (void)exec_a1(-456, &treq);                          /* DoIO        */
        (void)exec_a1(-450, &treq);                          /* CloseDevice */
        topen = 0;
    }
    if (tsig >= 0) {
        (void)exec_d0(-336, (uint32_t)(int32_t)tsig);        /* FreeSignal  */
        tsig = -1;
    }
}

uint32_t dp_os_free_chip(void) {
    register void *a6 __asm__("a6") = dp_exec_base();
    register uint32_t d1 __asm__("d1") = 2;
    register uint32_t d0 __asm__("d0");
    __asm__ volatile("jsr -216(%%a6)" : "=d"(d0) : "a"(a6), "d"(d1)
                     : "a0", "a1", "cc", "memory");
    return d0;
}

static void wait_vblank(void) {
    while (hw_line() < 280) {
    }
}

/* LoadSeg acaba de leer el juego desde el disquete y trackdisk apaga el
 * motor con un temporizador que, con Disable/Forbid, ya no corre.  Se lo
 * apaga a mano como el BIOS en DOS: MTR en 1 (activo bajo) y un pulso de
 * SELx de cada unidad para que lo tome. */
static void motors_off(void) {
    uint8_t prb = (uint8_t)(CIAB_R(CIA_PRB) | 0x78), sel;
    CIAB_W(CIA_PRB, prb);
    prb |= 0x80;
    CIAB_W(CIA_PRB, prb);
    for (sel = 0x08; sel <= 0x40; sel = (uint8_t)(sel << 1)) {
        CIAB_W(CIA_PRB, prb & (uint8_t)~sel);
        CIAB_W(CIA_PRB, prb);
    }
}

int dp_os_open(void) {
    gfx = open_lib("graphics.library");
    if (!gfx)
        return 0;
    oldview = *(void **)((uint8_t *)gfx + 34);   /* gb_ActiView */
    oldcop = *(uint32_t *)((uint8_t *)gfx + 38);  /* gb_copinit */
    timer_open();
    wait_vblank();
    exec_void(-132);                              /* Forbid */
    exec_void(-120);                              /* Disable */
    (void)HW_R(R_DMACONR);
    while (HW_R(R_DMACONR) & 0x4000) {            /* blitter libre */
    }
    olddma = HW_R(R_DMACONR);
    oldena = HW_R(R_INTENAR);
    HW_W(R_INTENA, 0x7fff);
    HW_W(R_INTREQ, 0x7fff);
    HW_W(R_DMACON, 0x7fff);
    {
        /* Sin DMA de sprites, uno armado (el puntero, si se lo estaba
         * dibujando) quedaria como franja fija: escribir CTL los desarma. */
        uint16_t n;
        for (n = 0; n < 8; n++) {
            HW_W(0x140 + 8 * n, 0);               /* SPRxPOS */
            HW_W(0x142 + 8 * n, 0);               /* SPRxCTL */
        }
    }
    HW_W(R_BPLCON0, 0x0200);
    HW_W(R_COLOR00, 0);
    HW_PTR(R_COP1LC, cop_null);
    HW_W(R_COPJMP1, 0);
    HW_W(R_DMACON, 0x83c0);                       /* DMAEN BPL COP BLT */
    /* Filtro de audio del LED apagado (PRA bit 1 = 1): el parlante del PC
     * no tiene filtro.  El RC fijo de unos 4,4 kHz del A500 queda. */
    old_pra = CIAA_R(CIA_PRA);
    CIAA_W(CIA_PRA, old_pra | 0x02);
    motors_off();
    active = 1;
    return 1;
}

void dp_os_close(void) {
    uint32_t lines;
    if (!active)
        return;
    (void)HW_R(R_DMACONR);
    while (HW_R(R_DMACONR) & 0x4000) {
    }
    wait_vblank();
    CIAA_W(CIA_PRA, (CIAA_R(CIA_PRA) & ~0x02) | (old_pra & 0x02));
    HW_W(R_DMACON, 0x7fff);
    HW_PTR(R_COP1LC, oldcop);
    HW_W(R_COPJMP1, 0);
    HW_W(R_INTREQ, 0x7fff);
    HW_W(R_DMACON, 0x8000 | olddma);
    HW_W(R_INTENA, 0x8000 | oldena);
    lines = dp_lines_elapsed();                   /* antes de que el SO lea la TOD */
    exec_void(-126);                              /* Enable */
    {
        register void *a6 __asm__("a6") = gfx;
        register void *a1 __asm__("a1") = oldview;
        __asm__ volatile("jsr -222(%%a6)" : : "a"(a6), "a"(a1)
                         : "d0", "d1", "a0", "cc", "memory");   /* LoadView */
    }
    exec_void(-138);                              /* Permit */
    timer_close(lines);
    close_lib(gfx);
    active = 0;
}
