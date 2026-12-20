/* GPL-2.0-or-later.  Double Pacman (c) 1994 Mauro Cifuentes; port Amiga.
 *
 * Plataforma del Amiga para el motor literal src/orig/orig_core.c.
 *
 * El motor hace TODO lo del programa original (menu, players2, game over,
 * final) y avisa cada cosa que el original hacia contra el hardware con un
 * evento.  Aca se dibuja (vga.c), suena (Paula como parlante de PC) y se
 * mide el tiempo con una linea de tiempo virtual DOS:
 *
 *   wait_ms(n)            n ms
 *   WaitRetrace           10 ms (13,5 ms en main_loop2: 10 + 3,5 de logica)
 *   paso de fadein        19,4 ms; paso de Fade_to_black(2) 17,25 ms
 *   paso de barrido       1,05 ms (wait_a_little_bit + sound)
 *   negro entre niveles   0,70 s desde el ultimo paso del fundido de salida
 *                         hasta el primero del de entrada
 *
 * Cada espera bloquea hasta que el reloj real (TOD de la CIA-B, una cuenta
 * por linea de 64 us) alcanza la hora virtual; mientras tanto se lee el
 * teclado y los joysticks y, en el borrado vertical, se pasa a la pantalla
 * visible el ultimo estado dibujado.  Los cambios de sonido se escriben en
 * Paula en su hora virtual exacta (no se cuantizan al cuadro). */
#include <stdint.h>
#include "orig_core.h"
#include "dpac_assets.h"
#include "vga.h"
#include "hw.h"
#include "ocs.h"
#include "input.h"

#ifndef DP_STEP_HALF_MS
#define DP_STEP_HALF_MS 27              /* iteracion de main_loop2: 13,5 ms */
#endif
#define US_ITER_EXTRA ((uint32_t)DP_STEP_HALF_MS * 500UL - 10000UL)
#define US_FADEIN 19400UL
#define US_FADEOUT 17250UL
#define US_STEP 1050UL
#define US_GAP 700000UL
#define US_LAG 250000L

#ifdef DP_HOST
void host_event(const orig_evento_t *e);
void host_event_end(const orig_evento_t *e);
void host_after_flush(void);
int32_t dp_host_lag_max;          /* atraso maximo visto (us)  */
uint32_t dp_host_resyncs;
#endif

/* ------------------------------------------------------------------ */
/* Reloj                                                               */

/* Codigo de retorno tras un Runtime error: DOS deja ERRORLEVEL = N sin
 * escribir nada mas; en AmigaDOS un codigo >= FAILAT (10) agrega "failed
 * returncode N", que el original no tiene.  5 = WARN. */
#define DP_RC_RUNERROR 5

static uint8_t clock_tod;
static uint32_t tod_last, lines_total;
static unsigned beam_last;

static uint32_t read_todb(void) {
    uint32_t h = CIAB_R(CIA_TODHI), m = CIAB_R(CIA_TODMID), l = CIAB_R(CIA_TODLO);
    return (h << 16) | (m << 8) | l;
}

static uint32_t now_us(void) {
    if (clock_tod) {
        uint32_t t = read_todb();
        uint32_t d = (t - tod_last) & 0xffffffUL;
        /* HI se lee primero y congela la cuenta hasta leer LO.  Se aceptan
         * esperas sin muestrear de hasta 17,8 minutos (el "presione una
         * tecla" de FIN no congela el reloj); un retroceso de hasta unos 4 s
         * (si algo solto el latch) se ignora. */
        if (d < 0xff0000UL) {   /* un retroceso (latch soltado) cuenta 0 */
            lines_total += d;
            tod_last = t;
        }
    } else {
        unsigned l = hw_line();
        int d = (int)l - (int)beam_last;
        if (d < 0)
            d += 313;
        lines_total += (uint32_t)d;
        beam_last = l;
    }
    return lines_total * 64UL;
}

uint32_t dp_lines_elapsed(void) {
    (void)now_us();
    return lines_total;
}

/* La TOD de la CIA-B cuenta HSYNC.  Si no avanza, se usa el beam. */
static void clock_init(void) {
    uint32_t t0 = read_todb();
    unsigned last = hw_line(), wraps = 0;
    while (wraps < 3) {
        unsigned l = hw_line();
        if (l < last)
            wraps++;
        last = l;
    }
    clock_tod = ((read_todb() - t0) & 0xffffffUL) > 300;
    tod_last = read_todb();
    beam_last = hw_line();
    lines_total = 0;
}

/* ------------------------------------------------------------------ */
/* Parlante de PC con Paula: onda cuadrada de 2 muestras en bucle      */

/* Parlante de PC: alto = cono empujado, bajo = reposo.  Onda unipolar
 * (+127 / 0) con reposo en 0, como la salida del 8253 tras el AND del
 * puerto 61h. */
static const uint16_t sq_wave[2] DP_CHIP __attribute__((aligned(4))) = {0x7f00, 0x7f00};
static uint8_t spk_on;
static uint16_t spk_per = 124;
static uint32_t spk_idle_at;      /* hora real (us) en que Paula queda libre */
static uint8_t spk_drain;         /* spk_idle_at vigente (tras un snd_off)    */
static uint32_t now_us(void);

/* us que dura una muestra de 'per' ciclos de Paula PAL (por exceso) */
static uint32_t per_us(uint16_t per) { return ((uint32_t)per * 289UL >> 10) + 1; }

static void snd_sound(uint16_t hz) {
    uint16_t div;
    uint32_t per;
    if (hz <= 18)                     /* Sound de TP7 no hace nada */
        return;
    div = (uint16_t)(1193181UL / hz);
    /* periodo de una muestra = medio ciclo del PIT en ciclos de Paula PAL */
    per = ((uint32_t)div * 48704UL + 16384UL) >> 15;
    if (per < 124)
        per = 124;
    if (per > 65535UL)
        per = 65535UL;
    if (!spk_on) {
        /* Paula termina la palabra que estaba tocando al cortarse el DMA:
         * si se la reactiva antes, sigue esa palabra (fase cualquiera).  Se
         * espera a que este libre para arrancar en alto, como el modo 3
         * del 8253 al abrir la puerta (como mucho dos muestras del corte). */
        /* Solo si el corte fue reciente: una hora vieja, tras mas de 35
         * minutos de silencio, se veria "en el futuro" por el desborde. */
        while (spk_drain && (int32_t)(now_us() - spk_idle_at) < 0) {
        }
        spk_drain = 0;
    }
    spk_per = (uint16_t)per;
    HW_W(R_AUD0PER, per);
    HW_W(R_AUD0PER + 0x10, per);
    if (!spk_on) {
        /* puerta del 8253 cerrada: arranca en alto (modo 3) */
        HW_PTR(R_AUD0LC, sq_wave);
        HW_PTR(R_AUD0LC + 0x10, sq_wave);
        HW_W(R_AUD0LEN, 1);
        HW_W(R_AUD0LEN + 0x10, 1);
        HW_W(R_AUD0VOL, 64);
        HW_W(R_AUD0VOL + 0x10, 64);
        HW_W(R_DMACON, 0x8003);
        spk_on = 1;
    }
    /* con el parlante prendido solo cambia el divisor: la fase sigue */
}

static void snd_off(void) {
    if (spk_on) {
        /* NoSound baja el parlante al instante: el volumen de Paula actua
         * en el acto; el DMA solo se corta al final de la palabra. */
        HW_W(R_AUD0VOL, 0);
        HW_W(R_AUD0VOL + 0x10, 0);
        HW_W(R_DMACON, 0x0003);
        HW_W(R_AUD0PER, 124);
        HW_W(R_AUD0PER + 0x10, 124);
        /* resto de la muestra en curso (o de la siguiente, si cambio justo
         * entre el corte y el periodo nuevo) + la ultima, ya en 124 */
        spk_idle_at = now_us() + 2 * per_us(spk_per) + per_us(124) + 64;
        spk_drain = 1;
        spk_on = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Teclado (scancodes de PC) y joysticks                               */

/* Codigo crudo del Amiga (posicion US) -> scancode set 1 del PC.  0 = sin
 * tecla de PC.  F5 (0x54) ademas cambia el modo de entrada.  Las dos teclas
 * ISO (0x2B y 0x30) son 43 y 86; '(' y ')' del teclado numerico hacen de
 * Bloq Num (69) y Bloq Despl (70), que el Amiga no tiene. */
static const uint8_t pc_of_amiga[0x68] = {
    /* 00 */ 41, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 43, 0, 82,
    /* 10 */ 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 0, 79, 80, 81,
    /* 20 */ 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 43, 0, 75, 76, 77,
    /* 30 */ 86, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 0, 83, 71, 72, 73,
    /* 40 */ 57, 14, 15, 28, 28, 1, 83, 0, 0, 0, 74, 0, 72, 80, 77, 75,
    /* 50 */ 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 53, 55, 78, 0,
    /* 60 */ 42, 54, 58, 29, 56, 56, 0, 0};

static uint8_t kp;                /* KeyPressed del original (ver espera) */
/* Byte 0040:0017 del BIOS (lo mantiene el INT 9 que MULTITEC encadena):
 * bit 0 Shift der, 1 Shift izq, 2 Ctrl, 3 Alt, 4 Bloq Despl, 5 Bloq Num,
 * 6 Bloq Mayus.  Bloq Num arranca encendido, como en el BIOS. */
static uint8_t bios_flags = 0x20;
static uint8_t input_mode = 1;    /* 0 teclado, 1 + joystick 2, 2 dos joysticks */
static uint8_t joy_prev[2];

static void pc_key(uint8_t sc, uint8_t down) {
    uint8_t bit = 0, was = G.presionada[sc];
    G.presionada[sc] = down;
    /* MULTITEC vacia el buffer del BIOS en cada IRQ antes de encadenar: hay
     * KeyPressed solo si la ultima fue la pulsacion de una tecla con
     * caracter (Shift, Ctrl, Alt y los Bloq no ponen nada). */
    kp = (uint8_t)(down && sc != 42 && sc != 54 && sc != 29 && sc != 56 && sc != 58 &&
                   sc != 69 && sc != 70);
    switch (sc) {
    case 54: bit = 0x01; break;
    case 42: bit = 0x02; break;
    case 29: bit = 0x04; break;
    case 56: bit = 0x08; break;
    case 70: bit = 0x10; break;
    case 69: bit = 0x20; break;
    default: break;
    }
    if (sc == 58) {
        /* Bloq Mayus del Amiga: abajo = luz prendida, arriba = apagada */
        bios_flags = (uint8_t)(down ? bios_flags | 0x40 : bios_flags & ~0x40);
    } else if (bit & 0x30) {
        if (down && !was)
            bios_flags ^= bit;          /* conmutador: cambia al apretar */
    } else if (bit) {
        bios_flags = (uint8_t)(down ? bios_flags | bit : bios_flags & ~bit);
    }
}

static void joy_port(uint8_t port, uint8_t enabled) {
    /* puerto 2 (JOY1DAT) -> jugador 1 (flechas); puerto 1 (JOY0DAT) ->
     * jugador 2 (W A S D) */
    static const uint8_t sc[2][4] = {{72, 80, 75, 77}, {17, 31, 30, 32}};
    uint8_t v = 0, k, ch;
    if (enabled)
        v = (uint8_t)(dp_decode_joy(HW_R(port ? R_JOY0DAT : R_JOY1DAT), 0xff, 0) & 15);
    ch = (uint8_t)(v ^ joy_prev[port]);
    for (k = 0; k < 4; k++)
        if (ch & (1u << k))
            pc_key(sc[port][k], (uint8_t)((v >> k) & 1));
    joy_prev[port] = v;
}

#ifdef DP_AUTOTEST
/* Solo para pruebas sin ventana (tests/amiga): F1, flechas, y Esc cada 4 s
 * hasta salir.  Tiempos en lineas PAL de 64 us desde clock_init. */
static void autotest_keys(void) {
    static uint8_t step;
    static const struct { uint32_t t; uint8_t sc, down; } ev[] = {
        {62500, 59, 1}, {65600, 59, 0},              /* 4 s: F1 */
        {93750, 77, 1}, {140600, 77, 0},             /* 6..9 s: derecha */
        {156250, 72, 1}, {187500, 72, 0},            /* 10..12 s: arriba */
        {218750, 1, 1}, {221800, 1, 0},              /* 14 s: Esc */
        {281250, 1, 1}, {284300, 1, 0},
        {343750, 1, 1}, {346800, 1, 0},
        {406250, 1, 1}, {409300, 1, 0},
        {468750, 1, 1}, {471800, 1, 0},
    };
    if (step < sizeof ev / sizeof ev[0] && dp_lines_elapsed() >= ev[step].t) {
        pc_key(ev[step].sc, ev[step].down);
        step++;
    }
}
#endif

static void poll_input(void) {
#ifdef DP_AUTOTEST
    autotest_keys();
#endif
    if (CIAA_R(CIA_ICR) & 8) {
        uint8_t raw = (uint8_t)~CIAA_R(CIA_SDR);
        uint8_t code = (uint8_t)((raw >> 1) | (raw << 7));
        uint8_t cra = CIAA_R(CIA_CRA);
        uint8_t key = code & 127, down = (uint8_t)!(code & 128);
        unsigned start = hw_line(), n = 0, l;
        /* handshake: SP en salida al menos 85 us (3 lineas) */
        CIAA_W(CIA_CRA, cra | 0x40);
        while (n < 3) {
            l = hw_line();
            if (l != start) {
                n++;
                start = l;
            }
        }
        CIAA_W(CIA_CRA, cra & ~0x40);
        if (key == 0x54 && down)
            input_mode = (uint8_t)((input_mode + 1) % 3);
        if (key < 0x68 && pc_of_amiga[key]) {
            pc_key(pc_of_amiga[key], down);
        }
    }
    joy_port(0, input_mode >= 1);
    joy_port(1, input_mode >= 2);
}

/* ------------------------------------------------------------------ */
/* Linea de tiempo                                                     */

static uint32_t vnow;             /* hora virtual DOS (us)              */
static uint32_t epoch;            /* reloj real = vnow + epoch          */
static uint8_t flushed;

static void service(void) {
    unsigned l;
    poll_input();
    l = hw_line();
    if (l >= DP_LINE0 + 200 || l < 40) {
        if (!flushed) {
            vga_flush();
#ifdef DP_HOST
            host_after_flush();
#endif
            flushed = 1;
        }
    } else
        flushed = 0;
}

/* Entre dibujos: solo si la ventana del borrado se esta por cerrar sin
 * copia en este cuadro (si no, la copia la hace la espera, sin demorar
 * los eventos siguientes). */
static void service_late(void) {
    unsigned l = hw_line();
    vga_flush_safe();
    if (!flushed && l >= 20 && l < 40) {
        vga_flush();
#ifdef DP_HOST
        host_after_flush();
#endif
        flushed = 1;
    }
}

static void sync(void) {
    for (;;) {
        int32_t d;
        service();
        d = (int32_t)(vnow + epoch - now_us());
        if (d <= 0) {
#ifdef DP_HOST
            if (-d > dp_host_lag_max)
                dp_host_lag_max = -d;
            if (d < -US_LAG)
                dp_host_resyncs++;
#endif
            if (d < -US_LAG)
                epoch += (uint32_t)-d;      /* atraso grande: reanclar */
            return;
        }
    }
}

static void resync(void) { epoch = now_us() - vnow; }
#ifdef DP_HOST
int32_t dp_host_behind(void) { return (int32_t)(now_us() - vnow - epoch); }
#endif

/* ------------------------------------------------------------------ */
/* Eventos del motor                                                   */

static uint8_t ctx_iter;          /* dentro de main_loop2               */
static uint8_t textmode, pre_graf;
static int16_t cur_col = 1, cur_row = 1;   /* cursor del BIOS (setgraph: 1,1) */
static uint8_t gap_armed, fresh;
static uint8_t egg;               /* FSPRITE3 termino el programa (halt 1) */
static uint32_t last_dec;
static char conout[96];
static uint8_t conlen;

static void con_add(const char *s) {
    while (*s && conlen < sizeof(conout) - 2)
        conout[conlen++] = *s++;
}

static void ev_wait(const orig_evento_t *e) {
    uint32_t cost;
    if (e->b == ORIG_WAIT_RETRACE && e->c == ORIG_RETRACE_FADEIN) {
        cost = US_FADEIN;               /* paso de fadein */
    } else if (e->b == ORIG_WAIT_RETRACE && e->c == ORIG_RETRACE_FADEOUT) {
        cost = US_FADEOUT;              /* paso de Fade_to_black(2) */
    } else if (e->b == ORIG_WAIT_LITTLE_BIT) {
        cost = US_STEP;
    } else {
        cost = (uint32_t)(uint16_t)e->a * 1000UL;
        if (e->b == ORIG_WAIT_RETRACE && ctx_iter)
            cost += US_ITER_EXTRA;
    }
    vnow += cost;
    sync();
}

static void ev_setcol(const orig_evento_t *e) {
    uint8_t *d;
    uint8_t r = (uint8_t)(e->b & 63), g = (uint8_t)(e->c & 63), b = (uint8_t)(e->d & 63);
    int res;
    vga_dac_sync();
    d = vga_dac[(uint8_t)e->a];
    if (fresh && (r != d[0] || g != d[1] || b != d[2])) {
        /* Primer cambio de color tras una pantalla nueva: el primer paso de
         * su fadein (entre niveles y tras los fundidos el DAC esta en
         * negro; al arrancar tiene la paleta por defecto de la VGA, con la
         * que se ve SALIDA.VGA mientras se carga).  Entre niveles, el
         * negro medido va desde el ultimo paso del fundido de salida.  Si el
         * dibujo en negro tardo mas, se reancla para no acortar el fundido. */
        fresh = 0;
        vga_commit_dark();
        if (gap_armed) {
            uint32_t t = last_dec + US_GAP;
            gap_armed = 0;
            if ((int32_t)(t - vnow) > 0) {
                vnow = t;
                sync();
            }
        }
        /* la imagen nueva pasa a la pantalla todavia en negro */
        while (vga_pending())
            service();
        if ((int32_t)(now_us() - vnow - epoch) > 0)
            resync();
    }
    res = vga_setcol((uint8_t)e->a, r, g, b);
    if (res < 0)
        last_dec = vnow;
}

/* Paso de fundido compacto: el mismo efecto que sus 256 ev_setcol, sin
 * pagar 256 llamadas en el 68000 (antes un paso costaba ~58 ms y el
 * fundido se arrastraba y casi no llegaba a la pantalla). */
static void fade_setcol(const orig_evento_t *e, uint16_t t, orig_evento_t *s) {
    uint8_t rgb[3];
    orig_fade_color(e, (uint8_t)t, rgb);
    *s = *e;
    s->tipo = ORIG_EV_SETCOL;
    s->a = (int16_t)t;
    s->b = rgb[0];
    s->c = rgb[1];
    s->d = rgb[2];
}

#ifdef DP_HOST
/* El banco verifica cada uno de los 256 setcol del paso, en el mismo
 * orden y momento en que los veria si llegaran sueltos. */
static void host_fade(const orig_evento_t *e, uint16_t from, uint16_t to) {
    orig_evento_t s;
    for (; from < to; from++) {
        fade_setcol(e, from, &s);
        host_event(&s);
        host_event_end(&s);
    }
}
#else
#define host_fade(e, from, to) ((void)(e), (void)(from), (void)(to))
#endif

static void ev_fade(const orig_evento_t *e) {
    uint8_t m;
    uint16_t done = 0;
    if (fresh) {
        vga_dac_sync();
        /* primer color que cambia tras una pantalla nueva: ver ev_setcol */
        uint8_t rgb[3];
        uint16_t t;
        uint8_t changed = 0;
        for (t = 0; t < 256 && !changed; t++) {
            const uint8_t *d = vga_dac[t];
            orig_fade_color(e, (uint8_t)t, rgb);
            changed = (uint8_t)(rgb[0] != d[0] || rgb[1] != d[1] || rgb[2] != d[2]);
        }
        if (changed) {
            orig_evento_t s;
            host_fade(e, 0, (uint16_t)(t - 1));
            fade_setcol(e, (uint16_t)(t - 1), &s);
#ifdef DP_HOST
            host_event(&s);
#endif
            ev_setcol(&s);          /* hace el hueco y aplica ese color */
#ifdef DP_HOST
            host_event_end(&s);
#endif
            done = t;
        }
    }
    host_fade(e, done, 256);
    m = vga_fade_step(e->dac, (uint16_t)e->a, (uint8_t)(e->b == ORIG_RETRACE_FADEIN));
    if (m & 2)
        last_dec = vnow;
}

static void ev_block(const orig_evento_t *e) {
    uint16_t i, n = (uint16_t)e->b;
    uint32_t step = (uint32_t)(uint16_t)e->c * 1000UL + (US_STEP - 1000UL);
    for (i = 0; i < n; i++) {
        snd_sound(orig_bloque_frecuencia((uint8_t)e->a, i));   /* sound(f) */
        vnow += step;                                           /* wait_a_little_bit */
        sync();
    }
    snd_off();
}

static void ev_espera_tecla(void) {
    /* repeat until keypressed */
    while (!kp && !egg)
        service();
    resync();
}

static void egg_screen(void) {
    snd_off();
    egg = 1;
    vga_egg();
    /* El original vuelve a DOS dejando el texto en pantalla; aca se lo
     * muestra hasta la proxima tecla y despues se vuelve al CLI. */
    kp = 0;
    while (!kp)
        service();
}

static void on_event(const orig_evento_t *e) {
#ifdef DP_HOST
    host_event(e);
#endif
    if (egg && e->tipo != ORIG_EV_RUNERROR)
        goto fin;                       /* el programa ya termino */
    switch (e->tipo) {
    case ORIG_EV_SOUND:
        snd_sound((uint16_t)e->a);
        break;
    case ORIG_EV_NOSOUND:
        snd_off();
        break;
    case ORIG_EV_WAIT:
        ev_wait(e);
        break;
    case ORIG_EV_SHOW:
        if (egg)
            break;
        vga_show();
        /* Al final de Show, FSPRITE3 mira el byte de shift del BIOS: con
         * los dos Shift, Ctrl, Alt y los tres Bloq pasa a modo texto, pone
         * su cartel de version sin registrar y termina con halt (1). */
        if ((bios_flags & 0x7f) == 0x7f)
            egg_screen();
        break;
    case ORIG_EV_TEXT:
        if (textmode) {
            con_add(e->texto);
            con_add("\n");
        } else if (!pre_graf) {
            const char *t = e->texto;
            vga_text(e->a, e->b, t);
            /* cursor del BIOS tras GotoXY + Write de Crt */
            cur_col = e->a;
            cur_row = e->b;
            while (*t++)
                if (++cur_col > 40) {
                    cur_col = 1;
                    cur_row++;
                }
        }
        break;
    case ORIG_EV_BLOCK:
        ev_block(e);
        break;
    case ORIG_EV_SETCOL:
        ev_setcol(e);
        break;
    case ORIG_EV_FADE_PASO:
        ev_fade(e);
        break;
    case ORIG_EV_BORRA_PUNTO:
        vga_borra_punto((uint8_t)e->a, (uint8_t)e->b, 0);
        break;
    case ORIG_EV_BORRA_PUNTO_GROSO:
        vga_borra_punto((uint8_t)e->a, (uint8_t)e->b, 1);
        break;
    case ORIG_EV_FONDO:
        vga_fondo();
        break;
    case ORIG_EV_BORRA_PANTALLAS:
        vga_borra_pantallas();
        gap_armed = 1;
        fresh = 1;
        break;
    case ORIG_EV_LOAD_SCREEN:
        vga_load_screen((uint8_t)e->a);
        gap_armed = 0;
        fresh = 1;
        pre_graf = 0;
        break;
    case ORIG_EV_ESPERA_TECLA:
        ev_espera_tecla();
        break;
    case ORIG_EV_TEXTMODE:
        textmode = 1;
        break;
    default:
        break;
    }
fin:
    /* En el original, Show, Write y borra_punto escriben la VRAM y se ven
     * en el barrido siguiente.  Si la CPU de una iteracion cubre toda la
     * ventana del borrado vertical, el flush se haria recien en el
     * cuadro siguiente: se lo intenta tambien entre dibujos. */
    switch (e->tipo) {
    case ORIG_EV_SHOW:
    case ORIG_EV_TEXT:
    case ORIG_EV_BORRA_PUNTO:
    case ORIG_EV_BORRA_PUNTO_GROSO:
    case ORIG_EV_FONDO:
        if (!egg && !textmode)
            service_late();
        break;
    default:
        break;
    }
#ifdef DP_HOST
    host_event_end(e);
#endif
}

/* ------------------------------------------------------------------ */
/* Randomize: GetTime de DOS (INT 21h, AH=2Ch) a partir del reloj      */

static uint32_t day_base;         /* hora del dia al arrancar, 1/50 s   */
static uint32_t day_us0;

static int32_t semilla(void) {
    uint32_t frames = day_base + (now_us() - day_us0) / 20000UL;
    uint64_t t, ticks;
    uint32_t sec, cs;
    uint8_t h, m, s;
    frames %= 4320000UL;
    /* tics del BIOS (1193180/65536 Hz) y conversion de DOSBox a h:m:s.cs */
    t = (uint64_t)frames * 1193180ULL / 3276800ULL;
    ticks = t * 5ULL;
    ticks = ((ticks / 59659ULL) << 16) + ((ticks % 59659ULL) << 16) / 59659ULL;
    sec = (uint32_t)(ticks / 100ULL);
    cs = (uint32_t)(ticks % 100ULL);
    h = (uint8_t)(sec / 3600UL);
    m = (uint8_t)((sec % 3600UL) / 60UL);
    s = (uint8_t)(sec % 60UL);
    /* RandSeed: palabra baja = CX (hora:min), alta = DX (seg:cent) */
    return (int32_t)(((uint32_t)s << 24) | ((uint32_t)cs << 16) |
                     ((uint32_t)h << 8) | m);
}

/* ------------------------------------------------------------------ */
/* paramstr(1) y readln(nivini)                                        */

static uint8_t tok(const char **p, const char *end, char *out, uint8_t max) {
    uint8_t n = 0;
    while (*p < end && (**p == ' ' || **p == '\t'))
        (*p)++;
    while (*p < end && **p != ' ' && **p != '\t' && **p != '\n' && **p != '\r') {
        if (n + 1 < max)
            out[n++] = **p;
        (*p)++;
    }
    out[n] = 0;
    return n;
}

static uint8_t streq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* Read de un entero de TP7 sobre un byte: salta blancos y fines de linea,
 * toma la palabra y la convierte; si no es un numero, error 106.  Con $R-
 * queda el byte bajo.  ok: 1 bien, 0 error 106, 2 linea en blanco. */
static uint8_t parse_nivel(const char *s, uint8_t *ok) {
    int32_t v = 0;
    uint8_t neg = 0, dig = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')
        s++;
    if (!*s) {
        *ok = 2;
        return 0;
    }
    if (*s == '+' || *s == '-')
        neg = (uint8_t)(*s++ == '-');
    if (*s == '$') {
        s++;
        while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) {
            uint8_t c = (uint8_t)*s++;
            v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            dig = 1;
        }
    } else {
        while (*s >= '0' && *s <= '9') {
            v = v * 10 + (*s++ - '0');
            dig = 1;
        }
    }
    *ok = (uint8_t)(dig && (!*s || *s == ' ' || *s == '\t' || *s == '\n' || *s == '\r'));
    if (neg)
        v = -v;
    return (uint8_t)v;
}

static void out_str(const char *s) {
    uint16_t n = 0;
    while (s[n])
        n++;
    dp_os_write(s, n);
}

/* Mensaje de TP7 al terminar con error, tal como lo escribe PACMAN.EXE
 * (medido en DOSBox): el 200 sale de "c_principal mod velp" con el registro
 * 0 de PACMAN.LVL; el 100, del read de un registro >= 101, sale dos veces. */
static uint8_t runerror_msg(char *b, uint8_t code) {
    static const char pre[] = "Runtime error ";
    const char *addr = code == 100 ? " at 0000:1570." : code == 200 ? " at 0000:1830." : "";
    uint8_t n = 0, k = 0, rep, r;
    char t[4];
    uint8_t v = code;
    rep = code == 100 ? 2 : 1;
    for (r = 0; r < rep; r++) {
        const char *p = pre;
        while (*p)
            b[n++] = *p++;
        k = 0;
        v = code;
        do {
            t[k++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        while (k)
            b[n++] = t[--k];
        for (p = addr; *p; p++)
            b[n++] = *p;
        b[n++] = '\r';
        b[n++] = '\n';
    }
    b[n] = 0;
    return n;
}

/* ------------------------------------------------------------------ */
/* Programa                                                            */

static void play(void) {
    /* players2 ya arranco (orig_menu_paso) */
    for (;;) {
        uint8_t t;
        ctx_iter = 1;
        while (!orig_main_loop2_iter())
            if (G.runerror || egg)
                return;
        ctx_iter = 0;
        if (G.runerror || egg)
            return;
        t = orig_players2_tras_main_loop2();
        if (t == ORIG_P2_FIN)
            break;
        if (t == ORIG_P2_SIGUE_NIVEL) {
            orig_nivel_inicio();
            if (G.runerror || egg)
                return;
        }
        orig_vida_inicio();
    }
    orig_players2_fin();
    orig_muestra_final_inicio(dp_col_fin);    /* la tecla se espera en el evento */
    orig_players2_epilogo(dp_col_fin, dp_col_gameo, dp_col_presen);
}

int dp_amiga_main(void) {
    const char *p = dp_arg_ptr, *end = dp_arg_ptr + dp_arg_len;
    char a1[16], a2[24];
    uint8_t param = ORIG_PARAM_NINGUNO, nivini = 0, ok = 1;
    uint8_t code = 0, rlen = 0;
    static char rmsg[80];
    if (!dp_os_init())
        return 20;
    if (!p)
        p = end = "";
    out_str("\f");                      /* clrscr (PACMAN.PAS:843) */
    tok(&p, end, a1, sizeof a1);
    if (streq(a1, "cheat"))
        param = ORIG_PARAM_CHEAT;
    else if (streq(a1, "test")) {
        param = ORIG_PARAM_TEST;
        /* write ('Nivel inicial:'); readln (nivini); */
        /* paramstr(2) en adelante se ignoran: siempre se lee la consola */
        out_str("Nivel inicial:");
        for (;;) {
            /* readln: la linea entera (lo que no entra se descarta) */
            int16_t n = 0, r;
            uint8_t eol = 0, eof = 0;
            while (!eol) {
                char tmp[32];
                r = dp_os_read(tmp, sizeof tmp);
                if (r < 0) {
                    eof = 1;
                    break;
                }
                for (int16_t i = 0; i < r; i++) {
                    if (tmp[i] == '\n')
                        eol = 1;
                    if (n < (int16_t)sizeof a2 - 1)
                        a2[n++] = tmp[i];
                }
            }
            a2[n] = 0;
            if (eof && !n) {
                ok = 1;                     /* EOF: el Read de TP deja 0 */
                nivini = 0;
                break;
            }
            nivini = parse_nivel(a2, &ok);
            if (ok != 2 || eof)
                break;
        }
        if (!ok) {
            out_str("Runtime error 106 at 0000:3A91.\n");   /* medido en DOSBox */
            dp_os_exit();
            return DP_RC_RUNERROR;
        }
    }
    /* Return del comando (o del nivel en modo test) sigue apretada para
     * AmigaOS: que se suelte antes de tomar el teclado (si no, el CLI la
     * repite al volver). */
    dp_os_delay(10);
    day_base = dp_os_daytime();
    if (!dp_os_open()) {
        dp_os_exit();
        return 20;
    }
    clock_init();
    day_us0 = now_us();
    vga_init();
    HW_PTR(R_COP1LC, vga_copper());
    HW_W(R_COPJMP1, 0);

    orig_init(dp_lvl, dp_col_pacman, on_event, semilla);
    G.fade_compacto = 1;
    pre_graf = 1;
    vnow = 0;
    resync();
    orig_programa_inicio(param, nivini, dp_col_presen);
    while (!G.runerror && !egg) {
        uint8_t r;
        orig_menu_iter_inicio();
        do {
            r = orig_menu_paso(dp_col_presen);
            if (r == ORIG_MENU_JUEGO && !G.runerror && !egg)
                play();
        } while (r == ORIG_MENU_JUEGO && !G.runerror && !egg);
        if (egg)
            break;
        if (r == ORIG_MENU_SALIR && !G.runerror) {
            orig_programa_fin(dp_col_presen);
            break;
        }
    }
    snd_off();
    if (G.runerror)
        rlen = runerror_msg(rmsg, G.runerror);
    if (G.runerror && !egg && !pre_graf && !textmode) {
        /* DOS lo escribe sobre la pantalla grafica y vuelve al prompt sin
         * cambiar de modo: aca se la muestra hasta la proxima tecla. */
        vga_tty(&cur_col, &cur_row, rmsg);
        kp = 0;
        while (!kp)
            service();
    }
    dp_os_close();
    if (egg) {
        code = 1;                       /* halt (1) de FSPRITE3 */
    } else if (G.runerror) {
        uint8_t i, j = 0;
        for (i = 0; i < rlen; i++)      /* CR LF -> LF en la consola */
            if (rmsg[i] != '\r')
                rmsg[j++] = rmsg[i];
        dp_os_write(rmsg, j);
        code = DP_RC_RUNERROR;
    } else {
        out_str("\f");                  /* textmode (3) borra la pantalla */
        dp_os_write(conout, conlen);
    }
#ifdef DP_AUTOTEST
    {
        /* direcciones: hunks CHIP (DATA/BSS) y de cualquier memoria */
        static const char hx[] = "0123456789ABCDEF";
        const uint32_t v[4] = {(uint32_t)sq_wave, (uint32_t)vga_copper(),
                               (uint32_t)&G, (uint32_t)dp_amiga_main};
        static const char *nm[4] = {"chipdata ", " chipbss ", " bss ", " code "};
        uint8_t i, k;
        out_str("AUTOTEST ");
        for (i = 0; i < 4; i++) {
            char b[8];
            out_str(nm[i]);
            for (k = 0; k < 8; k++)
                b[k] = hx[(v[i] >> (28 - 4 * k)) & 15];
            dp_os_write(b, 8);
        }
        out_str("\n");
    }
#endif
#ifdef DP_TIMERDBG
    {
        extern uint8_t timer_dbg;
        out_str(timer_dbg ? "TIMER OK\n" : "TIMER FAIL\n");
    }
#endif
    dp_os_exit();
    return code;
}
