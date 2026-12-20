/* GPL-2.0-or-later.  Banco de pruebas en la Mac de la plataforma Amiga.
 *
 * Compila platform/main.c + platform/vga.c + src/orig/orig_core.c con
 * -DDP_HOST.  Aca se emulan:
 *   - el blitter (canales A/B/C/D, desplazamientos, mascaras, minterms,
 *     modulos; los datos "viejos" de A y B pasan de un blit al siguiente y
 *     una escritura de BLTADAT/BLTBDAT los reemplaza),
 *   - el copper (se interpreta la lista en cada flush para obtener la paleta
 *     de cada linea),
 *   - el beam (313 lineas de 227 ciclos de color) y la TOD de la CIA-B,
 *   - el teclado (puerto serie de la CIA-A con handshake) y los joysticks,
 *   - Paula (se registra cada cambio de DMA y de periodo; maquina de estados
 *     de la palabra: al cortar el DMA la palabra en curso se termina, y el
 *     volumen actua en el acto).
 * Cada lectura de registro avanza el reloj simulado unos ciclos, asi las
 * esperas activas de la plataforma avanzan el tiempo.
 *
 * Contra eso corre un modelo INDEPENDIENTE de la VGA del original (chunky,
 * 320x200 bytes, escrito desde la descripcion de FSPRITE3 y de PACMAN.PAS,
 * leyendo los .SPF/.VGA originales) y en cada flush compara pixel por pixel
 * el color RGB12 que muestra el Amiga con el que daria el DAC del original.
 * Tambien mide la linea de tiempo (sonidos, esperas, fundidos, negro). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "hw.h"
#include "ocs.h"
#include "vga.h"
#include "orig_core.h"
#include "dpac_assets.h"

int dp_amiga_main(void);
extern int32_t dp_host_lag_max;
extern uint32_t dp_host_resyncs;
int32_t dp_host_behind(void);
static int debug_lag;

/* ------------------------------------------------------------------ */
/* Reloj simulado                                                      */

#define CC_LINE 227ULL
#define LINES 313ULL
static uint64_t cc;                       /* ciclos de color desde el arranque */
static double us(void) { return (double)cc * 1e6 / 3546895.0; }
static uint64_t limit_cc;
static int fails;
#define FAIL(...) do { fails++; if (fails < 40) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void tick(unsigned n) {
    cc += n;
    if (cc > limit_cc) {
        printf("FAIL: tiempo limite (%.1f s) sin terminar\n", us() / 1e6);
        exit(2);
    }
}
static uint64_t lines_now(void) { return cc / CC_LINE; }   /* 227 ciclos = 64 us */
unsigned host_line(void) {
    tick(6);
    return (unsigned)(lines_now() % LINES);
}

/* ------------------------------------------------------------------ */
/* Entrada guionada                                                    */

typedef struct { double t; uint8_t code; } kev_t;   /* code: tecla | 0x80 si suelta */
static kev_t kq[512];
static int kn, kpos;
static uint8_t sdr, icr_sp;
static uint16_t joy[2];
static struct { double t; int port; uint16_t v; } jq[64];
static int jqn, jpos;

static void key_at(double ms, uint8_t key, int down) {
    kq[kn].t = ms * 1000.0;
    kq[kn].code = (uint8_t)(key | (down ? 0 : 0x80));
    kn++;
}
static void tap(double ms, uint8_t key, double hold) {
    key_at(ms, key, 1);
    key_at(ms + hold, key, 0);
}
/* dirs: 1 arriba 2 abajo 4 izq 8 der -> contadores de JOYxDAT */
static uint16_t joyval(int d) {
    unsigned x = !!(d & 8), y = !!(d & 4);
    unsigned b8 = y ^ !!(d & 1), b0 = x ^ !!(d & 2);
    return (uint16_t)((y << 9) | (b8 << 8) | (x << 1) | b0);
}
static void joy_at(double ms, int port, int dirs) {
    jq[jqn].t = ms * 1000.0;
    jq[jqn].port = port;
    jq[jqn].v = joyval(dirs);
    jqn++;
}

uint8_t host_cia_r(int b, unsigned reg) {
    tick(8);
    if (b) {
        /* leer el byte alto congela la TOD hasta leer el bajo (8520) */
        static uint32_t latch;
        static int latched;
        uint32_t l = latched ? latch : (uint32_t)(lines_now() & 0xffffff);
        if (reg == CIA_TODHI) { latch = l; latched = 1; return (uint8_t)(l >> 16); }
        if (reg == CIA_TODMID) return (uint8_t)(l >> 8);
        if (reg == CIA_TODLO) { latched = 0; return (uint8_t)l; }
        return 0;
    }
    if (reg == CIA_ICR) {
        uint8_t r = 0;
        if (!icr_sp && kpos < kn && kq[kpos].t <= us()) {
            uint8_t c = kq[kpos++].code;
            uint8_t raw = (uint8_t)((c << 1) | (c >> 7));
            sdr = (uint8_t)~raw;
            icr_sp = 1;
        }
        if (icr_sp) {
            r = 8;
            icr_sp = 0;
        }
        return r;
    }
    if (reg == CIA_SDR) return sdr;
    if (reg == CIA_TODLO) return (uint8_t)(lines_now() / LINES);   /* TOD de la CIA-A: VSYNC */
    return 0;
}
void host_cia_w(int b, unsigned reg, uint8_t v) { (void)b; (void)reg; (void)v; tick(8); }

/* ------------------------------------------------------------------ */
/* Registros, blitter, Paula                                           */

static uint16_t regs[0x100];
static const void *ptrs[0x100];
static uint16_t bold = 0xa5a5, aold_g = 0x5a5a;
static uint32_t blits;

typedef struct { double t; int on; uint16_t per; } aud_t;
static aud_t alog[200000];
static int an;
static int aud_on;
static uint16_t aud_per;
/* Maquina de estados de la palabra de Paula (canal 0) */
static int ch_active, ch_samp, aud_vol;
static double ch_end, t_dma_on = -1;
static struct { int n; double min, max, sum; } st_pulse;
static void stat(void *sv, double v);
static uint16_t per_of(uint16_t hz);
static double per_us_h(uint16_t p) { return p * 1e6 / 3546895.0; }
static void paula_adv(double now) {
    while (ch_active && ch_end <= now) {
        if (ch_samp == 1 && !aud_on) { ch_active = 0; break; }   /* palabra terminada */
        ch_samp ^= 1;
        ch_end += per_us_h(aud_per);
    }
}

static void alog_add(void) {
    if (an < (int)(sizeof alog / sizeof alog[0])) {
        alog[an].t = us();
        alog[an].on = aud_on;
        alog[an].per = aud_per;
        an++;
    }
}

static int in_screens(const uint8_t *p) {
    unsigned k;
    for (k = 0; k < 4; k++) {
        const uint8_t *b = vga_buffer(k);
        if (p >= b && p + 2 <= b + DP_SCREEN + 64) return 1;
    }
    return 0;
}

/* Las pantallas son bytes de planos (orden del 68000); los datos de sprites
 * y la onda son uint16_t del programa (orden nativo de la Mac). */
static uint16_t rd16(const uint8_t *p) {
    if (in_screens(p)) return (uint16_t)(p[0] << 8 | p[1]);
    return *(const uint16_t *)(const void *)p;
}

static void do_blit(uint16_t size) {
    uint16_t con0 = regs[R_BLTCON0 / 2], con1 = regs[R_BLTCON1 / 2];
    unsigned ash = con0 >> 12, bsh = con1 >> 12, mt = con0 & 255;
    int useA = con0 & 0x800, useB = con0 & 0x400, useC = con0 & 0x200, useD = con0 & 0x100;
    unsigned h = size >> 6, w = size & 63, r, i;
    const uint8_t *pa = ptrs[R_BLTAPT / 2], *pb = ptrs[R_BLTBPT / 2], *pc = ptrs[R_BLTCPT / 2];
    uint8_t *pd = (uint8_t *)ptrs[R_BLTDPT / 2];
    int16_t amod = (int16_t)regs[R_BLTAMOD / 2], bmod = (int16_t)regs[R_BLTBMOD / 2];
    int16_t cmod = (int16_t)regs[R_BLTCMOD / 2], dmod = (int16_t)regs[R_BLTDMOD / 2];
    uint16_t adat = regs[R_BLTADAT / 2], bdat = regs[R_BLTBDAT / 2], cdat = regs[R_BLTCDAT / 2];
    uint16_t fwm = regs[R_BLTAFWM / 2], lwm = regs[R_BLTALWM / 2], aold = aold_g;
    if (!h) h = 1024;
    if (!w) w = 64;
    if (con1 & 1) { FAIL("blit en modo linea"); return; }
    if (con1 & 2) { FAIL("blit descendente no usado"); return; }
    blits++;
    /* Los bits que entran por la izquierda en la primera palabra salen del
       dato viejo de A: fuera del sprite tienen que ser 0 (no tocar nada). */
    if (useA && ash && (aold & (uint16_t)((1u << ash) - 1u)))
        FAIL("blit desplazado con dato viejo de A no nulo (%04x >> %u)", aold, ash);
    for (r = 0; r < h; r++) {
        for (i = 0; i < w; i++) {
            uint16_t a, as, bs, d = 0;
            unsigned t;
            if (useA) { adat = rd16(pa); pa += 2; }
            if (useB) { bdat = rd16(pb); pb += 2; }
            if (useC) { cdat = rd16(pc); pc += 2; }
            a = adat;
            if (i == 0) a &= fwm;
            if (i == w - 1) a &= lwm;
            as = (uint16_t)((((uint32_t)aold << 16) | a) >> ash);
            aold = a;
            bs = (uint16_t)((((uint32_t)bold << 16) | bdat) >> bsh);
            bold = bdat;
            for (t = 0; t < 8; t++) {
                uint16_t x;
                if (!(mt & (1u << t))) continue;
                x = (uint16_t)(((t & 4) ? as : ~as) & ((t & 2) ? bs : ~bs) & ((t & 1) ? cdat : ~cdat));
                d |= x;
            }
            if (useD) {
                if (!in_screens(pd)) { FAIL("blitter escribe fuera de las pantallas"); return; }
                pd[0] = (uint8_t)(d >> 8);
                pd[1] = (uint8_t)d;
                pd += 2;
            }
        }
        if (useA) pa += amod;
        if (useB) pb += bmod;
        if (useC) pc += cmod;
        if (useD) pd += dmod;
    }
    aold_g = aold;
    tick(w * h * 4);
}

void host_w16(unsigned reg, uint16_t v) {
    tick(4);
    regs[(reg & 0x1ff) / 2] = v;
    if (reg == R_BLTADAT) aold_g = v;
    if (reg == R_BLTBDAT) bold = v;
    if (reg == R_BLTSIZE) do_blit(v);
    if (reg == R_DMACON) {
        int bits = v & 3;
        paula_adv(us());
        if (bits) {
            int now = (v & 0x8000) ? 1 : 0;
            if (bits != 3) FAIL("canales de audio separados");
            if (now && !aud_on) {
                /* la fase del 8253 arranca en alto: el canal tiene que estar
                   libre (si no, sigue la palabra vieja) */
                if (ch_active) FAIL("Paula reactivada con la palabra anterior en curso");
                if (!aud_vol) FAIL("parlante prendido sin volumen");
                ch_active = 1; ch_samp = 0; ch_end = us() + per_us_h(aud_per);
                t_dma_on = us();
            }
            if (!now && aud_on && aud_vol) FAIL("DMA de audio cortado con volumen: termina la palabra");
            if (now != aud_on) { aud_on = now; alog_add(); }
        }
    }
    if (reg == R_AUD0VOL) {
        paula_adv(us());
        if (!v && aud_vol && t_dma_on >= 0) {
            /* fin del pulso alto que se oye: el corte o el fin de la muestra */
            double end = (ch_active && ch_samp == 0) ? us() : -1;
            if (end >= 0 && aud_per == per_of(100)) stat(&st_pulse, (end - t_dma_on) / 1000.0);
            t_dma_on = -1;
        }
        aud_vol = v;
    }
    if (reg == R_AUD0PER) { paula_adv(us()); aud_per = v; if (aud_on) alog_add(); }
    if (reg == R_AUD0PER + 0x10 && v != aud_per) FAIL("periodos distintos en los canales 0 y 1");
}
uint16_t host_r16(unsigned reg) {
    tick(4);
    if (reg == R_DMACONR) return 0;
    if (reg == R_JOY0DAT || reg == R_JOY1DAT) {
        while (jpos < jqn && jq[jpos].t <= us()) { joy[jq[jpos].port] = jq[jpos].v; jpos++; }
        return reg == R_JOY1DAT ? joy[0] : joy[1];  /* joy[0] = puerto 2 */
    }
    return regs[(reg & 0x1ff) / 2];
}
void host_ptr(unsigned reg, const void *p) {
    tick(4);
    ptrs[(reg & 0x1ff) / 2] = p;
    if (reg == R_AUD0LC) {
        const uint8_t *s = p;
        if (*(const uint16_t *)(const void *)s != 0x7f00) FAIL("onda del parlante");
    }
}

/* ------------------------------------------------------------------ */
/* Servicios del OS                                                    */

const char *dp_arg_ptr;
uint32_t dp_arg_len;
static char conbuf[4096];
static int conn;
static const char *stdin_text;
int dp_os_init(void) { return 1; }
void dp_os_exit(void) {}
int dp_os_open(void) { return 1; }
void dp_os_close(void) {}
void dp_os_delay(uint32_t ticks) { (void)ticks; }
void dp_os_write(const char *s, uint16_t n) {
    if (conn + n < (int)sizeof conbuf) { memcpy(conbuf + conn, s, n); conn += n; }
}
int16_t dp_os_read(char *buf, uint16_t max) {
    int n = 0;
    if (!stdin_text || !*stdin_text) return -1;
    while (*stdin_text && n < max) {
        buf[n++] = *stdin_text;
        if (*stdin_text++ == '\n') break;
    }
    return (int16_t)n;
}
uint32_t dp_os_daytime(void) { return (13UL * 60 + 37) * 3000UL + 1234; }
uint32_t dp_os_free_chip(void) { return 0; }

/* ------------------------------------------------------------------ */
/* Modelo de referencia: VGA del original en bytes                     */

#define SRC "reference/original/src/"
static uint8_t rVGA[65536], rMID[65280], rBACK[65280], rDAC[256][3];
static struct { int w, h; uint8_t px[256]; } rs[108];
static uint8_t rfont[2048];
static uint8_t rscr[3][64000];
static uint8_t rcol_pac[768];

static void load(const char *name, uint8_t *dst, size_t n) {
    char path[256];
    FILE *f;
    snprintf(path, sizeof path, SRC "%s", name);
    f = fopen(path, "rb");
    if (!f) { printf("no se puede abrir %s\n", path); exit(2); }
    if (fread(dst, 1, n, f) != n) { printf("corto %s\n", path); exit(2); }
    fclose(f);
}

static void ref_init(void) {
    char line[64];
    int k = 0;
    FILE *dat = fopen(SRC "PACMAN.DAT", "rb");
    FILE *ff;
    while (dat && fgets(line, sizeof line, dat) && k < 108) {
        char *e = line + strlen(line);
        uint8_t hdr[2];
        char up[64];
        int i;
        while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
        if (!*line) continue;
        for (i = 0; line[i]; i++) up[i] = (char)((line[i] >= 'a' && line[i] <= 'z') ? line[i] - 32 : line[i]);
        up[i] = 0;
        {
            char path[256];
            FILE *f;
            snprintf(path, sizeof path, SRC "%s", up);
            f = fopen(path, "rb");
            if (!f) { snprintf(path, sizeof path, SRC "%s", line); f = fopen(path, "rb"); }
            if (!f) { printf("falta %s\n", line); exit(2); }
            if (fread(hdr, 1, 2, f) != 2) exit(2);
            rs[k].w = hdr[0];
            rs[k].h = hdr[1];
            if (fread(rs[k].px, 1, (size_t)(hdr[0] * hdr[1]), f) != (size_t)(hdr[0] * hdr[1])) exit(2);
            fclose(f);
        }
        k++;
    }
    if (dat) fclose(dat);
    if (k != 108) { printf("PACMAN.DAT: %d sprites\n", k); exit(2); }
    load("SALIDA.VGA", rscr[0], 64000);
    load("GAMEO.VGA", rscr[1], 64000);
    load("FIN.VGA", rscr[2], 64000);
    load("PACMAN.COL", rcol_pac, 768);
    ff = fopen("tests/fixtures/engine-oracle/dosbox-font8.bin", "rb");
    if (!ff || fread(rfont, 1, 2048, ff) != 2048) { printf("fuente\n"); exit(2); }
    fclose(ff);
}

/* Rectangulo de copia de FSPRITE3 (pasos 2 y 3 de Show) */
static void ref_rect(const orig_onscreen_t *o, int restore, int *cx, int *cy, int *ch) {
    int w = rs[o->num].w, h = rs[o->num].h, x = o->x, y = o->y;
    int inval = x >= 319 || y >= 199 || x + w < 0 || y + h < 0;
    *ch = h;
    if (y + h > 199) *ch = 200 - y;
    if (y + h < 0) *ch = abs(y + h);
    *cx = inval ? 1 : x;
    *cy = inval ? 1 : y;
    if (inval) *ch = h;
    if (restore) {
        if (x < 0) *cx = 0;
        if (y < 0) *cy = 0;
    } else {
        if (*cx < 0) *cx = 0;
        if (*cy < 0) *cy = 0;
    }
}

static void ref_show(void) {
    int k, band;
    for (k = 0; k < G.os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        int w, h, i, j, x = o->x, y = o->y;
        if (!o->on) continue;
        w = rs[o->num].w;
        h = rs[o->num].h;
        if (!(x + w > 319 || y + h > 199 || x < 0 || y < 0)) {
            for (j = 0; j < h; j++)
                for (i = 0; i < w; i++)
                    if (rs[o->num].px[j * w + i]) rMID[(y + j) * 320 + x + i] = rs[o->num].px[j * w + i];
        } else if (!(x >= 319 || y >= 199 || x + w <= 0 || y + h <= 0)) {
            int vw = w, vh = h, sx = 0, sy = 0;
            if (x + w > 319) vw = 320 - x;
            if (y + h > 199) vh = 200 - y;
            if (x < 0) { vw = x + w; sx = -x; }
            if (y < 0) { vh = y + h; sy = -y; }
            for (j = 0; j < vh; j++)
                for (i = 0; i < vw; i++) {
                    uint8_t p = rs[o->num].px[(sy + j) * w + sx + i];
                    if (p) rMID[((y < 0 ? 0 : y) + j) * 320 + (x < 0 ? 0 : x) + i] = p;
                }
        }
    }
    for (band = 0; band <= 9; band++)
        for (k = 0; k < G.os; k++) {
            const orig_onscreen_t *o = &G.onscreen[k];
            int cx, cy, ch, j, i;
            if (o->y / 20 != band) continue;
            ref_rect(o, 0, &cx, &cy, &ch);
            for (j = 0; j < ch; j++)
                for (i = 0; i < rs[o->num].w; i++) {
                    unsigned off = (unsigned)(((cy * 320) & 0xffff) + cx + j * 320 + i);
                    if (off < 64000) rVGA[off] = rMID[off];
                }
        }
    for (k = 0; k < G.os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        int cx, cy, ch, j, i;
        ref_rect(o, 1, &cx, &cy, &ch);
        for (j = 0; j < ch; j++)
            for (i = 0; i < rs[o->num].w; i++) {
                unsigned off = (unsigned)(((cy * 320) & 0xffff) + cx + j * 320 + i);
                if (off < sizeof rMID) rMID[off] = rBACK[off];
            }
    }
}

static void ref_text(int col, int row, const char *s) {
    for (; *s; s++, col++) {
        int j, i;
        if (col > 40) { col = 1; row++; }
        for (j = 0; j < 8; j++)
            for (i = 0; i < 8; i++)
                rVGA[((row - 1) * 8 + j) * 320 + (col - 1) * 8 + i] =
                    (rfont[(uint8_t)*s * 8 + j] & (0x80 >> i)) ? 79 : 0;
    }
}

/* Teletipo del BIOS (Runtime error de TP7): indice 15 sobre 0 */
static int rcol = 1, rrow = 1;
static void ref_tty(const char *s) {
    for (; *s; s++) {
        int j, i;
        if (*s == '\r') { rcol = 1; continue; }
        if (*s != '\n') {
            for (j = 0; j < 8; j++)
                for (i = 0; i < 8; i++)
                    rVGA[((rrow - 1) * 8 + j) * 320 + (rcol - 1) * 8 + i] =
                        (rfont[(uint8_t)*s * 8 + j] & (0x80 >> i)) ? 15 : 0;
            if (++rcol <= 40) continue;
            rcol = 1;
        }
        if (++rrow > 25) {
            memmove(rVGA, rVGA + 8 * 320, 192 * 320);
            memset(rVGA + 192 * 320, 0, 8 * 320);
            rrow = 25;
        }
    }
}

static void ref_punto(int x, int y, int groso) {
    static const int fino[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static const int gros[21][2] = {
        {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, 1}, {1, 1}, {-1, -1}, {1, -1},
        {0, -2}, {0, 2}, {1, -2}, {1, 2}, {-1, -2}, {-1, 2}, {-2, -1}, {-2, 0}, {-2, 1},
        {2, -1}, {2, 0}, {2, 1}};
    int x1 = ((x + 1) * 11) + 5, y1 = ((y + 1) * 9) + 4, n = groso ? 21 : 5, k;
    for (k = 0; k < n; k++) {
        const int *t = groso ? gros[k] : fino[k];
        unsigned off = (unsigned)(((y1 + t[0]) * 320 + x1 + t[1]) & 0xffff);
        if (off < sizeof rBACK) rBACK[off] = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Linea de tiempo observada                                           */

static int textmode_seen, pre_graf = 1;
static double t_click_on = -1, last_retrace = -1, last_fade_step = -1;
static int fade_kind;                 /* 1 in, -1 out, segun los setcol del paso */
static int setcols, incs, decs, nmixed, nmixed_salida, first_fadein_done;
static double last_wait_end = -1;
static double last_dec_t = -1;
static int armed_gap;
static struct { int n; double min, max, sum; } st_iter, st_fin, st_fout, st_fout1, st_click, st_gap, st_block, st_bip;
static double bip_on = -1;
static int nshow, nblocks, nlevels, nfin, nflush, nfin_flush;
static long fin_exact, fin_total;
static int escape_after_fin;
static double fin_wait_t = -1;

static void stat(void *sv, double v) {
    struct { int n; double min, max, sum; } *s = sv;
    if (!s->n || v < s->min) s->min = v;
    if (!s->n || v > s->max) s->max = v;
    s->sum += v;
    s->n++;
}

static int warp_level = -1;           /* forzar fin de nivel (solo prueba) */
static int warp_iters;
static int max_levels = 1000;
static int scenario;

void host_event(const orig_evento_t *e) {
    double t = us();
    if (debug_lag && e->tipo == ORIG_EV_WAIT && dp_host_behind() > 15000)
        printf("  atraso %.2f ms en t=%.3f s (espera %d tipo %d, setcols %d, modo %d)\n",
               dp_host_behind() / 1000.0, t / 1e6, e->a, e->b, setcols, vga_mode);
    switch (e->tipo) {
    case ORIG_EV_SHOW:
        nshow++;
        ref_show();
        break;
    case ORIG_EV_TEXT:
        if (textmode_seen || pre_graf) break;
        ref_text(e->a, e->b, e->texto);
        {
            const char *t = e->texto;
            rcol = e->a;
            rrow = e->b;
            while (*t++)
                if (++rcol > 40) { rcol = 1; rrow++; }
        }
        break;
    case ORIG_EV_RUNERROR:
        if (textmode_seen || pre_graf) break;
        if (e->a == 100) ref_tty("Runtime error 100 at 0000:1570.\r\nRuntime error 100 at 0000:1570.\r\n");
        else if (e->a == 200) ref_tty("Runtime error 200 at 0000:1830.\r\n");
        tap(t / 1000.0 + 3000, 0x45, 100);   /* tecla para volver al CLI */
        break;
    case ORIG_EV_BORRA_PUNTO: ref_punto(e->a, e->b, 0); break;
    case ORIG_EV_BORRA_PUNTO_GROSO: ref_punto(e->a, e->b, 1); break;
    case ORIG_EV_FONDO:
        memcpy(rBACK, rVGA, 64000);
        memcpy(rMID, rBACK, 64000);
        break;
    case ORIG_EV_BORRA_PANTALLAS:
        memset(rBACK, 0, 64000);
        memcpy(rMID, rBACK, 64000);
        memcpy(rVGA, rBACK, 64000);
        armed_gap = 1;
        break;
    case ORIG_EV_LOAD_SCREEN:
        memcpy(rVGA, rscr[e->a], 64000);
        pre_graf = 0;
        armed_gap = 0;
        if (e->a == ORIG_PANTALLA_FIN) nfin++;
        break;
    case ORIG_EV_SETCOL: {
        uint8_t *d = rDAC[(uint8_t)e->a];
        d[0] = e->b & 63; d[1] = e->c & 63; d[2] = e->d & 63;
        break;
    }
    case ORIG_EV_SOUND:
        if (e->a != 100 && t_click_on >= 0) FAIL("sonido durante el clic");
        if (e->a == 100) t_click_on = t;
        if (e->a == 500 && G.conta_sonido == 0) bip_on = t;
        break;
    case ORIG_EV_NOSOUND:
        if (t_click_on >= 0) { stat(&st_click, (t - t_click_on) / 1000.0); t_click_on = -1; }
        if (bip_on >= 0 && G.conta_sonido == 12) stat(&st_bip, (t - bip_on) / 1000.0);
        bip_on = -1;
        break;
    case ORIG_EV_BLOCK: {
        int a0 = an, k, n = e->b;
        nblocks++;
        last_retrace = -1;
        (void)a0;
        /* el bloque se verifica despues, en el log de Paula */
        (void)k; (void)n;
        break;
    }
    case ORIG_EV_TEXTMODE: textmode_seen = 1; break;
    case ORIG_EV_ESPERA_TECLA:
        fin_wait_t = t;
        tap(t / 1000.0 + 1500, 0x54, 80);   /* F5: tambien es tecla */
        if (escape_after_fin) tap(t / 1000.0 + 9000, 0x45, 300);
        break;
    default: break;
    }
    if (e->tipo == ORIG_EV_WAIT && e->b == ORIG_WAIT_RETRACE && vga_mode == DP_MODE_GAME && setcols < 256 && warp_level >= 0 &&
        G.nivel >= (uint8_t)warp_level && ++warp_iters > 30 && nlevels < max_levels) {
        /* PRUEBA: dar el nivel por terminado para recorrer transiciones */
        G.cantidad = 0;
        warp_iters = 0;
        nlevels++;
    }
}

/* Despues de que la plataforma proceso el evento: el reloj marca el final
 * de las esperas y el momento en que el color quedo aplicado. */
static uint8_t prevDAC[256][3];

/* Paleta por defecto del modo 13h (BIOS VGA): 16 EGA, 16 grises, 216 tonos */
static void dac_defecto(uint8_t (*d)[3]) {
    static const uint8_t ega[16][3] = {{0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
        {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};
    static const uint8_t gr[16] = {0x00,0x05,0x08,0x0b,0x0e,0x11,0x14,0x18,0x1c,0x20,0x24,0x28,0x2d,0x32,0x38,0x3f};
    static const uint8_t lv[9][5] = {{0x00,0x10,0x1f,0x2f,0x3f},{0x1f,0x27,0x2f,0x37,0x3f},{0x2d,0x31,0x36,0x3a,0x3f},
        {0x00,0x07,0x0e,0x15,0x1c},{0x0e,0x11,0x15,0x18,0x1c},{0x14,0x16,0x18,0x1a,0x1c},
        {0x00,0x04,0x08,0x0c,0x10},{0x08,0x0a,0x0c,0x0e,0x10},{0x0b,0x0c,0x0d,0x0f,0x10}};
    int i;
    memset(d, 0, 768);
    for (i = 0; i < 16; i++) memcpy(d[i], ega[i], 3);
    for (i = 0; i < 16; i++) d[16 + i][0] = d[16 + i][1] = d[16 + i][2] = gr[i];
    for (i = 0; i < 216; i++) {
        int b = i / 24, h = i % 24, r, g, bl;
        /* rueda: azul->magenta->rojo->amarillo->verde->cian->azul */
        if (h < 4)       { r = h;      g = 0;      bl = 4; }
        else if (h < 8)  { r = 4;      g = 0;      bl = 8 - h; }
        else if (h < 12) { r = 4;      g = h - 8;  bl = 0; }
        else if (h < 16) { r = 16 - h; g = 4;      bl = 0; }
        else if (h < 20) { r = 0;      g = 4;      bl = h - 16; }
        else             { r = 0;      g = 24 - h; bl = 4; }
        d[32 + i][0] = lv[b][r]; d[32 + i][1] = lv[b][g]; d[32 + i][2] = lv[b][bl];
    }
}
void host_event_end(const orig_evento_t *e) {
    double t = us();
    if (getenv("DP_HOST_TRACE") && e->tipo == ORIG_EV_WAIT && e->b == ORIG_WAIT_RETRACE && vga_mode == DP_MODE_GAME) {
        static double last;
        if (t - last > 1e6) {
            int k, n = 0;
            last = t;
            printf("  t=%.2f s puntaje %ld p1 %u,%u d %d,%d p2 %u,%u v %d/%d cant %u teclas", t / 1e6, (long)G.puntaje, G.p1.px, G.p1.py, G.p1.dx, G.p1.dy, G.p2.px, G.p2.py, G.vidas, G.vidas2, G.cantidad);
            for (k = 0; k < 128; k++) if (G.presionada[k]) { printf(" %d", k); n++; }
            printf("%s\n", n ? "" : " -");
        }
    }
    if (e->tipo == ORIG_EV_SETCOL) {
        uint8_t *p = prevDAC[(uint8_t)e->a];
        uint8_t r = e->b & 63, g = e->c & 63, b = e->d & 63;
        int inc = r > p[0] || g > p[1] || b > p[2];
        int dec = !inc && (r < p[0] || g < p[1] || b < p[2]);
        if (inc && armed_gap) {
            armed_gap = 0;
            if (last_dec_t >= 0) stat(&st_gap, (t - last_dec_t) / 1000.0);
        }
        if (dec) last_dec_t = t;
        incs |= inc;
        decs |= dec;
        p[0] = r; p[1] = g; p[2] = b;
        setcols++;
    }
    if (e->tipo == ORIG_EV_WAIT) {
        if (e->b == ORIG_WAIT_RETRACE && setcols >= 256) {
            /* el tipo lo dicen los setcol del paso; el motor lo marca en c */
            int kind = incs && !decs ? 1 : decs && !incs ? -1 : incs ? 0 : fade_kind;
            int want = e->c == ORIG_RETRACE_FADEIN ? 1 : e->c == ORIG_RETRACE_FADEOUT ? -1 : 0;
            if (!want) FAIL("paso de fundido sin marca del motor");
            if (kind == 0) {
                nmixed++;
                if (want > 0 && !first_fadein_done) nmixed_salida++;
                kind = want;
            }
            if (kind != want && want > 0 && !first_fadein_done) { nmixed_salida++; kind = want; }
            if (kind != want) FAIL("paso de fundido %d marcado %d", kind, want);
            /* primer paso de un fundido de salida (sin paso anterior): se
               mide desde el final de la espera previa */
            if (kind < 0 && (last_fade_step < 0 || fade_kind != kind) && last_wait_end >= 0)
                stat(&st_fout1, (t - last_wait_end) / 1000.0);
            if (want > 0) first_fadein_done = 1;
            if (last_fade_step >= 0 && kind != fade_kind) last_fade_step = -1;
            if (debug_lag && last_fade_step >= 0 && kind == fade_kind && fabs(t - last_fade_step - (kind > 0 ? 19400 : 17250)) > 500)
                printf("  paso raro %.3f ms en t=%.3f s kind %d\n", (t - last_fade_step) / 1000.0, t / 1e6, kind);
            if (last_fade_step >= 0 && kind == fade_kind)
                stat(kind > 0 ? (void *)&st_fin : (void *)&st_fout, (t - last_fade_step) / 1000.0);
            fade_kind = kind;
            last_fade_step = t;
            last_retrace = -1;
        } else if (e->b == ORIG_WAIT_RETRACE && vga_mode == DP_MODE_GAME) {
            if (last_retrace >= 0) stat(&st_iter, (t - last_retrace) / 1000.0);
            last_retrace = t;
            last_fade_step = -1;
        } else {
            last_retrace = -1;
            last_fade_step = -1;
        }
        setcols = incs = decs = 0;
        last_wait_end = t;
    }
    if (e->tipo == ORIG_EV_BLOCK || e->tipo == ORIG_EV_ESPERA_TECLA) {
        last_retrace = -1;
        last_wait_end = -1;
    }
}

/* Interprete del copper con el modelo de tiempo calibrado en WinUAE (ver
 * fin_grid en tools/generate_assets.py): 227 cc por linea, el copper lee en
 * ciclos pares, el plano 5 ocupa el par G+6 de cada grupo G = 0x38 + 8n en
 * las lineas 72..271; un MOVE escribe en su segunda lectura (w) y el color se
 * ve desde x = 2w - 129; tras un WAIT la lectura siguiente es el primer par
 * libre >= h + 2.  pal_line[y]: paleta al empezar la fila y; ev: cambios
 * dentro de la fila (x creciente). */
static uint16_t pal_line[200][32];
static int planes_off;
#define MAXEV 12000
static struct { int16_t y, x; uint8_t s; uint16_t v; } ev[MAXEV];
static int nev, lb[200], le[200];
static long cop_free(long a) {
    for (;; a++) {
        long v = a / 227, cc = a % 227;
        if (cc % 2 || cc == 0xe2) continue; /* 0xE2: never a copper slot */
        if (v >= 72 && v < 272 && cc >= 0x3e && cc <= 0xd6 && (cc - 0x38) % 8 == 6) continue;
        return a;
    }
}
static void copper_palettes(void) {
    const uint16_t *c = vga_copper();
    uint16_t cur[32];
    long cp = 0;
    int wrapped = 0, steps = 0, k, y = 0, e = 0;
    memset(cur, 0, sizeof cur);
    nev = 0;
    for (;; c += 2) {
        long f1, f2;
        if (++steps > 20000) { FAIL("lista de copper sin fin"); return; }
        if (c[0] == 0xffff && c[1] == 0xfffe) break;
        f1 = cop_free(cp);
        f2 = cop_free(f1 + 1);
        if (c[0] & 1) {
            long v, h, a;
            if (c[1] != 0xfffe) FAIL("WAIT inesperado %04x %04x", c[0], c[1]);
            v = (c[0] >> 8) + (wrapped ? 256 : 0);
            if (!wrapped && f2 / 227 >= 256)   /* compara 8 bits de VP */
                v += 256;
            h = c[0] & 0xfe;
            if (c[0] == 0xffdf) wrapped = 1;
            a = v * 227 + h;
            /* se cumple en a - 2; un par libre para despertar y lee en el
             * siguiente (medido en WinUAE) */
            if (a - 2 < f2 + 2) FAIL("WAIT ya cumplido (%ld < %ld)", a - 2, f2 + 2);
            cp = cop_free(a - 2) + 1;
            continue;
        }
        cp = f2 + 1;
        if (c[0] >= R_COLOR00 && c[0] < R_COLOR00 + 64) {
            long v = f2 / 227, x = 2 * (f2 % 227) - 129;
            if (nev >= MAXEV) { FAIL("demasiados cambios de color"); return; }
            ev[nev].y = (int16_t)(v - 72);
            ev[nev].x = (int16_t)x;
            if (x >= 320) { ev[nev].y++; ev[nev].x = -1; }
            ev[nev].s = (uint8_t)((c[0] - R_COLOR00) / 2);
            ev[nev].v = c[1] & 0xfff;
            nev++;
        } else if (c[0] == R_BPLCON0) {
            /* 0x0200: planos apagados, toda la imagen es COLOR00 */
            if (c[1] == 0x0200) planes_off = 1;
            else if (c[1] == 0x5200) planes_off = 0;
            else FAIL("BPLCON0");
        } else if ((c[0] == R_BPL1MOD || c[0] == R_BPL2MOD) && c[1] != 160) FAIL("modulos");
    }
    /* paleta al empezar cada fila: cambios con x <= 0 de esa fila o antes */
    for (y = 0; y < 200; y++) {
        while (e < nev && (ev[e].y < y || (ev[e].y == y && ev[e].x <= 0))) {
            cur[ev[e].s] = ev[e].v;
            e++;
        }
        memcpy(pal_line[y], cur, sizeof cur);
        lb[y] = e;
        while (e < nev && ev[e].y == y) {
            cur[ev[e].s] = ev[e].v;
            e++;
        }
        le[y] = e;
    }
    for (k = 0; k < 5; k++) {
        const uint16_t *q = vga_copper() + 4 * k;
        uint32_t want = (uint32_t)(uintptr_t)(vga_buffer(3) + 40 * k);
        if (q[0] != R_BPL1PT + 4 * k || q[2] != R_BPL1PT + 4 * k + 2 || q[3] != (uint16_t)want)
            FAIL("punteros de planos");
    }
}

static uint16_t q12(const uint8_t *d) {
    return (uint16_t)((((d[0] * 15 + 31) / 63) << 8) | (((d[1] * 15 + 31) / 63) << 4) | ((d[2] * 15 + 31) / 63));
}

/* Cartel de FSPRITE3: modelo propio desde PACMAN.EXE (DS 0x810, +6, XOR
 * 0xFF, 80x25 caracter+atributo), fuente 8x8 y colores del modo texto. */
static uint8_t egg_ref[4000];
static int egg_frames, egg_on_frames, egg_off_frames;
static void egg_load(void) {
    FILE *f = fopen("reference/dpacman/PACMAN.EXE", "rb");
    static uint8_t exe[65536];
    size_t n;
    int i;
    if (!f) { printf("falta PACMAN.EXE\n"); exit(2); }
    n = fread(exe, 1, sizeof exe, f);
    fclose(f);
    {
        size_t base = (size_t)(exe[8] | exe[9] << 8) * 16 + 0x8100 + 6;
        if (base + 4000 > n) exit(2);
        for (i = 0; i < 4000; i++) egg_ref[i] = (uint8_t)~exe[base + i];
    }
}
static void egg_check(void) {
    static const uint16_t cga[16] = {0x000,0x00a,0x0a0,0x0aa,0xa00,0xa0a,0xa50,0xaaa,
                                     0x555,0x55f,0x5f5,0x5ff,0xf55,0xf5f,0xff5,0xfff};
    const uint16_t *c = vga_copper();
    const uint8_t *bm = vga_buffer(0);
    uint16_t col[32];
    int k, y, x, bad_on = 0, bad_off = 0, steps = 0;
    memset(col, 0, sizeof col);
    for (;; c += 2) {
        if (++steps > 200) { FAIL("copper del cartel sin fin"); return; }
        if (c[0] == 0xffff && c[1] == 0xfffe) break;
        if (c[0] & 1) { FAIL("WAIT en el cartel"); continue; }
        if (c[0] >= R_COLOR00 && c[0] < R_COLOR00 + 64) col[(c[0] - R_COLOR00) / 2] = c[1] & 0xfff;
        else if (c[0] == R_BPLCON0 && c[1] != 0xc200) FAIL("BPLCON0 del cartel");
        else if ((c[0] == R_BPL1MOD || c[0] == R_BPL2MOD) && c[1] != 240) FAIL("modulos del cartel");
        else if (c[0] == R_DDFSTRT && c[1] != 0x3c) FAIL("DDFSTRT del cartel");
        else if (c[0] == R_DDFSTOP && c[1] != 0xd4) FAIL("DDFSTOP del cartel");
    }
    for (k = 0; k < 4; k++) {
        const uint16_t *q = vga_copper() + 4 * k;
        if (q[3] != (uint16_t)(uint32_t)(uintptr_t)(bm + 80 * k)) FAIL("planos del cartel");
    }
    for (y = 0; y < 200; y++)
        for (x = 0; x < 640; x++) {
            int s = 0, p, cell = (y / 8) * 80 + x / 8, ch = egg_ref[cell * 2], at = egg_ref[cell * 2 + 1];
            int on = (rfont[ch * 8 + (y & 7)] >> (7 - (x & 7))) & 1;
            uint16_t fg = cga[at & 15], bg = cga[(at >> 4) & 7], want_on, want_off;
            for (p = 0; p < 4; p++) s |= ((bm[y * 320 + p * 80 + (x >> 3)] >> (7 - (x & 7))) & 1) << p;
            want_on = on ? fg : bg;
            want_off = (at & 0x80) ? bg : want_on;
            if (cell == 23 * 80 && (y & 7) >= 6 && col[s] == fg) continue;   /* cursor */
            if (col[s] != want_on) bad_on++;
            if (col[s] != want_off) bad_off++;
        }
    egg_frames++;
    if (!bad_on) egg_on_frames++;
    else if (!bad_off) egg_off_frames++;
    else FAIL("cartel: %d pixeles distintos", bad_on < bad_off ? bad_on : bad_off);
}

void host_after_flush(void) {
    const uint8_t *disp = vga_buffer(3);
    int y, x, bad = 0, firstx = -1, firsty = -1;
    long exact = 0;
    nflush++;
    if (vga_mode == DP_MODE_EGG) { egg_check(); return; }
    copper_palettes();
    for (y = 0; y < 200; y++) {
        const uint8_t *row = disp + y * 200;
        uint16_t pl[32];
        int e = lb[y];
        memcpy(pl, pal_line[y], sizeof pl);
        for (x = 0; x < 320; x++) {
            int bit = 7 - (x & 7), s = 0, p;
            while (e < le[y] && ev[e].x <= x) { pl[ev[e].s] = ev[e].v; e++; }
            for (p = 0; p < 5 && !planes_off; p++) s |= ((row[p * 40 + (x >> 3)] >> bit) & 1) << p;
            if (pl[s] == q12(rDAC[rVGA[y * 320 + x]])) exact++;
            else if (!bad++) { firstx = x; firsty = y; }
        }
    }
    if (vga_mode == DP_MODE_FIN) {
        nfin_flush++;
        fin_exact += exact;
        fin_total += 64000;
    } else if (bad) {
        int s = 0, p, bit = 7 - (firstx & 7);
        for (p = 0; p < 5; p++) s |= ((disp[firsty * 200 + p * 40 + (firstx >> 3)] >> bit) & 1) << p;
        FAIL("flush %d modo %d: %d pixeles distintos, primero (%d,%d) idx %d dac %03x amiga slot %d %03x",
             nflush, vga_mode, bad, firstx, firsty, rVGA[firsty * 320 + firstx],
             q12(rDAC[rVGA[firsty * 320 + firstx]]), s, pal_line[firsty][s]);
    }
}

/* ------------------------------------------------------------------ */
/* Verificacion del log de Paula: barridos y clic                      */

static uint16_t per_of(uint16_t hz) {
    uint16_t div = (uint16_t)(1193181UL / hz);
    uint32_t p = ((uint32_t)div * 48704UL + 16384UL) >> 15;
    return (uint16_t)(p > 65535 ? 65535 : p < 124 ? 124 : p);
}

static void check_audio(void) {
    int i = 0, blocks_ok = 0;
    while (i < an) {
        /* un barrido: periodos del bloque en orden y 1,05 ms por paso */
        int b;
        for (b = 0; b < 2; b++) {
            int n = orig_bloque_pasos((uint8_t)b), k, j = i;
            if (!(alog[j].on && alog[j].per == per_of(orig_bloque_frecuencia((uint8_t)b, 0)))) continue;
            for (k = 0; k < n && j < an; k++, j++)
                if (!alog[j].on || alog[j].per != per_of(orig_bloque_frecuencia((uint8_t)b, (uint16_t)k))) break;
            if (k == n && j < an && !alog[j].on) {
                double dur = (alog[j].t - alog[i].t) / 1000.0;
                stat(&st_block, dur / n);
                blocks_ok++;
                i = j;
                break;
            }
        }
        i++;
    }
    if (blocks_ok != nblocks) FAIL("barridos en Paula %d, eventos %d", blocks_ok, nblocks);
}

/* media dentro de tol; cada muestra dentro de jit (se mide al volver de la
 * espera: un flush del borrado vertical puede correrla algo mas de 1 ms) */
static void report(const char *name, void *sv, double want, double tol, double jit) {
    struct { int n; double min, max, sum; } *s = sv;
    if (!s->n) { printf("  %-28s sin muestras\n", name); return; }
    printf("  %-28s n=%-5d media %8.3f  min %8.3f  max %8.3f  (esperado %.3f)\n", name, s->n,
           s->sum / s->n, s->min, s->max, want);
    if (want > 0 && (fabs(s->sum / s->n - want) > tol || s->min < want - jit || s->max > want + jit))
        FAIL("%s fuera de tolerancia", name);
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv) {
    const char *args = "\n";
    int sc = argc > 1 ? atoi(argv[1]) : 0;
    int ret;
    char argbuf[64];
    scenario = sc;
    debug_lag = getenv("DP_DEBUG_LAG") != 0;
    limit_cc = (uint64_t)3546895 * 900;
    ref_init();
    dac_defecto(rDAC);
    dac_defecto(prevDAC);
    switch (sc) {
    case 0:   /* portada, F1, jugar con flechas, keypad y joystick, Esc, game over, salir */
        tap(2500, 0x50, 120);                          /* F1 */
        /* el pacman arranca en el pasillo vacio que rodea la casa de los
           fantasmas: arriba hasta la fila 9 y a la izquierda sale a los puntos */
        key_at(7000, 0x4c, 1); key_at(7000, 0x4f, 1);  /* arriba + izquierda */
        key_at(12000, 0x4c, 0);
        key_at(12000, 0x1e, 1); key_at(15000, 0x1e, 0);/* keypad 2: abajo */
        key_at(15000, 0x4f, 0);
        joy_at(15000, 0, 1); joy_at(18000, 0, 0);      /* joystick: arriba */
        key_at(18000, 0x2d, 1); key_at(21000, 0x2d, 0);/* keypad 4: izquierda */
        joy_at(21000, 0, 8); joy_at(24000, 0, 0);      /* joystick: derecha */
        key_at(24000, 0x4d, 1); key_at(27000, 0x4d, 0);/* abajo */
        tap(30000, 0x45, 200);                         /* Esc: termina la partida */
        tap(40000, 0x45, 200);                         /* Esc en el menu: sale */
        break;
    case 1:   /* dos jugadores competitivo, niveles forzados, game over por Esc */
        tap(2500, 0x52, 120);                       /* F3 */
        warp_level = 1; max_levels = 3;
        key_at(5000, 0x4f, 1); key_at(9000, 0x4f, 0);
        key_at(5000, 0x20, 1); key_at(9000, 0x20, 0); /* A */
        tap(45000, 0x45, 200);
        tap(56000, 0x45, 200);
        break;
    case 2:   /* test 100: se fuerza el fin del nivel 100 -> FIN.VGA; F5 sale */
        args = "test\n"; stdin_text = "100\n";
        tap(2500, 0x51, 120);                       /* F2 */
        warp_level = 100; max_levels = 1;
        escape_after_fin = 1;
        break;
    case 3: args = "test 5\n"; stdin_text = "0\n"; tap(2500, 0x50, 100); break;  /* paramstr(2) se ignora: error 200 */
    case 4: args = "test\n"; stdin_text = "  \n101\n"; tap(2500, 0x50, 100); break;  /* error 100 */
    case 5: args = "test 7\n"; stdin_text = "abc\n"; break;     /* error 106 */
    case 6: args = "cheat\n"; tap(2500, 0x50, 100); tap(12000, 0x45, 100); tap(22000, 0x45, 100); break;
    case 7:   /* cartel de FSPRITE3: Shift izq+der, Ctrl, Alt, Bloq Mayus, Bloq Num
                 (prendido de entrada) y Bloq Despl (')' del teclado numerico) */
        egg_load();
        tap(2500, 0x50, 100);
        key_at(6000, 0x60, 1); key_at(6000, 0x61, 1); key_at(6000, 0x63, 1);
        key_at(6000, 0x64, 1); key_at(6000, 0x62, 1);
        tap(6200, 0x5a, 80);             /* Bloq Num: se apaga... */
        tap(6600, 0x5a, 80);             /* ...y se prende */
        tap(7000, 0x5b, 80);             /* Bloq Despl */
        tap(9500, 0x40, 80);             /* tecla: vuelve al CLI */
        break;
    default: printf("escenario?\n"); return 2;
    }
    snprintf(argbuf, sizeof argbuf, "%s", args);
    dp_arg_ptr = argbuf;
    dp_arg_len = (uint32_t)strlen(argbuf);
    ret = dp_amiga_main();
    conbuf[conn] = 0;
    check_audio();
    printf("puntaje %ld / %ld, nivel %d\n", (long)G.puntaje, (long)G.puntaje2, G.nivel);
    printf("escenario %d: retorno %d, %.1f s simulados, %d flushes, %u blits, %d shows, consola: %s",
           sc, ret, us() / 1e6, nflush, blits, nshow, conbuf);
    if (conn && conbuf[conn - 1] != '\n') printf("\n");
    printf("  atraso maximo %.2f ms, reanclajes %u\n", dp_host_lag_max / 1000.0, dp_host_resyncs);
    report("iteracion main_loop2 (ms)", &st_iter, 13.5, 0.05, 1.5);
    report("paso de fadein (ms)", &st_fin, 19.4, 0.05, 1.5);
    report("paso de fade out (ms)", &st_fout, 17.25, 0.05, 1.5);
    report("1er paso de fade out (ms)", &st_fout1, 17.25, 0.2, 1.5);
    report("clic sound(100) (ms)", &st_click, 3.0, 0.05, 0.1);
    report("pulso alto del clic en Paula", &st_pulse, 3.0, 0.1, 0.2);
    printf("  pasos de fundido mixtos: %d (en el 1er fadein, desde la paleta por defecto: %d)\n", nmixed, nmixed_salida);
    report("bip (ms)", &st_bip, 162.0, 0.3, 1.5);
    report("negro antes del fadein (ms)", &st_gap, 700.0, 1.0, 2.0);
    report("paso de barrido (ms)", &st_block, 1.05, 0.005, 0.01);
    if (nfin_flush)
        printf("  FIN.VGA: %.2f%% de pixeles exactos en %d cuadros\n", 100.0 * fin_exact / fin_total, nfin_flush);
    switch (sc) {
    case 0: case 6:
        if (ret != 0 || !strstr(conbuf, "Ahhh!!! DOS Again!...\n")) FAIL("salida normal");
        break;
    case 1:
        if (ret != 0 || nlevels < 3) FAIL("niveles forzados %d", nlevels);
        if (st_gap.n < 2 || st_gap.min < 699.9 || st_gap.max > 760) FAIL("negro entre niveles");
        break;
    case 2:
        if (ret != 0 || nfin != 1 || !nfin_flush) FAIL("pantalla final");
        if (fin_total && 100.0 * fin_exact / fin_total < 95.0) FAIL("FIN por debajo del 95%%");
        break;
    case 3: if (ret != 5 || !strstr(conbuf, "Nivel inicial:Runtime error 200 at 0000:1830.\n")) FAIL("error 200"); break;
    case 4: if (ret != 5 || !strstr(conbuf, "Nivel inicial:Runtime error 100 at 0000:1570.\nRuntime error 100 at 0000:1570.\n")) FAIL("error 100"); break;
    case 5: if (ret != 5 || !strstr(conbuf, "Nivel inicial:Runtime error 106 at 0000:3A91.\n")) FAIL("error 106"); break;
    case 7:
        printf("  cartel: %d cuadros (%d con parpadeo visible, %d apagado)\n", egg_frames, egg_on_frames, egg_off_frames);
        if (ret != 1 || (conn && strcmp(conbuf, "\f")) || egg_frames < 50 || !egg_on_frames || !egg_off_frames) FAIL("cartel de FSPRITE3");
        break;
    }
    printf(fails ? "RESULTADO: FALLA (%d)\n" : "RESULTADO: OK\n", fails);
    return fails ? 1 : 0;
}
