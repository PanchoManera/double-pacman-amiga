/* GPL-2.0-or-later.  Double Pacman (c) 1994 Mauro Cifuentes; port Amiga.
 * VGA 320x200x256 del original emulada sobre 5 planos OCS intercalados.
 * Ver vga.h.  Toda la logica de FSPRITE3 sale del desensamblado de
 * PACMAN.EXE (segmento FSPRITE3, Show en 0501:1106):
 *   1) dibujo en MID de cada onscreen[k] con on (k = 0..os-1), color 0
 *      transparente; recorte solo si x+w>319, y+h>199, x<0 o y<0;
 *   2) copia MID -> VGA de cada k (sin mirar on) cuyo y div 20 este en 0..9,
 *      ancho completo w (las filas son lineales: lo que pasa de x=319 cae al
 *      principio de la fila siguiente);
 *   3) copia BACK -> MID de cada k.
 * Los rectangulos fuera de pantalla se copian en (1,1), como el original. */
#include "vga.h"
#include "hw.h"
#include "orig_core.h"
#include "dpac_assets.h"

uint8_t vga_dac[256][3];
uint16_t vga_dac12[256];
uint8_t vga_mode;

/* VGA logica, MID, BACK y la visible.  +64 bytes: el blitter de un sprite en
 * x>=304 reescribe (con el mismo valor) la palabra siguiente a la fila. */
static uint8_t scr[4][DP_SCREEN + 64] DP_CHIP_BSS __attribute__((aligned(4)));
#define VGA scr[0]
#define MID scr[1]
#define BACK scr[2]
#define DISP scr[3]

/* Copper: cabecera + 32 colores + franja de la fruta.  Una sola lista; se
 * reescribe solo en el borrado vertical.  FIN usa dos listas propias en
 * MID y BACK (ver fin_build). */
#define COP_WORDS (2 * (20 + 32 + 2 + 2 * 8 + 2) + 8)
static uint16_t cop[COP_WORDS] DP_CHIP_BSS __attribute__((aligned(4)));
static uint16_t *cur_cop = cop;        /* lista que tiene COP1LC          */

static uint8_t q4[64];
static uint8_t pal_dirty, full_dirty, ndirty;
static uint8_t scr_dark, disp_stale;   /* ver pal_dark */
static uint8_t tty_on;                 /* slot DP_TTY_SLOT = indice 15 */
#define DP_TTY_SLOT 29
#define MAXDIRTY 40
static struct { int16_t x, y, w, h; } dirty[MAXDIRTY];

/* Franja de la fruta (lineas 99..111 del modo juego) */
#define BAND_Y0 99
#define BAND_Y1 111
static uint32_t band_used;              /* slots presentes en BACK en la franja */
static uint8_t band_gen;
static uint8_t band_n, band_slot[8], band_idx[8];
static int16_t fruit_num = -1;
static uint8_t fruit_gen, fruit_p2;
static uint16_t fruit_blk[2 * (13 * 5 + 1)] DP_CHIP_BSS;   /* fuente del blitter */

/* ------------------------------------------------------------------ */
/* Blitter                                                             */

static void bl_wait(void) {
#ifndef DP_HOST
    /* HRM: la primera lectura de DMACONR tras BLTSIZE puede ser vieja. */
    (void)HW_R(R_DMACONR);
    while (HW_R(R_DMACONR) & 0x4000) {
    }
#endif
}

/* Rectangulo alineado a pixel, mismas coordenadas en origen y destino.
 * D = B donde la mascara A (BLTADAT con FWM/LWM) es 1, C en el resto. */
static void bl_rect(uint8_t *dst, const uint8_t *src, uint16_t x, uint16_t y,
                    uint16_t w, uint16_t h) {
    uint16_t x0 = x >> 4, x1 = (uint16_t)(x + w - 1) >> 4;
    uint16_t words = (uint16_t)(x1 - x0 + 1);
    uint16_t off = (uint16_t)(y * DP_ROW + x0 * 2u);
    uint16_t mod = (uint16_t)(40u - 2u * words);
    bl_wait();
    HW_W(R_BLTCON0, 0x07ca);
    HW_W(R_BLTCON1, 0);
    HW_W(R_BLTAFWM, 0xffffu >> (x & 15));
    HW_W(R_BLTALWM, (uint16_t)(0xffffu << (15 - ((x + w - 1) & 15))));
    HW_W(R_BLTADAT, 0xffff);
    HW_W(R_BLTBMOD, mod);
    HW_W(R_BLTCMOD, mod);
    HW_W(R_BLTDMOD, mod);
    HW_PTR(R_BLTBPT, src + off);
    HW_PTR(R_BLTCPT, dst + off);
    HW_PTR(R_BLTDPT, dst + off);
    HW_W(R_BLTSIZE, (uint16_t)(((uint16_t)(h * 5u) << 6) | words));
}

static void bl_full(uint8_t *dst, const uint8_t *src) {
    bl_wait();
    HW_W(R_BLTCON0, src ? 0x09f0 : 0x0100);
    HW_W(R_BLTCON1, 0);
    HW_W(R_BLTAFWM, 0xffff);
    HW_W(R_BLTALWM, 0xffff);
    HW_W(R_BLTAMOD, 0);
    HW_W(R_BLTDMOD, 0);
    if (src)
        HW_PTR(R_BLTAPT, src);
    HW_PTR(R_BLTDPT, dst);
    HW_W(R_BLTSIZE, (uint16_t)((1000u << 6) | 20u));
}

/* Sprite sin recorte: mascara (A) y datos (B) de una palabra por fila de
 * plano, con una palabra de relleno; blit de 2 palabras con modulo -2. */
static void bl_sprite(uint8_t *dst, const uint16_t *a, const uint16_t *b,
                      uint16_t x, uint16_t y, uint16_t h) {
    uint16_t s = x & 15;
    uint16_t off = (uint16_t)(y * DP_ROW + (x >> 4) * 2u);
    bl_wait();
    /* La primera palabra de la primera fila recibe, por el desplazamiento,
     * los bits del dato "viejo" de A y B: el que dejo el blit anterior
     * (bl_rect deja A en 0xffff).  Se los pone en 0: fuera del sprite no
     * se toca nada, como en FSPRITE3. */
    HW_W(R_BLTADAT, 0);
    HW_W(R_BLTBDAT, 0);
    HW_W(R_BLTCON0, (uint16_t)((s << 12) | 0x0fca));
    HW_W(R_BLTCON1, (uint16_t)(s << 12));
    HW_W(R_BLTAFWM, 0xffff);
    HW_W(R_BLTALWM, 0);
    HW_W(R_BLTAMOD, (uint16_t)-2);
    HW_W(R_BLTBMOD, (uint16_t)-2);
    HW_W(R_BLTCMOD, 36);
    HW_W(R_BLTDMOD, 36);
    HW_PTR(R_BLTAPT, a);
    HW_PTR(R_BLTBPT, b);
    HW_PTR(R_BLTCPT, dst + off);
    HW_PTR(R_BLTDPT, dst + off);
    HW_W(R_BLTSIZE, (uint16_t)(((uint16_t)(h * 5u) << 6) | 2u));
}

static void put_px(uint8_t *buf, uint16_t x, uint16_t y, uint8_t v) {
    uint8_t *p = buf + (uint16_t)(y * DP_ROW) + (x >> 3);
    uint8_t m = (uint8_t)(0x80u >> (x & 7));
    uint8_t pl;
    for (pl = 0; pl < 5; pl++, p += 40) {
        if (v & (1u << pl))
            *p |= m;
        else
            *p &= (uint8_t)~m;
    }
}

/* ------------------------------------------------------------------ */
/* Sprites                                                             */

/* FIN: listas de copper en MID y BACK (ahi no se dibuja mientras se ve
 * FIN.VGA).  fin_built: bit b = la lista b ya tiene su esqueleto.  fin_live:
 * el copper puede estar leyendo una de ellas (hasta el proximo cuadro). */
#define FIN_HDR 52                      /* 19 registros + 32 colores + WAIT */
static uint8_t fin_built, fin_live, fin_cur, fin_wait, fin_frame, commit_pending;
#define FIN_LIST(b) ((uint16_t *)(void *)((b) ? BACK : MID))
static void cop_build(void);

/* COP1LC se escribe con un move.l (dos ciclos de palabra).  Si el reinicio
 * del copper al comienzo del cuadro cae entre los dos, arranca de una
 * direccion mezclada.  Se evita escribiendo lejos de la linea 0. */
static void cop1_set(const void *p) {
#ifndef DP_HOST
    while (hw_line() >= 309) {}
#endif
    HW_PTR(R_COP1LC, p);
}

/* Antes de tocar MID o BACK: que el copper deje las listas de FIN. */
static void fin_release(void) {
    if (!fin_live)
        return;
    fin_live = 0;
    fin_built = 0;
    cop_build();
    cur_cop = cop;
    cop1_set(cop);
    HW_W(R_COPJMP1, 0);
}

/* Camino rapido de Show (ver vga_show).  mid_eq_back: MID es igual a BACK
 * en toda la pantalla.  off_ok: la VGA ya es igual a BACK en el rectangulo
 * de la entrada apagada off_k (num, x, y) y nada lo toco despues. */
static uint8_t mid_eq_back, off_ok, off_k;
static int16_t off_num, off_x, off_y;

static void mark(int16_t x, int16_t y, int16_t w, int16_t h) {
    if (full_dirty)
        return;
    if (ndirty >= MAXDIRTY) {
        full_dirty = 1;
        return;
    }
    dirty[ndirty].x = x;
    dirty[ndirty].y = y;
    dirty[ndirty].w = w;
    dirty[ndirty].h = h;
    ndirty++;
}

static uint16_t dist6(const uint8_t *a, const uint8_t *b) {
    int16_t d0 = (int16_t)a[0] - b[0], d1 = (int16_t)a[1] - b[1], d2 = (int16_t)a[2] - b[2];
    return (uint16_t)(d0 * d0 + d1 * d1 + d2 * d2);
}

/* Slots de la franja para la fruta 'num' (94..98) y bloques de blitter. */
static const uint16_t *fruit_block(int16_t num) {
    uint8_t p2 = (uint8_t)(G.vidas2 > 0 || G.onscreen[5].on);
    const uint8_t *px = dp_fruit_pix + (uint16_t)(num - 94) * 195u;
    uint32_t busy;
    uint8_t y, x, pl, k;
    if (num == fruit_num && fruit_gen == band_gen && fruit_p2 == p2)
        return fruit_blk;
    busy = band_used | DP_ACTOR_MASK | (p2 ? DP_P2_MASK : 0) | 1u;
    /* los slots base que usa la propia fruta tampoco se pueden prestar */
    for (k = 0; k < 195; k++)
        if (px[k] && dp_game_slot_of[px[k]] != 255)
            busy |= 1UL << dp_game_slot_of[px[k]];
    band_n = 0;
    for (y = 0; y < 13; y++) {
        uint16_t m = 0, d[5] = {0, 0, 0, 0, 0};
        for (x = 0; x < 15; x++) {
            uint8_t idx = px[y * 15 + x], s;
            if (!idx)
                continue;
            s = dp_game_slot_of[idx];
            if (s == 255) {
                for (k = 0; k < band_n && band_idx[k] != idx; k++) {
                }
                if (k == band_n) {
                    uint8_t f;
                    for (f = 1; f < 32 && (busy & (1UL << f)); f++) {
                    }
                    if (f < 32 && band_n < 8) {
                        band_slot[band_n] = f;
                        band_idx[band_n++] = idx;
                        busy |= 1UL << f;
                    } else {
                        /* No pasa con los 100 niveles (generate_assets.py
                         * lo verifica): color base mas parecido. */
                        uint8_t best = 0, b;
                        uint16_t bd = 0xffff;
                        for (b = 1; b < DP_GAME_SLOTS; b++) {
                            uint16_t dd = dist6(dp_col_pacman + 3u * dp_game_rep[b],
                                                dp_col_pacman + 3u * idx);
                            if (dd < bd) {
                                bd = dd;
                                best = b;
                            }
                        }
                        s = best;
                        goto have;
                    }
                }
                s = band_slot[k];
            }
        have:
            m |= (uint16_t)(0x8000u >> x);
            for (pl = 0; pl < 5; pl++)
                if (s & (1u << pl))
                    d[pl] |= (uint16_t)(0x8000u >> x);
        }
        for (pl = 0; pl < 5; pl++) {
            fruit_blk[y * 5 + pl] = m;
            fruit_blk[66 + y * 5 + pl] = d[pl];
        }
    }
    fruit_blk[65] = 0;
    fruit_blk[131] = 0;
    fruit_num = num;
    fruit_gen = band_gen;
    fruit_p2 = p2;
    pal_dirty = 1;
    return fruit_blk;
}

static void draw(int16_t num, int16_t x, int16_t y) {
    const dp_spr_t *sp;
    const uint16_t *a, *b;
    int16_t w, h, vw, vh, sx = 0, sy = 0, i, j;
    if (num < 0 || num >= 108)
        return;
    sp = &dp_spr[num];
    w = sp->w;
    h = sp->h;
    if (sp->off == DP_SPR_FRUIT) {
        a = fruit_block(num);
        b = a + 66;
    } else {
        a = dp_spr_words + sp->off;
        b = a + (uint16_t)(h * 5 + 1);
    }
    if (!(x + w > 319 || y + h > 199 || x < 0 || y < 0)) {
        bl_sprite(MID, a, b, (uint16_t)x, (uint16_t)y, (uint16_t)h);
        return;
    }
    /* Ruta con recorte de FSPRITE3 */
    if (x >= 319 || y >= 199 || x + w <= 0 || y + h <= 0)
        return;
    vw = w;
    vh = h;
    if (x + w > 319)
        vw = (int16_t)(320 - x);
    if (y + h > 199)
        vh = (int16_t)(200 - y);
    if (x < 0) {
        vw = (int16_t)(x + w);
        sx = (int16_t)-x;
    }
    if (y < 0) {
        vh = (int16_t)(y + h);
        sy = (int16_t)-y;
    }
    bl_wait();
    for (j = 0; j < vh; j++) {
        uint16_t r = (uint16_t)((sy + j) * 5);
        for (i = 0; i < vw; i++) {
            uint16_t bit = (uint16_t)(0x8000u >> (sx + i));
            uint8_t v = 0, pl;
            if (!(a[r] & bit))
                continue;
            for (pl = 0; pl < 5; pl++)
                if (b[r + pl] & bit)
                    v |= (uint8_t)(1u << pl);
            put_px(MID, (uint16_t)((x < 0 ? 0 : x) + i), (uint16_t)((y < 0 ? 0 : y) + j), v);
        }
    }
}

/* Copia lineal de FSPRITE3: ch filas de w bytes desde (cx,cy) con paso 320.
 * Lo que pasa de x=319 sigue en la fila siguiente; lo que pasa de la fila
 * 199 cae fuera de los 64000 bytes visibles. */
static void lin_copy(uint8_t *dst, const uint8_t *src, int16_t cx, int16_t cy,
                     int16_t w, int16_t ch, uint8_t to_vga) {
    int16_t rows = ch, w1 = w;
    if (ch <= 0 || w <= 0)
        return;
    if (cy + rows > 200)
        rows = (int16_t)(200 - cy);
    if (cx + w > 320)
        w1 = (int16_t)(320 - cx);
    if (rows > 0) {
        bl_rect(dst, src, (uint16_t)cx, (uint16_t)cy, (uint16_t)w1, (uint16_t)rows);
        if (to_vga)
            mark(cx, cy, w1, rows);
    }
    if (w1 < w) {
        int16_t r2 = ch;
        if (cy + 1 + r2 > 200)
            r2 = (int16_t)(200 - cy - 1);
        if (r2 > 0) {
            bl_rect(dst, src, 0, (uint16_t)(cy + 1), (uint16_t)(w - w1), (uint16_t)r2);
            if (to_vga)
                mark(0, (int16_t)(cy + 1), (int16_t)(w - w1), r2);
        }
    }
}

static uint8_t overlap(int16_t ax, int16_t ay, int16_t aw, int16_t ah,
                       int16_t bx, int16_t by, int16_t bw, int16_t bh) {
    return (uint8_t)(ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah);
}

/* Show cuando MID == BACK, ningun sprite se recorta, todos estan en las
 * franjas 0..9 y los rectangulos no se pisan: el resultado de los tres
 * pasos de FSPRITE3 es VGA[r] = BACK[r] con el sprite encima (encendidos) o
 * VGA[r] = BACK[r] (apagados), y MID sigue igual a BACK.  Es lo que hace
 * Dibuja_laberinto 560 veces por nivel: aca cuesta 1 blit por baldosa en vez
 * de 5 (2 blits; la copia del apagado se saltea si su zona sigue limpia).
 * Devuelve 0 si no se puede (y no toca nada). */
static uint8_t show_fast(int16_t os) {
    int16_t k, j;
    if (!mid_eq_back)
        return 0;
    for (k = 0; k < os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        int16_t w, h;
        if (o->num < 0 || o->num >= 108)
            return 0;
        w = dp_spr[o->num].w;
        h = dp_spr[o->num].h;
        if (o->x + w > 319 || o->y + h > 199 || o->x < 0 || o->y < 0)
            return 0;
        for (j = 0; j < k; j++) {
            const orig_onscreen_t *q = &G.onscreen[j];
            if (overlap(o->x, o->y, w, h, q->x, q->y, dp_spr[q->num].w, dp_spr[q->num].h))
                return 0;
        }
    }
    for (k = 0; k < os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        const dp_spr_t *sp = &dp_spr[o->num];
        if (o->on) {
            const uint16_t *a, *b;
            if (sp->off == DP_SPR_FRUIT) {
                a = fruit_block(o->num);
                b = a + 66;
            } else {
                a = dp_spr_words + sp->off;
                b = a + (uint16_t)(sp->h * 5 + 1);
            }
            /* el blit del sprite toca 32 pixeles de ancho: fuera del sprite
             * deja lo que hay (C = D), asi que primero el rectangulo */
            bl_rect(VGA, BACK, (uint16_t)o->x, (uint16_t)o->y, (uint16_t)sp->w, (uint16_t)sp->h);
            bl_sprite(VGA, a, b, (uint16_t)o->x, (uint16_t)o->y, (uint16_t)sp->h);
            mark(o->x, o->y, sp->w, sp->h);
            if (off_ok && overlap(o->x, o->y, sp->w, sp->h, off_x, off_y,
                                  dp_spr[off_num].w, dp_spr[off_num].h))
                off_ok = 0;
        } else if (!(off_ok && off_k == k && off_num == o->num && off_x == o->x &&
                     off_y == o->y)) {
            bl_rect(VGA, BACK, (uint16_t)o->x, (uint16_t)o->y, (uint16_t)sp->w, (uint16_t)sp->h);
            mark(o->x, o->y, sp->w, sp->h);
            off_ok = 1;
            off_k = (uint8_t)k;
            off_num = o->num;
            off_x = o->x;
            off_y = o->y;
        }
    }
    return 1;
}

void vga_show(void) {
    fin_release();
    int16_t k, os = G.os;
    if (os > 8)
        os = 8;
    if (show_fast(os))
        return;
    off_ok = 0;
    for (k = 0; k < os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        if (o->on && o->num >= 0 && o->num < 108) {
            int16_t w = dp_spr[o->num].w, h = dp_spr[o->num].h;
            if (o->x + w > 319 || o->y + h > 199 || o->x < 0 || o->y < 0)
                mid_eq_back = 0;        /* recortado: la restauracion no lo cubre todo */
        }
    }
    for (k = 0; k < os; k++)
        if (G.onscreen[k].on)
            draw(G.onscreen[k].num, G.onscreen[k].x, G.onscreen[k].y);
    for (k = 0; k < os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        int16_t x = o->x, y = o->y, w, h, ch, cx, cy, band;
        if (o->num < 0 || o->num >= 108)
            continue;
        band = (int16_t)(y / 20);           /* idiv: trunca hacia 0 */
        if (band < 0 || band > 9)
            continue;
        w = dp_spr[o->num].w;
        h = dp_spr[o->num].h;
        cx = x;
        cy = y;
        ch = h;
        if (y + h > 199)
            ch = (int16_t)(200 - y);
        if (y + h < 0)
            ch = (int16_t)-(y + h);
        if (x >= 319 || y >= 199 || x + w < 0 || y + h < 0) {
            cx = 1;
            cy = 1;
            ch = h;
        }
        if (cx < 0)
            cx = 0;
        if (cy < 0)
            cy = 0;
        lin_copy(VGA, MID, cx, cy, w, ch, 1);
    }
    for (k = 0; k < os; k++) {
        const orig_onscreen_t *o = &G.onscreen[k];
        int16_t x = o->x, y = o->y, w, h, ch, cx, cy;
        if (o->num < 0 || o->num >= 108)
            continue;
        w = dp_spr[o->num].w;
        h = dp_spr[o->num].h;
        cx = x;
        cy = y;
        ch = h;
        if (y + h > 199)
            ch = (int16_t)(200 - y);
        if (y + h < 0)
            ch = (int16_t)-(y + h);
        if (x >= 319 || y >= 199 || x + w < 0 || y + h < 0) {
            cx = 1;
            cy = 1;
            ch = h;
        }
        if (x < 0)
            cx = 0;
        if (y < 0)
            cy = 0;
        lin_copy(MID, BACK, cx, cy, w, ch, 0);
    }
}

/* Slots que usa BACK en la franja de la fruta (se llama tras fondo). */
static void scan_band(void) {
    uint32_t used = 1;
    uint16_t y, xb;
    uint8_t bit;
    bl_wait();
    for (y = BAND_Y0; y <= BAND_Y1; y++) {
        const uint8_t *r = BACK + (uint16_t)(y * DP_ROW);
        for (xb = 0; xb < 40; xb++) {
            uint8_t p0 = r[xb], p1 = r[xb + 40], p2 = r[xb + 80], p3 = r[xb + 120],
                    p4 = r[xb + 160];
            if (!(p0 | p1 | p2 | p3 | p4))
                continue;
            for (bit = 0; bit < 8; bit++) {
                uint8_t v = (uint8_t)((p0 >> bit & 1) | (p1 >> bit & 1) << 1 |
                                      (p2 >> bit & 1) << 2 | (p3 >> bit & 1) << 3 |
                                      (p4 >> bit & 1) << 4);
                used |= 1UL << v;
            }
        }
    }
    if (used != band_used) {
        band_used = used;
        band_gen++;
        band_n = 0;
        fruit_num = -1;
        pal_dirty = 1;
    }
}

void vga_fondo(void) {
    fin_release();
    /* BACK^:=ACT; MID^:=BACK^; ACT:=BACK^ */
    bl_full(BACK, VGA);
    bl_full(MID, BACK);
    mid_eq_back = 1;
    off_ok = 0;
    if (vga_mode == DP_MODE_GAME)
        scan_band();
}

void vga_borra_pantallas(void) {
    fin_release();
    /* fillchar(back^,64000,0); mid^:=back^; ACT:=BACK^ */
    bl_full(BACK, 0);
    bl_full(MID, 0);
    bl_full(VGA, 0);
    full_dirty = 1;
    mid_eq_back = 1;
    off_ok = 0;
    if (vga_mode != DP_MODE_GAME)
        pal_dirty = 1;
    vga_mode = DP_MODE_GAME;
    band_used = 1;
    band_gen++;
    band_n = 0;
    fruit_num = -1;
}

static void back_px(uint16_t off) {
    if (off < 64000u)
        put_px(BACK, (uint16_t)(off % 320u), (uint16_t)(off / 320u), 0);
}

void vga_borra_punto(uint8_t x, uint8_t y, uint8_t groso) {
    fin_release();
    /* x1 := ((x+1)*11)+5; y1 := ((y+1)*9)+4; back^[y1+dy, x1+dx] := 0
     * (indice de 16 bits, como TP con $R-) */
    static const int8_t fino[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static const int8_t gros[21][2] = {
        {0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, 1}, {1, 1}, {-1, -1}, {1, -1},
        {0, -2}, {0, 2}, {1, -2}, {1, 2}, {-1, -2}, {-1, 2}, {-2, -1}, {-2, 0}, {-2, 1},
        {2, -1}, {2, 0}, {2, 1}};
    uint16_t x1 = (uint16_t)((uint16_t)(x + 1) * 11u + 5u);
    uint16_t y1 = (uint16_t)((uint16_t)(y + 1) * 9u + 4u);
    uint8_t n = groso ? 21 : 5, k;
    const int8_t (*t)[2] = groso ? gros : fino;
    mid_eq_back = 0;                    /* escribe solo BACK */
    off_ok = 0;
    bl_wait();
    for (k = 0; k < n; k++)
        back_px((uint16_t)((uint16_t)(y1 + t[k][0]) * 320u + (uint16_t)(x1 + t[k][1])));
}

/* write por BIOS en modo 13h: glifo 8x8 opaco, color 79 sobre 0, en la
 * posicion del cursor (gotoxy col,fila 1-based, 40x25). */
void vga_text(int16_t col, int16_t row, const char *s) {
    uint8_t fg = DP_TEXT_SLOT;
    off_ok = 0;
    bl_wait();
    while (*s) {
        uint8_t c = (uint8_t)*s++, j, pl;
        if (col > 40) {
            col = 1;
            row++;
        }
        if (row >= 1 && row <= 25 && col >= 1) {
            uint16_t px = (uint16_t)((col - 1) * 8), py = (uint16_t)((row - 1) * 8);
            const uint8_t *g = dp_font8 + (uint16_t)(c & 127) * 8u;
            for (j = 0; j < 8; j++) {
                uint8_t *p = VGA + (uint16_t)((py + j) * DP_ROW) + (px >> 3);
                for (pl = 0; pl < 5; pl++)
                    p[pl * 40] = (fg & (1u << pl)) ? g[j] : 0;
            }
            mark((int16_t)px, (int16_t)py, 8, 8);
        }
        col++;
    }
}

/* Teletipo del BIOS en modo 13h (lo usa DOS para el "Runtime error" de
 * TP7): indice 15 sobre 0 en la celda entera, corte a las 40 columnas,
 * CR/LF y desplazamiento de la pantalla al pasar la fila 25.  Medido en
 * DOSBox con el original (modo test, nivel 0).  El indice 15 de la paleta
 * del juego no tiene slot: usa DP_TTY_SLOT, libre en el modo de juego. */
void vga_tty(int16_t *col, int16_t *row, const char *s) {
    uint8_t fg = vga_mode == DP_MODE_GAME ? DP_TTY_SLOT : DP_TEXT_SLOT;
    off_ok = 0;
    mid_eq_back = 0;
    bl_wait();
    if (vga_mode == DP_MODE_GAME && !tty_on) {
        tty_on = 1;
        pal_dirty = 1;
    }
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s, j, pl;
        if (c == '\r') {
            *col = 1;
            continue;
        }
        if (c != '\n') {
            uint16_t px = (uint16_t)((*col - 1) * 8), py = (uint16_t)((*row - 1) * 8);
            const uint8_t *g = dp_font8 + (uint16_t)(c & 127) * 8u;
            for (j = 0; j < 8; j++) {
                uint8_t *p = VGA + (uint16_t)((py + j) * DP_ROW) + (px >> 3);
                for (pl = 0; pl < 5; pl++)
                    p[pl * 40] = (fg & (1u << pl)) ? g[j] : 0;
            }
            mark((int16_t)px, (int16_t)py, 8, 8);
            if (++*col <= 40)
                continue;
            *col = 1;
        }
        if (++*row > 25) {
            uint8_t *d = VGA, *e = VGA + (uint16_t)(192u * DP_ROW);
            const uint8_t *q = VGA + (uint16_t)(8u * DP_ROW);
            while (d < e)
                *d++ = *q++;
            e = VGA + DP_SCREEN;
            while (d < e)
                *d++ = 0;
            full_dirty = 1;
            *row = 25;
        }
    }
}

/* PackBits.  Con punteros y las rachas de a 4 bytes: byte a byte con
 * indice tardaba 323 ms en el 68000 (el original lee el archivo directo a la
 * memoria de video). */
static void unpack(uint8_t *dst, const uint8_t *src) {
    uint8_t *end = dst + DP_SCREEN;
    while (dst < end) {
        uint8_t c = *src++;
        if (c < 128) {
            int16_t k = (int16_t)c;
            do
                *dst++ = *src++;
            while (--k >= 0);
        } else if (c > 128) {
            int16_t k = (int16_t)(257 - c);
            uint8_t v = *src++;
            if (k >= 8) {
                uint32_t vv = (uint32_t)v * 0x01010101UL;
                uint32_t *l;
                if ((uintptr_t)dst & 1) {
                    *dst++ = v;
                    k--;
                }
                l = (uint32_t *)(void *)dst;
                while (k >= 4) {
                    *l++ = vv;
                    k -= 4;
                }
                dst = (uint8_t *)l;
            }
            while (--k >= 0)
                *dst++ = v;
        }
    }
}

void vga_load_screen(uint8_t id) {
    off_ok = 0;
    bl_wait();
    if (id == ORIG_PANTALLA_GAMEO) {
        unpack(VGA, dp_pk_gameo);
        vga_mode = DP_MODE_GAMEO;
    } else if (id == ORIG_PANTALLA_FIN) {
        unpack(VGA, dp_pk_fin);
        vga_mode = DP_MODE_FIN;
        mid_eq_back = 0;                /* MID y BACK pasan a ser del copper */
        fin_built = 0;
    } else {
        unpack(VGA, dp_pk_salida);
        vga_mode = DP_MODE_SALIDA;
    }
    full_dirty = 1;
    pal_dirty = 1;
}

/* Fundido perezoso: mientras los pasos de un fundido llegan seguidos, el DAC
 * es f(dac, k) y no se recalculan los 256 colores en cada paso (en el 68000
 * eso costaba mas que el paso entero); el copper calcula solo los que usa. */
static const uint8_t *lz_dac;
static uint16_t lz_k;
static uint8_t lz_in, lz_on, lz_max;

static uint8_t lz_comp(uint16_t i, uint8_t c) {
    uint8_t s = lz_dac ? lz_dac[i * 3u + c] : 0;
    uint8_t x = lz_in ? (uint8_t)(s < lz_k ? s : lz_k) : (uint8_t)(s > lz_k ? s - lz_k : 0);
    return (uint8_t)(x & 63);
}

static uint16_t d12(uint8_t i) {
    if (!lz_on)
        return vga_dac12[i];
    return (uint16_t)(q4[lz_comp(i, 0)] << 8 | q4[lz_comp(i, 1)] << 4 | q4[lz_comp(i, 2)]);
}

void vga_dac_sync(void) {
    uint16_t i;
    if (!lz_on)
        return;
    for (i = 0; i < 256; i++) {
        uint8_t *d = vga_dac[i];
        d[0] = lz_comp(i, 0);
        d[1] = lz_comp(i, 1);
        d[2] = lz_comp(i, 2);
        vga_dac12[i] = (uint16_t)(q4[d[0]] << 8 | q4[d[1]] << 4 | q4[d[2]]);
    }
    lz_on = 0;
}

/* Paleta toda negra en 12 bits (q4[x] == 0 sii x <= 2).  Con la paleta asi
 * la imagen es negra sea cual sea el contenido: el copper apaga los planos
 * (el 68000 recupera el bus) y el flush no copia; lo pendiente se copia
 * entero antes del primer color visible. */
static uint8_t pal_dark(void) {
    uint16_t i;
    if (vga_mode == DP_MODE_EGG)
        return 0;
    if (lz_on) {
        if (!lz_dac)
            return 1;
        if (lz_in)
            return (uint8_t)(lz_k <= 2 || lz_max <= 2);
        return (uint8_t)(lz_max <= lz_k + 2u);
    }
    for (i = 0; i < 256; i++)
        if (vga_dac12[i])
            return 0;
    return 1;
}

int vga_setcol(uint8_t i, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t *d;
    vga_dac_sync();
    d = vga_dac[i];
    int res = 0;
    r &= 63;
    g &= 63;
    b &= 63;
    if (r > d[0] || g > d[1] || b > d[2])
        res = 1;
    else if (r < d[0] || g < d[1] || b < d[2])
        res = -1;
    if (res) {
        d[0] = r;
        d[1] = g;
        d[2] = b;
        vga_dac12[i] = (uint16_t)(q4[r] << 8 | q4[g] << 4 | q4[b]);
        pal_dirty = 1;
    }
    return res;
}

uint8_t vga_fade_step(const uint8_t *dac, uint16_t k, uint8_t in) {
    uint8_t *d, m = 0, c, v[3];
    uint16_t *d12 = vga_dac12;
    uint16_t i;
    const uint8_t *dac0 = dac;
    if (lz_on && lz_dac == dac && lz_in == in && (uint16_t)(lz_k + 1) == k) {
        /* desde el paso k-1 exacto cambian justo los componentes >= k */
        lz_k = k;
        if (lz_max >= k) {
            m = in ? 1 : 2;
            pal_dirty = 1;
        }
        return m;
    }
    vga_dac_sync();
    d = vga_dac[0];
    for (i = 0; i < 256; i++, d += 3, d12++) {
        uint8_t up = 0, dn = 0;
        for (c = 0; c < 3; c++) {
            uint8_t s = dac ? dac[c] : 0;
            uint8_t x = in ? (uint8_t)(s < k ? s : k) : (uint8_t)(s > k ? s - k : 0);
            x &= 63;
            v[c] = x;
            if (x > d[c])
                up = 1;
            else if (x < d[c])
                dn = 1;
        }
        if (dac)
            dac += 3;
        if (up | dn) {
            /* como vga_setcol: sube si algun componente subio */
            m |= up ? 1 : 2;
            d[0] = v[0];
            d[1] = v[1];
            d[2] = v[2];
            *d12 = (uint16_t)(q4[v[0]] << 8 | q4[v[1]] << 4 | q4[v[2]]);
        }
    }
    if (m)
        pal_dirty = 1;
    lz_on = 1;
    lz_dac = dac0;
    lz_k = k;
    lz_in = in;
    lz_max = 0;
    if (dac0)
        for (i = 0; i < 768; i++)
            if (dac0[i] > lz_max)
                lz_max = dac0[i];
    return m;
}

/* ------------------------------------------------------------------ */
/* Cartel de FSPRITE3 sin registrar (TextMode(3) + 4000 bytes a B800)  */

/* Texto 80x25 en 640x200 hires, 4 planos intercalados (80 bytes por plano
 * y fila) sobre VGA+MID (el programa ya termino).  Glifo 8x8 de la BIOS. */
#define EGG_ROW 320u
static uint32_t egg_frames;       /* cuadros VGA (x10) desde el cartel   */
static uint8_t egg_blink, egg_cur;

static void egg_cell(uint16_t k, uint8_t cursor) {
    uint8_t a = dp_egg_attr[k], fg = a >> 4, bg = a & 15, j, pl;
    const uint8_t *g = dp_egg_font + (uint16_t)dp_egg_glyph[k] * 8u;
    uint8_t *p = (uint8_t *)scr + (uint16_t)(k / 80u) * (8u * EGG_ROW) + k % 80u;
    for (j = 0; j < 8; j++, p += EGG_ROW) {
        /* cursor de TextMode: lineas 6 y 7 de la celda, color del fg */
        uint8_t m = (cursor && j >= 6) ? 0xff : g[j];
        for (pl = 0; pl < 4; pl++)
            p[pl * 80u] = (uint8_t)(((fg >> pl) & 1 ? m : 0) | ((bg >> pl) & 1 ? (uint8_t)~m : 0));
    }
}

void vga_egg(void) {
    fin_release();
    uint16_t k;
    mid_eq_back = 0;
    off_ok = 0;
    bl_wait();
    for (k = 0; k < 2000; k++)
        egg_cell(k, k == DP_EGG_CURSOR);
    vga_mode = DP_MODE_EGG;
    egg_frames = 0;
    egg_blink = 1;
    egg_cur = 1;
    full_dirty = 0;
    ndirty = 0;
    pal_dirty = 1;
}

/* ------------------------------------------------------------------ */
/* Copper                                                              */

static uint16_t *mv(uint16_t *c, uint16_t reg, uint16_t v) {
    c[0] = reg;
    c[1] = v;
    return c + 2;
}

static uint16_t *wt(uint16_t *c, uint16_t line) {
    c[0] = (uint16_t)(((line & 255u) << 8) | 0x07);
    c[1] = 0xfffe;
    return c + 2;
}

static void cop_build_egg(void) {
    uint16_t *c = cop;
    uint32_t a = HW_ADDR((uint8_t *)scr);
    uint8_t p, s;
    for (p = 0; p < 4; p++) {
        uint32_t pa = a + 80u * p;
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p), (uint16_t)(pa >> 16));
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p + 2), (uint16_t)pa);
    }
    c = mv(c, R_BPLCON0, 0xc200);            /* hires, 4 planos */
    c = mv(c, R_BPLCON1, 0);
    c = mv(c, R_BPLCON2, 0);
    c = mv(c, R_BPL1MOD, 240);
    c = mv(c, R_BPL2MOD, 240);
    c = mv(c, R_DIWSTRT, 0x4881);
    c = mv(c, R_DIWSTOP, 0x10c1);
    c = mv(c, R_DDFSTRT, 0x003c);
    c = mv(c, R_DDFSTOP, 0x00d4);
    for (s = 0; s < 16; s++)
        c = mv(c, (uint16_t)(R_COLOR00 + 2 * s), egg_blink ? dp_egg_pal_on[s] : dp_egg_pal_off[s]);
    c[0] = 0xffff;
    c[1] = 0xfffe;
}

static uint8_t fin_f[64];                        /* componente de 4 bits  */
static uint16_t fin_t[3][64];                    /* R << 8, G << 4, B     */
static uint16_t fin_v[DP_FIN_NG];                /* valores (camino lento) */
static uint16_t fin_last[2][DP_FIN_NG];          /* valores de cada lista */
static uint8_t fin_ldark[2];
/* Clave de los valores de cada lista durante un fundido: la tabla fin_f y
 * la paleta de origen (con lz_on los 12 bits dependen solo de eso). */
static uint8_t fin_kf[2][64];
static const uint8_t *fin_kdac[2];
static uint8_t fin_kon[2];

#ifndef DP_HOST
/* La paleta del fundido es FIN.COL (la de dp_fin_code); cada unidad que
 * incluye dpac_assets.h tiene su copia, asi que se compara el contenido. */
static uint8_t fin_is_pal(const uint8_t *dac) {
    static const uint8_t *seen;
    static uint8_t ok;
    uint16_t i;
    if (dac != seen) {
        seen = dac;
        ok = 1;
        for (i = 0; i < 768; i++)
            if (dac[i] != dp_col_fin[i])
                ok = 0;
    }
    return ok;
}
#endif

/* Tablas del paso del fundido en curso. */
static void fin_table(void) {
    uint8_t i, k = (uint8_t)(lz_k > 63 ? 63 : lz_k);
    if (!lz_on)
        return;
    for (i = 0; i < 64; i++) {
        uint8_t x = lz_in ? (uint8_t)(i < k ? i : k) : (uint8_t)(i > k ? i - k : 0);
        uint8_t v = q4[x];
        fin_f[i] = v;
        fin_t[0][i] = (uint16_t)(v << 8);
        fin_t[1][i] = (uint16_t)(v << 4);
        fin_t[2][i] = v;
    }
}

/* La lista b ya tiene los valores de este paso. */
static uint8_t fin_same(uint8_t b) {
    const uint32_t *x = (const uint32_t *)(const void *)fin_f, *y = (const uint32_t *)(const void *)fin_kf[b];
    uint8_t i;
    if (!(fin_built & (1u << b)) || fin_ldark[b] != scr_dark || !lz_on || !fin_kon[b] || fin_kdac[b] != lz_dac)
        return 0;
    for (i = 0; i < 16; i++)
        if (x[i] != y[i])
            return 0;
    return 1;
}

/* Valores de 12 bits de cada grupo en fin_v (fuera del fundido de FIN.COL). */
static void fin_vals(void) {
    uint16_t *o = fin_v, i;
    for (i = 0; i < DP_FIN_NG; i++) {
        uint8_t c = dp_fin_cidx[i];
        if (!lz_on)
            *o++ = vga_dac12[c];
        else if (!lz_dac)
            *o++ = (uint16_t)(fin_t[0][0] | fin_t[1][0] | fin_t[2][0]);
        else {
            const uint8_t *d = lz_dac + c * 3u;
            *o++ = (uint16_t)(fin_t[0][d[0]] | fin_t[1][d[1]] | fin_t[2][d[2]]);
        }
    }
}

/* Lista de FIN en el buffer b: cabecera (punteros, registros y 32 colores),
 * WAIT(DP_FIN_WAIT, 0) y el flujo de DP_FIN_OPS instrucciones de
 * generate_assets: cada cambio de color con su prefijo (MOVE BPLCON1,0 de
 * relleno o un WAIT que deja libre el bus).  Con el esqueleto hecho solo se
 * reescriben los valores de los grupos que cambiaron: en un fundido de
 * FIN.COL con el codigo generado dp_fin_code, si no en C. */
static void fin_build(uint8_t b) {
    uint16_t *l = FIN_LIST(b), *c = l;
    uint8_t *lb = (uint8_t *)(void *)l;
    uint16_t *last = fin_last[b];
    uint32_t a = HW_ADDR(DISP);
    uint16_t i;
    uint8_t p;
    for (p = 0; p < 5; p++) {
        uint32_t pa = a + 40u * p;
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p), (uint16_t)(pa >> 16));
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p + 2), (uint16_t)pa);
    }
    c = mv(c, R_BPLCON0, scr_dark ? 0x0200 : 0x5200);
    c = mv(c, R_BPLCON1, 0);
    c = mv(c, R_BPLCON2, 0);
    c = mv(c, R_BPL1MOD, 160);
    c = mv(c, R_BPL2MOD, 160);
    c = mv(c, R_DIWSTRT, 0x4881);
    c = mv(c, R_DIWSTOP, 0x10c1);
    c = mv(c, R_DDFSTRT, 0x0038);
    c = mv(c, R_DDFSTOP, 0x00d0);
    if (!(fin_built & (1u << b))) {
        for (p = 0; p < 32; p++)
            c = mv(c, (uint16_t)(R_COLOR00 + 2 * p), 0);
        c[0] = (uint16_t)(((DP_FIN_WAIT & 255u) << 8) | 1u);   /* WAIT (DP_FIN_WAIT, 0) */
        c[1] = 0xfffe;
        c += 2;
        for (i = 0; i < DP_FIN_NCHG; i++) {
            uint16_t w = dp_fin_pre[i];
            if (w & 1) {                /* WAIT: despierta antes del cambio */
                c[0] = w;
                c[1] = 0xfffe;
                c += 2;
            } else
                for (w >>= 1; w; w--)
                    c = mv(c, R_BPLCON1, 0);
            c = mv(c, (uint16_t)(R_COLOR00 + 2 * dp_fin_reg[i]), 0);
        }
        c[0] = 0xffff;
        c[1] = 0xfffe;
        for (i = 0; i < DP_FIN_NG; i++)
            last[i] = 0xffff;           /* ningun color de 12 bits: escribe todo */
        fin_built |= (uint8_t)(1u << b);
    }
#ifndef DP_HOST
    if (lz_on && lz_dac && fin_is_pal(lz_dac)) {
        __asm__ volatile("move.l %0,%%a0\n\tmove.l %1,%%a2\n\tmove.l %2,%%a3\n\t"
                         "lea 128(%%a3),%%a4\n\tlea 256(%%a3),%%a5\n\tjsr (%3)"
                         :
                         : "g"(lb), "g"(last), "g"(fin_t[0]), "a"(dp_fin_code)
                         : "d0", "a0", "a2", "a3", "a4", "a5", "cc", "memory");
    } else
#endif
    {
        const uint16_t *off = dp_fin_off;
        uint16_t j;
        fin_vals();
        for (j = 0; j < DP_FIN_NG; j++) {
            uint16_t val = fin_v[j];
            uint8_t n = dp_fin_crun[j];
            if (val == last[j]) {
                off += n;
                continue;
            }
            last[j] = val;
            do
                *(uint16_t *)(void *)(lb + *off++) = val;
            while (--n);
        }
    }
    fin_ldark[b] = scr_dark;
    fin_kon[b] = lz_on;
    fin_kdac[b] = lz_dac;
    for (i = 0; i < 64; i++)
        fin_kf[b][i] = fin_f[i];
}

static void cop_build(void) {
    uint16_t *c = cop;
    uint32_t a = HW_ADDR(DISP);
    const uint8_t *rep = dp_game_rep;
    uint8_t p, s;
    if (vga_mode == DP_MODE_EGG) {
        cop_build_egg();
        return;
    }
    for (p = 0; p < 5; p++) {
        uint32_t pa = a + 40u * p;
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p), (uint16_t)(pa >> 16));
        c = mv(c, (uint16_t)(R_BPL1PT + 4 * p + 2), (uint16_t)pa);
    }
    c = mv(c, R_BPLCON0, scr_dark ? 0x0200 : 0x5200);
    c = mv(c, R_BPLCON1, 0);
    c = mv(c, R_BPLCON2, 0);
    c = mv(c, R_BPL1MOD, 160);
    c = mv(c, R_BPL2MOD, 160);
    c = mv(c, R_DIWSTRT, 0x4881);
    c = mv(c, R_DIWSTOP, 0x10c1);
    c = mv(c, R_DDFSTRT, 0x0038);
    c = mv(c, R_DDFSTOP, 0x00d0);
    if (vga_mode == DP_MODE_SALIDA)
        rep = dp_salida_rep;
    else if (vga_mode == DP_MODE_GAMEO)
        rep = dp_gameo_rep;
    for (s = 0; s < 32; s++)
        c = mv(c, (uint16_t)(R_COLOR00 + 2 * s),
               (tty_on && s == DP_TTY_SLOT && vga_mode == DP_MODE_GAME) ? d12(15) : d12(rep[s]));
    if (vga_mode == DP_MODE_GAME && band_n) {
        c = wt(c, DP_LINE0 + BAND_Y0);
        for (s = 0; s < band_n; s++)
            c = mv(c, (uint16_t)(R_COLOR00 + 2 * band_slot[s]), d12(band_idx[s]));
        c = wt(c, DP_LINE0 + BAND_Y1 + 1);
        for (s = 0; s < band_n; s++)
            c = mv(c, (uint16_t)(R_COLOR00 + 2 * band_slot[s]),
                   (tty_on && band_slot[s] == DP_TTY_SLOT) ? d12(15)
                                                          : d12(dp_game_rep[band_slot[s]]));
    }
    c[0] = 0xffff;
    c[1] = 0xfffe;
}

/* Copia "como la VRAM": cada rectangulo sucio que no esta bajo el haz pasa
 * ya a DISP.  Si el haz ya lo dibujo en este cuadro se vera en el siguiente
 * (como una escritura VGA despues del barrido); si todavia no llego, en
 * este.  Los que cruzan la linea del haz (con margen para el blit) quedan
 * para el borrado vertical.  Sin paleta ni copias completas. */
void vga_flush_safe(void) {
    uint8_t k, n = 0;
    if (vga_mode == DP_MODE_EGG || full_dirty || scr_dark || pal_dirty || !ndirty)
        return;
    for (k = 0; k < ndirty; k++) {
        int16_t l = (int16_t)hw_line();
        int16_t top = (int16_t)(DP_LINE0 + dirty[k].y), bot = (int16_t)(top + dirty[k].h);
        if (bot < l - 1 || top > l + 24)
            bl_rect(DISP, VGA, (uint16_t)dirty[k].x, (uint16_t)dirty[k].y,
                    (uint16_t)dirty[k].w, (uint16_t)dirty[k].h);
        else
            dirty[n++] = dirty[k];
    }
    ndirty = n;
}

void vga_flush(void) {
    uint8_t k, dark;
    if (vga_mode == DP_MODE_EGG) {
        /* VGA a 70 Hz: parpadeo de caracteres cada 16 cuadros, de cursor
         * cada 8.  Un cuadro PAL son 1,4 cuadros VGA. */
        uint8_t blink, cur;
        egg_frames += 14u;
        blink = (uint8_t)!((egg_frames / 160UL) & 1);
        cur = (uint8_t)!((egg_frames / 80UL) & 1);
        if (cur != egg_cur) {
            egg_cur = cur;
            egg_cell(DP_EGG_CURSOR, cur);
        }
        if (blink != egg_blink) {
            egg_blink = blink;
            pal_dirty = 1;
        }
    }
    dark = pal_dirty ? pal_dark() : scr_dark;
    if (vga_mode == DP_MODE_EGG) {
    } else if (dark) {
        if (full_dirty || ndirty)
            disp_stale = 1;
        if (commit_pending && disp_stale) {
            bl_full(DISP, VGA);         /* el copper de este cuadro ya apaga los planos */
            disp_stale = 0;
        }
    } else if (full_dirty || disp_stale) {
        bl_full(DISP, VGA);
        disp_stale = 0;
        bl_wait();                      /* DISP completo antes del color */
    } else {
        for (k = 0; k < ndirty; k++)
            bl_rect(DISP, VGA, (uint16_t)dirty[k].x, (uint16_t)dirty[k].y,
                    (uint16_t)dirty[k].w, (uint16_t)dirty[k].h);
    }
    full_dirty = 0;
    ndirty = 0;
    commit_pending = 0;
    if (pal_dirty && vga_mode == DP_MODE_FIN) {
        /* Se escribe la lista que no esta en uso.  Si el ultimo cambio de
         * lista fue sin reiniciar el copper, la otra se muestra en este
         * cuadro (TOD de la CIA-A = sincronismos verticales) hasta el fin
         * de su flujo en la linea DP_LINE0 + 200; despues el copper ya no
         * la lee y se puede reescribir para el cuadro siguiente. */
        if (!(fin_wait && CIAA_R(CIA_TODLO) == fin_frame) || hw_line() >= DP_LINE0 + 200) {
            uint8_t b = fin_live ? (uint8_t)!fin_cur : 0;
            scr_dark = dark;
            fin_table();
            if (!(fin_live && fin_same(fin_cur))) {
                fin_build(b);
                fin_cur = b;
                fin_live = 1;
                cur_cop = FIN_LIST(b);
                cop1_set(cur_cop);
                fin_wait = 0;
                if (hw_line() < 60)
                    HW_W(R_COPJMP1, 0);
                else {
                    fin_wait = 1;
                    fin_frame = CIAA_R(CIA_TODLO);
                }
            }
            pal_dirty = 0;
        }
    } else if (pal_dirty) {
        scr_dark = dark;
        cop_build();
        cur_cop = cop;
        cop1_set(cop);
        pal_dirty = 0;
        /* Si el copper ya paso la cabecera de este cuadro, reiniciarlo:
         * todavia no empezo la imagen (linea 72). */
        if (hw_line() < 60) {
            HW_W(R_COPJMP1, 0);
            if (fin_live) {             /* ya no lee las listas de FIN */
                fin_live = 0;
                fin_built = 0;
            }
        }
    }
    bl_wait();
}

/* Paleta por defecto del DAC en el modo 13h (la que deja setgraph): 16
 * colores EGA, 16 grises y 9 bloques de 24 tonos (3 intensidades x 3
 * saturaciones); 248..255 en negro. */
static const uint8_t ega16[16][3] = {
    {0, 0, 0}, {0, 0, 42}, {0, 42, 0}, {0, 42, 42}, {42, 0, 0}, {42, 0, 42}, {42, 21, 0},
    {42, 42, 42}, {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63}, {63, 21, 21},
    {63, 21, 63}, {63, 63, 21}, {63, 63, 63}};
static const uint8_t gray16[16] = {0, 5, 8, 11, 14, 17, 20, 24, 28, 32, 36, 40, 45, 50, 56, 63};
static const uint8_t hue_lv[9][5] = {
    {0, 16, 31, 47, 63}, {31, 39, 47, 55, 63}, {45, 49, 54, 58, 63},
    {0, 7, 14, 21, 28}, {14, 17, 21, 24, 28}, {20, 22, 24, 26, 28},
    {0, 4, 8, 12, 16}, {8, 10, 12, 14, 16}, {11, 12, 13, 15, 16}};
/* nivel (0..4) de R, G y B en cada uno de los 24 tonos */
static const uint8_t hue_rgb[24][3] = {
    {0, 0, 4}, {1, 0, 4}, {2, 0, 4}, {3, 0, 4}, {4, 0, 4}, {4, 0, 3}, {4, 0, 2}, {4, 0, 1},
    {4, 0, 0}, {4, 1, 0}, {4, 2, 0}, {4, 3, 0}, {4, 4, 0}, {3, 4, 0}, {2, 4, 0}, {1, 4, 0},
    {0, 4, 0}, {0, 4, 1}, {0, 4, 2}, {0, 4, 3}, {0, 4, 4}, {0, 3, 4}, {0, 2, 4}, {0, 1, 4}};

static void dac_default(void) {
    uint16_t i;
    uint8_t c;
    lz_on = 0;
    for (i = 0; i < 256; i++) {
        uint8_t *d = vga_dac[i];
        if (i < 16) {
            for (c = 0; c < 3; c++)
                d[c] = ega16[i][c];
        } else if (i < 32) {
            d[0] = d[1] = d[2] = gray16[i - 16];
        } else if (i < 248) {
            uint8_t blk = (uint8_t)((i - 32) / 24), h = (uint8_t)((i - 32) % 24);
            for (c = 0; c < 3; c++)
                d[c] = hue_lv[blk][hue_rgb[h][c]];
        } else {
            d[0] = d[1] = d[2] = 0;
        }
        vga_dac12[i] = (uint16_t)(q4[d[0]] << 8 | q4[d[1]] << 4 | q4[d[2]]);
    }
}

void vga_init(void) {
    uint16_t i;
    for (i = 0; i < 64; i++)
        q4[i] = (uint8_t)((i * 15u + 31u) / 63u);
    dac_default();
    bl_full(VGA, 0);
    bl_full(MID, 0);
    bl_full(BACK, 0);
    bl_full(DISP, 0);
    bl_wait();
    vga_mode = DP_MODE_SALIDA;
    full_dirty = 0;
    ndirty = 0;
    scr_dark = 0;
    disp_stale = 0;
    band_used = 1;
    band_n = 0;
    fruit_num = -1;
    cop_build();
    pal_dirty = 0;
}

/* Con la paleta en negro: copia ya lo pendiente a DISP (no se ve), para
 * que el primer paso visible del fundido no pague la copia completa. */
void vga_commit_dark(void) {
    if (!pal_dark())
        return;
    if (pal_dirty && !scr_dark) {
        /* El copper todavia muestra el paso anterior: se copia en el
         * borrado vertical, con los planos ya apagados. */
        commit_pending = 1;
        return;
    }
    if (full_dirty || ndirty || disp_stale) {
        bl_full(DISP, VGA);
        full_dirty = 0;
        ndirty = 0;
        disp_stale = 0;
    }
}

/* Copia a DISP pendiente.  Con la paleta en negro no hace falta esperarla:
 * el flush que saca la pantalla del negro copia todo antes del color. */
uint8_t vga_pending(void) { return (uint8_t)((full_dirty || ndirty) && !pal_dark()); }
uint8_t *vga_buffer(unsigned which) { return scr[which & 3]; }
const uint16_t *vga_copper(void) { return cur_cop; }
uint32_t vga_band_slots(void) {
    uint32_t m = 0;
    uint8_t k;
    for (k = 0; k < band_n; k++)
        m |= 1UL << band_slot[k];
    return m;
}
