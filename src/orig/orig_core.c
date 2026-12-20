/* Double Pacman Amiga, derivado del juego GPL-2.0 de Mauro Cifuentes (1994).
 *
 * Traduccion literal de CICLO1.INC, MONSTER1.INC, PAC2.PAS y de las rutinas
 * de PACMAN.PAS que usa el juego.  Cada funcion lleva el nombre Pascal y las
 * sentencias estan en el mismo orden.  G.<nombre> es la global Pascal del
 * mismo nombre.  Ver orig_core.h.
 *
 * MODELO PILA (variable local 'direccion' de ciclo_Monstruos)
 * ----------------------------------------------------------
 * 'direccion' no se inicializa y normal/cagado/ojitos no la asignan cuando
 * el fantasma esta en un pasillo recto (solo a,b o solo d,i libres).  En el
 * EXE original (reference/dpacman/PACMAN.EXE) ciclo_Monstruos empieza en
 * CS:09BD con
 *     push bp / mov bp,sp / mov ax,8 / call far 06E6:0530 / sub sp,8
 * La llamada far del chequeo de pila ($S+) empuja CS:IP de retorno justo
 * debajo de BP, o sea [bp-2..bp-1] = CS del programa principal, y
 * direccion es [bp-1]: en cada llamada vale el byte alto del segmento de
 * carga (cfg.cs_hi) y nada lo vuelve a escribir antes de normal/cagado/
 * ojitos.  Con LOADFIX (dpacman.bat oficial) el segmento es >= 1000h, el
 * byte no cae en 1..4 y el fantasma sigue derecho; con 1..4 (programa
 * cargado bajo, p. ej. con EMM386) dobla siempre hacia ese lado, que es el
 * "monsters will move in a strange manner" del readme original.  Es el
 * mismo modelo que el parche P8 del oraculo Pascal (--cs-hi, defecto 17).
 * Las interrupciones de hardware entre el retf y el sub sp no se modelan.
 */
#include "orig_core.h"

orig_estado_t G;

/* ---------------------------------------------------------------------- */
/* Eventos                                                                 */

static void emite(uint8_t tipo, int16_t a, int16_t b, int16_t c, int16_t d,
                  int32_t valor, const char *texto)
{
    orig_evento_t e;
    e.tipo = tipo;
    e.a = a;
    e.b = b;
    e.c = c;
    e.d = d;
    e.valor = valor;
    e.texto = texto;
    e.dac = 0;
    if (G.evento)
        G.evento(&e);
}

/* Paso de fundido compacto (G.fade_compacto): mismos 256 setcol, en un
 * evento.  Ver orig_fade_color. */
static void fade_paso(const uint8_t *dac, uint16_t k, int16_t tipo)
{
    orig_evento_t e;
    e.tipo = ORIG_EV_FADE_PASO;
    e.a = (int16_t)k;
    e.b = tipo;
    e.c = 0;
    e.d = 0;
    e.valor = 0;
    e.texto = 0;
    e.dac = dac;
    if (G.evento)
        G.evento(&e);
}

void orig_fade_color(const orig_evento_t *e, uint8_t t, uint8_t rgb[3])
{
    uint16_t k = (uint16_t)e->a;
    uint8_t c;
    for (c = 0; c < 3; c++) {
        uint8_t s = e->dac ? e->dac[t * 3 + c] : 0;
        if (e->b == ORIG_RETRACE_FADEIN)
            rgb[c] = (uint8_t)(s < k ? s : k);
        else
            rgb[c] = (uint8_t)(s > k ? s - k : 0);
    }
}

/* Mayor componente de una paleta (0 si es NULL): bandera de los fundidos
 * en el paso k es "algun componente >= k". */
static uint8_t dac_max(const uint8_t *dac)
{
    uint16_t i;
    uint8_t m = 0;
    if (dac)
        for (i = 0; i < 768; i++)
            if (dac[i] > m)
                m = dac[i];
    return m;
}

static void sound(uint16_t hz)
{
    emite(ORIG_EV_SOUND, (int16_t)hz, 0, 0, 0, 0, 0);
}

static void nosound(void)
{
    emite(ORIG_EV_NOSOUND, 0, 0, 0, 0, 0, 0);
}

static void wait_ms(uint16_t ms)
{
    emite(ORIG_EV_WAIT, (int16_t)ms, ORIG_WAIT_MS, 0, 0, 0, 0);
}

static void WaitRetrace(void)
{
    emite(ORIG_EV_WAIT, (int16_t)G.ms_retrace, ORIG_WAIT_RETRACE, ORIG_RETRACE_NORMAL, 0, 0, 0);
}

/* El mismo WaitRetrace dentro de fadein / Fade_to_black(2): c dice de cual
 * (solo para la plataforma: el original no los distingue, pero el paso de
 * cada uno dura distinto en la maquina de referencia). */
static void WaitRetrace_fade(int16_t tipo)
{
    emite(ORIG_EV_WAIT, (int16_t)G.ms_retrace, ORIG_WAIT_RETRACE, tipo, 0, 0, 0);
}

static void show(void)
{
    emite(ORIG_EV_SHOW, G.os, 0, 0, 0, 0, 0);
}

static void setcol(uint8_t numcol, uint8_t r, uint8_t g, uint8_t b)
{
    emite(ORIG_EV_SETCOL, numcol, r, g, b, 0, 0);
}

static void borra_punto(uint8_t x, uint8_t y)
{
    emite(ORIG_EV_BORRA_PUNTO, x, y, 0, 0, 0, 0);
}

static void borra_punto_GROSO(uint8_t x, uint8_t y)
{
    emite(ORIG_EV_BORRA_PUNTO_GROSO, x, y, 0, 0, 0, 0);
}

static void fondo(void)
{
    /* BACK^:=ACT; MID^ :=BACK^; ACT := BACK^; */
    emite(ORIG_EV_FONDO, 0, 0, 0, 0, 0, 0);
}

static void borra_pantallas(void)
{
    /* fillchar (back^,64000,0); mid^:=back^; ACT:=BACK^; */
    emite(ORIG_EV_BORRA_PANTALLAS, 0, 0, 0, 0, 0, 0);
}

static char texto_buf[42];

static const char *entero(int32_t v)
{
    char tmp[12];
    uint8_t n = 0, i = 0;
    uint32_t u;
    if (v < 0) {
        texto_buf[i++] = '-';
        u = (uint32_t)0 - (uint32_t)v;
    } else
        u = (uint32_t)v;
    do {
        tmp[n++] = (char)('0' + (uint8_t)(u % 10u));
        u /= 10u;
    } while (u);
    while (n)
        texto_buf[i++] = tmp[--n];
    texto_buf[i] = 0;
    return texto_buf;
}

static void texto(int16_t x, int16_t y, const char *s, int32_t valor)
{
    emite(ORIG_EV_TEXT, x, y, 0, 0, valor, s);
}

/* Error de ejecucion de TP7: el programa original termina aca. */
static uint8_t runerror(uint8_t codigo)
{
    G.runerror = codigo;
    emite(ORIG_EV_RUNERROR, codigo, 0, 0, 0, 0, 0);
    return 1;
}

/* ---------------------------------------------------------------------- */
/* System: Random / Randomize de Turbo Pascal 7                            */

uint16_t orig_random(uint16_t rango)
{
    uint32_t s, lo, hi;
    uint16_t r;
    s = (uint32_t)G.RandSeed * 134775813UL + 1UL;
    G.RandSeed = (int32_t)s;
    /* high word de (RandSeed * rango), 32x16 como la RTL de TP */
    lo = (s & 0xFFFFUL) * (uint32_t)rango;
    hi = (s >> 16) * (uint32_t)rango;
    r = (uint16_t)((hi + (lo >> 16)) >> 16);
    emite(ORIG_EV_RANDOM, (int16_t)rango, (int16_t)r, 0, 0, 0, 0);
    return r;
}

void orig_randomize(void)
{
    G.RandSeed = G.semilla ? G.semilla() : 0;
    emite(ORIG_EV_RANDOMIZE, 0, 0, 0, 0, G.RandSeed, 0);
}

#define random orig_random
#define randomize orig_randomize

/* ---------------------------------------------------------------------- */
/* pantalla^                                                              */

/* ARITMETICA DE 16 BITS FUERA DEL LABERINTO (decision v2)
 * ---------------------------------------------------------
 * PACMAN.EXE direcciona pantalla^[f,c] como es:[ofs + (f-1)*29 + c] en 16
 * bits (pantalla^ queda en ofs = 0 por el heap de TP7).  La fila 21 cae en
 * el heap siguiente (modelado en orig_memoria_vecina, alcanzable en el
 * nivel 88); la fila 0 da la vuelta a ofs 0FFE3h+c (64 KB despues, memoria
 * de sprites/heap libre) y las filas >= 22 son pixeles de sprites.  Ni el
 * oraculo Pascal ni este motor modelan esas zonas: no son alcanzables
 * (ningun actor llega a la fila 1, y a la fila 20 solo en el nivel 88 sin
 * celda transitable debajo salvo con seg_sprite raro en la columna 8, que
 * no tiene actor encima en ningun nivel).  En vez de imitar la aritmetica
 * se cuenta cualquier acceso fuera de las filas 1..21 en G.fuera_modelo
 * (tests/oracle/c/trace_main.c falla si es != 0), de modo que el fuzz
 * detectaria el caso si alguna vez ocurriera. */
static uint8_t dentro_modelo(int16_t i)
{
    if (i < 1 + 1 * ORIG_FILA_BYTES || i >= 1 + 22 * ORIG_FILA_BYTES) {
        G.fuera_modelo++;
        return 0;
    }
    return 1;
}

uint8_t orig_celda(int16_t f, int16_t c)
{
    int16_t i = (int16_t)(1 + f * ORIG_FILA_BYTES + c);
    if (!dentro_modelo(i))
        return 0;
    return G.pantalla_mem[i];
}

static void pon_celda(int16_t f, int16_t c, uint8_t v)
{
    int16_t i = (int16_t)(1 + f * ORIG_FILA_BYTES + c);
    if (i < 0 || i >= (int16_t)ORIG_PANT_BYTES)
        return;
    G.pantalla_mem[i] = v;
}

static void pon_celda_juego(int16_t f, int16_t c, uint8_t v)
{
    int16_t i = (int16_t)(1 + f * ORIG_FILA_BYTES + c);
    if (!dentro_modelo(i))
        return;
    G.pantalla_mem[i] = v;
}

/* Memoria vecina de pantalla^ en PACMAN.EXE (con $R- el original lee las
 * filas 0 y 21, p. ej. no_abajo de un fantasma metido en la fila 20).
 * Heap de TP7 (granularidad 8, punteros normalizados):
 *   2 x 0FF00h de FSPRITE3 (cola de 1280 bytes nunca escrita = 0),
 *   pantalla^ (580 + 4 de relleno = 0),
 *   ReadSprites: cabecera GetMem(6) del primer sprite de PACMAN.DAT
 *   (PACA1.SPF: ancho 15, alto 13, ofs 0, seg = cfg.seg_sprite, relleno 0)
 *   y sus pixeles; los primeros 46 son 0.
 * O sea: fila 0 y fila 22 en cero (orig_celda devuelve 0 fuera del arreglo,
 * y la fila 22 solo se alcanza desde una celda transitable de la fila 21),
 * fila 21 = 00 00 00 00 0F 0D 00 00 seg_lo seg_hi 00 ...  Solo seg_lo puede
 * ser transitable (' ' ',' '.' 'n'), segun donde cargo DOS el programa
 * (seg_sprite = L + 37E7h; con LOADFIX L ~ 11A2h -> 4989h, no transitable).
 * Mismo modelo que arena_init del oraculo Pascal (--seg-sprite). */
void orig_memoria_vecina(void)
{
    uint8_t c;
    for (c = 0; c <= 29; c++)
        pon_celda(21, c, 0);
    pon_celda(21, 4, 15);
    pon_celda(21, 5, 13);
    pon_celda(21, 8, (uint8_t)(G.cfg.seg_sprite & 0xFFu));
    pon_celda(21, 9, (uint8_t)(G.cfg.seg_sprite >> 8));
}

/* pantalla^[i] := s  (asignacion de string[28]: longitud + caracteres) */
static void pon_fila(uint8_t f, const uint8_t *s)
{
    uint8_t n = s[0], k;
    if (n > 28)
        n = 28;
    pon_celda(f, 0, n);
    for (k = 1; k <= n; k++)
        pon_celda(f, k, s[k]);
}

/* ---------------------------------------------------------------------- */
/* PACMAN.PAS: sonidos y HUD                                               */

static void sonido_fantasma(void)
{
    uint16_t f;
    uint8_t t;
    uint16_t pasos = 0;
    for (t = 3; t <= 7; t++) {
        f = (uint16_t)(t * 100);
        do {
            f += 3;
            /* sound (f); wait_a_little_bit; */
            pasos++;
        } while (!(f > (uint16_t)((t + 3) * 100)));
    }
    /* nosound; */
    emite(ORIG_EV_BLOCK, ORIG_BLOQUE_SONIDO_FANTASMA, (int16_t)pasos,
          (int16_t)G.ms_beep, 0, 0, 0);
}

static void bip(void)
{
    if (G.sonido_pastilla) {
        sound(500);
        if (G.conta_sonido == 2) sound(600);
        if (G.conta_sonido == 4) sound(700);
        if (G.conta_sonido == 6) sound(800);
        if (G.conta_sonido == 8) sound(900);
        if (G.conta_sonido == 10) sound(1000);
        if (G.conta_sonido == 12) {
            nosound();
            G.sonido_pastilla = 0;
        }
        G.conta_sonido++;
    }
}

static void me_cagastes(void)
{
    uint16_t f;
    uint16_t pasos = 0;
    for (f = 600; f >= 300; f--) {
        /* sound (f); wait_a_little_bit; */
        pasos++;
    }
    for (f = 100; f <= 300; f++) {
        /* sound (f * 3); wait_a_little_bit; */
        pasos++;
    }
    /* nosound; */
    emite(ORIG_EV_BLOCK, ORIG_BLOQUE_ME_CAGASTES, (int16_t)pasos,
          (int16_t)G.ms_beep, 0, 0, 0);
}

uint16_t orig_bloque_pasos(uint8_t bloque)
{
    return bloque == ORIG_BLOQUE_SONIDO_FANTASMA ? 505u : 502u;
}

uint16_t orig_bloque_frecuencia(uint8_t bloque, uint16_t paso)
{
    if (bloque == ORIG_BLOQUE_SONIDO_FANTASMA) {
        /* t = 3..7, 101 pasos cada uno: f = t*100 + 3*(k+1) */
        uint16_t t = (uint16_t)(3u + paso / 101u);
        uint16_t k = (uint16_t)(paso % 101u);
        return (uint16_t)(t * 100u + 3u * (k + 1u));
    }
    if (paso <= 300u)
        return (uint16_t)(600u - paso);        /* 600 downto 300 */
    return (uint16_t)((100u + (paso - 301u)) * 3u);   /* 100..300, *3 */
}

static void Scoreme(void)
{
    /* TextATTr := 64 + White; GOTOXY(10,1); Write(puntaje); */
    texto(10, 1, entero(G.puntaje), G.puntaje);
}

static void Scoreme2(void)
{
    texto(30, 1, entero(G.puntaje2), G.puntaje2);
}

static void muestra_vidas(void)
{
    emite(ORIG_EV_MUESTRA_VIDAS, G.vidas, G.vidas2, 0, 0, 0, 0);
    /* TextATTr := 64 + White; gotoxy (5,1); Write(vidas); */
    texto(5, 1, entero(G.vidas), G.vidas);
    /* gotoxy (25,1); Write(vidas2); */
    texto(25, 1, entero(G.vidas2), G.vidas2);
}

/* fadein (dac) por valor: el aux de cada componente en el paso k es
 * min(dac, k); bandera = algun dac >= k.  Mismo setcol/WaitRetrace.
 * k es de 16 bits: con un componente 255 TP hace 256 pasadas y termina (la
 * ultima con bandera = false); un contador byte no terminaria nunca.  Con
 * los .COL reales (maximo 63) da lo mismo. */
static void fadein(const uint8_t *dac)
{
    uint16_t k = 0;
    uint8_t bandera;
    uint16_t t;
    if (G.fade_compacto) {
        uint8_t m = dac_max(dac);
        do {
            k++;
            bandera = (uint8_t)(m >= k);
            fade_paso(dac, k, ORIG_RETRACE_FADEIN);
            WaitRetrace_fade(ORIG_RETRACE_FADEIN);
        } while (bandera);
        return;
    }
    do {
        k++;
        bandera = 0;
        for (t = 0; t <= 255; t++) {
            uint8_t r = dac ? dac[t * 3] : 0;
            uint8_t g = dac ? dac[t * 3 + 1] : 0;
            uint8_t b = dac ? dac[t * 3 + 2] : 0;
            uint8_t ar = (uint8_t)(r < k ? r : k), ag = (uint8_t)(g < k ? g : k),
                    ab = (uint8_t)(b < k ? b : k);
            if (r >= k) bandera = 1;
            if (g >= k) bandera = 1;
            if (b >= k) bandera = 1;
            setcol((uint8_t)t, ar, ag, ab);
        }
        WaitRetrace_fade(ORIG_RETRACE_FADEIN);
    } while (bandera);
}

/* Fade_to_black2 (dac) por valor: componente en el paso k = max(dac-k,0) */
static void Fade_to_black2(const uint8_t *dac)
{
    uint16_t k = 0;
    uint8_t bandera;
    uint16_t t;
    if (G.fade_compacto) {
        uint8_t m = dac_max(dac);
        do {
            k++;
            bandera = (uint8_t)(m >= k);
            fade_paso(dac, k, ORIG_RETRACE_FADEOUT);
            WaitRetrace_fade(ORIG_RETRACE_FADEOUT);
        } while (bandera);
        return;
    }
    do {
        k++;
        bandera = 0;
        for (t = 0; t <= 255; t++) {
            uint8_t r = dac ? dac[t * 3] : 0;
            uint8_t g = dac ? dac[t * 3 + 1] : 0;
            uint8_t b = dac ? dac[t * 3 + 2] : 0;
            if (r >= k) bandera = 1;
            if (g >= k) bandera = 1;
            if (b >= k) bandera = 1;
            setcol((uint8_t)t, (uint8_t)(r > k ? r - k : 0),
                   (uint8_t)(g > k ? g - k : 0), (uint8_t)(b > k ? b - k : 0));
        }
        WaitRetrace_fade(ORIG_RETRACE_FADEOUT);
    } while (bandera);
}

/* Fade_to_black (PACMAN.PAS 499-540): igual a Fade_to_black2 mas una
 * variable 'vol' que no se usa (resto del volumen del MOD).  Mismos setcol
 * y WaitRetrace. */
static void Fade_to_black(const uint8_t *dac)
{
    Fade_to_black2(dac);
}

/* ---------------------------------------------------------------------- */
/* PAC2.PAS                                                                */

uint8_t orig_en_foco(tipo_pacman *pac)
{
    uint8_t X, Y, x1, y1;
    if (pac->dx > 0) {
        X = (uint8_t)(pac->px / 11u);
        x1 = (uint8_t)((uint16_t)(pac->px + 10u) / 11u);
    } else {
        X = (uint8_t)((uint16_t)(pac->px + 10u) / 11u);
        x1 = (uint8_t)(pac->px / 11u);
    }

    if (pac->dy > 0) {
        Y = (uint8_t)(pac->py / 9u);
        y1 = (uint8_t)((uint16_t)(pac->py + 8u) / 9u);
    } else {
        Y = (uint8_t)((uint16_t)(pac->py + 8u) / 9u);
        y1 = (uint8_t)(pac->py / 9u);
    }

    if ((X == x1) && (Y == y1)) return 1; else return 0;
}
#define en_foco orig_en_foco

void orig_posXY(tipo_pacman pac, uint8_t *x, uint8_t *y)
{
    if (pac.dx > 0)
        *x = (uint8_t)(pac.px / 11u);
    else
        *x = (uint8_t)((uint16_t)(pac.px + 10u) / 11u);

    if (pac.dy > 0)
        *y = (uint8_t)(pac.py / 9u);
    else
        *y = (uint8_t)((uint16_t)(pac.py + 8u) / 9u);
}
#define posXY orig_posXY

static uint8_t no_arriba(uint8_t x, uint8_t y)
{
    uint8_t c = orig_celda((int16_t)(y - 1), x);
    if ((c == 32) || (c == 46) || (c == 44) || (c == 'n'))
        return 1; else return 0;
}

static uint8_t no_abajo(uint8_t x, uint8_t y)
{
    uint8_t c = orig_celda((int16_t)(y + 1), x);
    if ((c == 32) || (c == 46) || (c == 44) || (c == 'n'))
        return 1; else return 0;
}

static uint8_t no_derecha(uint8_t x, uint8_t y)
{
    uint8_t c = orig_celda(y, (int16_t)(x + 1));
    if ((c == 32) || (c == 46) || (c == '*') || (c == 44) || (c == 'n'))
        return 1; else return 0;
}

static uint8_t no_izquierda(uint8_t x, uint8_t y)
{
    uint8_t c = orig_celda(y, (int16_t)(x - 1));
    if ((c == 32) || (c == 46) || (c == '*') || (c == 44) || (c == 'n'))
        return 1; else return 0;
}

uint8_t orig_si_avanza(tipo_pacman pac)
{
    uint8_t x, y;
    posXY(pac, &x, &y);
    if (((no_izquierda(x, y)) && (pac.dx == -1)) ||
        ((no_derecha(x, y)) && (pac.dx == 1)) ||
        ((no_arriba(x, y)) && (pac.dy == -1)) ||
        ((no_abajo(x, y)) && (pac.dy == 1)))
        return 1; else return 0;
}
#define si_avanza orig_si_avanza

static void normal(uint8_t a, uint8_t b, uint8_t i, uint8_t d,
                   uint8_t *direccion, tipo_pacman m, tipo_pacman p)
{
    if (!a && !b && d && !i)
        *direccion = 4;

    if (!a && !b && !d && i)
        *direccion = 3;

    if (a && !b && !d && !i)
        *direccion = 1;

    if (!a && b && !d && !i)
        *direccion = 2;

    if (!a && b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 2;
    }

    if (!a && b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 2;
    }

    if (a && !b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 1;
    }

    if (a && !b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 1;
    }

    if (!a && b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.px < p.px) *direccion = 4;
                else *direccion = 3;
                break;
        case 2: if (m.py < p.py) *direccion = 2;
                else if (m.px < p.px) *direccion = 4;
                else *direccion = 3;
                break;
        }
    }

    if (a && !b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.px < p.px) *direccion = 4;
                else *direccion = 3;
                break;
        case 2: if (m.py > p.py) *direccion = 1;
                else if (m.px < p.px) *direccion = 4;
                else *direccion = 3;
                break;
        }
    }

    if (a && b && !d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < p.py) *direccion = 2;
                else *direccion = 1;
                break;
        case 2: if (m.px > p.px) *direccion = 3;
                else if (m.py < p.py) *direccion = 2;
                else *direccion = 1;
                break;
        }
    }

    if (a && b && d && !i) {
        if ((m.px == 154) && (m.py == 171)) *direccion = 1;
        else {
            *direccion = (uint8_t)(random(2) + 1);
            switch (*direccion) {
            case 1: if (m.py < p.py) *direccion = 2;
                    else *direccion = 1;
                    break;
            case 2: if (m.px < p.px) *direccion = 4;
                    else if (m.py < p.py) *direccion = 2;
                    else *direccion = 1;
                    break;
            }
        }
    }

    if (a && b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < p.py) *direccion = 2;
                else *direccion = 1;
                break;
        case 2: if (m.px < p.px) *direccion = 4;
                else *direccion = 3;
                break;
        }
    }

    if ((m.px == 154) && (m.py == 81)) *direccion = 1;
}

static void cagado(uint8_t a, uint8_t b, uint8_t i, uint8_t d,
                   uint8_t *direccion, tipo_pacman m, tipo_pacman p)
{
    if (!a && !b && d && !i)
        *direccion = 4;

    if (!a && !b && !d && i)
        *direccion = 3;

    if (a && !b && !d && !i)
        *direccion = 1;

    if (!a && b && !d && !i)
        *direccion = 2;

    if (!a && b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.px < p.px) *direccion = 3;
                else *direccion = 4;
                break;
        case 2: if (m.py > p.py) *direccion = 2;
                else if (m.px < p.px) *direccion = 3;
                else *direccion = 4;
                break;
        }
    }

    if (a && !b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.px < p.px) *direccion = 3;
                else *direccion = 4;
                break;
        case 2: if (m.py < p.py) *direccion = 1;
                else if (m.px < p.px) *direccion = 3;
                else *direccion = 4;
                break;
        }
    }

    if (a && b && !d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < p.py) *direccion = 1;
                else *direccion = 2;
                break;
        case 2: if (m.px < p.px) *direccion = 3;
                else if (m.py < p.py) *direccion = 1;
                else *direccion = 2;
                break;
        }
    }

    if (a && b && d && !i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < p.py) *direccion = 1;
                else *direccion = 2;
                break;
        case 2: if (m.px > p.px) *direccion = 4;
                else if (m.py < p.py) *direccion = 1;
                else *direccion = 2;
                break;
        }
    }

    if (a && b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < p.py) *direccion = 1;
                else *direccion = 2;
                break;
        case 2: if (m.px < p.px) *direccion = 3;
                else *direccion = 4;
                break;
        }
    }

    if (!a && b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 2;
    }

    if (!a && b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 2;
    }

    if (a && !b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 1;
    }

    if (a && !b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 1;
    }
}

static void ojitos(uint8_t a, uint8_t b, uint8_t i, uint8_t d,
                   uint8_t *direccion, tipo_pacman m, tipo_pacman p)
{
    (void)p;
    if (!a && !b && d && !i)
        *direccion = 4;

    if (!a && !b && !d && i)
        *direccion = 3;

    if (a && !b && !d && !i)
        *direccion = 1;

    if (!a && b && !d && !i)
        *direccion = 2;

    if (!a && b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 2;
    }

    if (!a && b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 2;
    }

    if (a && !b && !d && i) {
        if (m.dx == 0) *direccion = 3;
        else *direccion = 1;
    }

    if (a && !b && d && !i) {
        if (m.dx == 0) *direccion = 4;
        else *direccion = 1;
    }

    if (!a && b && d && i) {
        if (m.px == 154) *direccion = 2;
        else {
            *direccion = (uint8_t)(random(2) + 1);
            switch (*direccion) {
            case 1: if (m.px < 154) *direccion = 4;
                    else *direccion = 3;
                    break;
            case 2: if (m.py < 81) *direccion = 2;
                    else if (m.px < 154) *direccion = 4;
                    else *direccion = 3;
                    break;
            }
        }
    }

    if (a && !b && d && i) {
        if (m.px == 154) *direccion = 1;
        else {
            *direccion = (uint8_t)(random(2) + 1);
            switch (*direccion) {
            case 1: if (m.px < 154) *direccion = 4;
                    else *direccion = 3;
                    break;
            case 2: if (m.py > 81) *direccion = 1;
                    else if (m.px < 154) *direccion = 4;
                    else *direccion = 3;
                    break;
            }
        }
    }

    if (a && b && !d && i) {
        if (m.py == 81) *direccion = 3;
        else {
            *direccion = (uint8_t)(random(2) + 1);
            switch (*direccion) {
            case 1: if (m.py < 81) *direccion = 2;
                    else *direccion = 1;
                    break;
            case 2: if (m.px > 154) *direccion = 3;
                    else if (m.py < 81) *direccion = 2;
                    else *direccion = 1;
                    break;
            }
        }
    }

    if (a && b && d && !i) {
        if (m.py == 81) *direccion = 4;
        else {
            *direccion = (uint8_t)(random(2) + 1);
            switch (*direccion) {
            case 1: if (m.py < 81) *direccion = 2;
                    else *direccion = 1;
                    break;
            case 2: if (m.px < 154) *direccion = 4;
                    else if (m.py < 81) *direccion = 2;
                    else *direccion = 1;
                    break;
            }
        }
    }

    if (a && b && d && i) {
        *direccion = (uint8_t)(random(2) + 1);
        switch (*direccion) {
        case 1: if (m.py < 81) *direccion = 2;
                else *direccion = 1;
                break;
        case 2: if (m.px < 154) *direccion = 4;
                else *direccion = 3;
                break;
        }

        if (m.py == 79) {
            if (m.px < 154) *direccion = 4;
            else *direccion = 3;
        }

        if (m.px == 154) {
            if (m.py < 81) *direccion = 2;
            else *direccion = 1;
        }
    }

    if ((m.px == 154) && (m.py == 63)) *direccion = 2;

    if ((m.py == 99) && (m.px > 108) && (m.px < 199)) *direccion = 3;
    if (((m.px == 110) || (m.px == 198)) && (m.py > 62) && (m.py < 100)) *direccion = 1;

    if ((m.py == 63) && (m.px == 110)) *direccion = 4;
    if ((m.py == 63) && (m.px == 198)) *direccion = 3;
}

/* ---------------------------------------------------------------------- */
/* MONSTER1.INC                                                            */

static void ciclo_Monstruos(tipo_pacman *m, tipo_pacman *p, uint8_t *posm,
                            uint8_t estado)
{
    uint8_t direccion;
    uint8_t a, b, d, i;
    uint8_t x, y;

    /* local sin inicializar: ver MODELO PILA */
    if (G.cfg.modelo_direccion == ORIG_DIR_PILA)
        direccion = G.cfg.cs_hi;
    else if (G.cfg.modelo_direccion == ORIG_DIR_PERSISTE)
        direccion = G.direccion_persiste;
    else
        direccion = 0;

    posXY(*m, &x, &y);
    a = no_arriba(x, y);
    b = no_abajo(x, y);
    d = no_derecha(x, y);
    i = no_izquierda(x, y);

    switch (estado) {
    case 1:
        normal(a, b, i, d, &direccion, *m, *p);
        if (direccion == 1) {
            if (a) {
                m->dy = -1;
                m->dx = 0;
                *posm = 25;
            }
        }

        if (direccion == 2) {
            if (b) {
                m->dy = 1;
                m->dx = 0;
                *posm = 27;
            }
        }

        if (direccion == 3) {
            if (i) {
                m->dy = 0;
                m->dx = -1;
                *posm = 31;
            }
        }

        if (direccion == 4) {
            if (d) {
                m->dy = 0;
                m->dx = 1;
                *posm = 29;
            }
        }
        break;

    case 0:
        cagado(a, b, i, d, &direccion, *m, *p);
        if (direccion == 1) {
            if (a) {
                m->dy = -1;
                m->dx = 0;
                *posm = 66;
            }
        }

        if (direccion == 2) {
            if (b) {
                m->dy = 1;
                m->dx = 0;
                *posm = 66;
            }
        }

        if (direccion == 3) {
            if (i) {
                m->dy = 0;
                m->dx = -1;
                *posm = 66;
            }
        }

        if (direccion == 4) {
            if (d) {
                m->dy = 0;
                m->dx = 1;
                *posm = 66;
            }
        }
        break;

    case 2:
        ojitos(a, b, i, d, &direccion, *m, *p);
        if (direccion == 1) {
            if (a) {
                m->dy = -1;
                m->dx = 0;
                *posm = 68;
            }
        }

        if (direccion == 2) {
            if (b) {
                m->dy = 1;
                m->dx = 0;
                *posm = 69;
            }
        }

        if (direccion == 3) {
            if (i) {
                m->dy = 0;
                m->dx = -1;
                *posm = 71;
            }
        }

        if (direccion == 4) {
            if (d) {
                m->dy = 0;
                m->dx = 1;
                *posm = 70;
            }
        }
        break;
    }

    G.direccion_persiste = direccion;
}

/* ---------------------------------------------------------------------- */
/* CICLO1.INC                                                              */

static void ciclo_PACMAN(tipo_pacman *pac)
{
    uint8_t x, y;
    posXY(*pac, &x, &y);
    if (G.presionada[72]) {
        if (no_arriba(x, y)) {
            pac->dy = -1;
            pac->dx = 0;
            G.posicion = 0;
        } else {
            if (pac->dy < 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion = 0;
            }
        }
    }

    if (G.presionada[80]) {
        if (no_abajo(x, y)) {
            pac->dy = 1;
            pac->dx = 0;
            G.posicion = 4;
        } else {
            if (pac->dy > 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion = 4;
            }
        }
    }

    if (G.presionada[75]) {
        if (no_izquierda(x, y)) {
            pac->dy = 0;
            pac->dx = -1;
            G.posicion = 12;
        } else {
            if (pac->dx < 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion = 12;
            }
        }
    }

    if (G.presionada[77]) {
        if (no_derecha(x, y)) {
            pac->dy = 0;
            pac->dx = 1;
            G.posicion = 8;
        } else {
            if (pac->dx > 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion = 8;
            }
        }
    }

    if (G.presionada[2]) G.perdi_vida = 1;

    switch (orig_celda(y, x)) {
    case 'n':
        pon_celda_juego(y, x, 32);
        borra_punto_GROSO((uint8_t)(x - 1), (uint8_t)(y - 1));
        G.puntaje += 10;
        G.cantidad--;
        Scoreme();
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        if (G.velp > 1) G.velp--;
        break;

    case 46:
        pon_celda_juego(y, x, 32);
        borra_punto((uint8_t)(x - 1), (uint8_t)(y - 1));
        G.puntaje += 10;
        G.cantidad--;
        Scoreme();
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        break;

    case 44:
        pon_celda_juego(y, x, 32);
        borra_punto_GROSO((uint8_t)(x - 1), (uint8_t)(y - 1));
        setcol(248, 0, 0, 63);
        G.puntaje += 20;
        Scoreme();
        G.cantidad--;
        G.ultimo = 1;
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;

        if (G.st == 1) {
            G.velm = (uint8_t)(G.guarda_velm + 2);
            G.st = 0;
            G.posm = 66;
        }

        if (G.st2 == 1) {
            G.velm2 = (uint8_t)(G.guarda_velm + 2);
            G.st2 = 0;
            G.posm2 = 66;
        }

        if (G.st3 == 1) {
            G.velm3 = (uint8_t)(G.guarda_velm + 2);
            G.st3 = 0;
            G.posm3 = 66;
        }

        if (G.st4 == 1) {
            G.velm4 = (uint8_t)(G.guarda_velm + 2);
            G.st4 = 0;
            G.posm4 = 66;
        }

        G.conta_morfar = G.dificultad;
        G.cuanto = 1;
        break;
    }
}

static void ciclo_PACMAN2(tipo_pacman *pac)
{
    uint8_t x2, y2;
    posXY(*pac, &x2, &y2);
    /* S -> W */
    if (G.presionada[17]) {
        if (no_arriba(x2, y2)) {
            pac->dy = -1;
            pac->dx = 0;
            G.posicion2 = 76;
        } else {
            if (pac->dy < 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion2 = 76;
            }
        }
    }

    if (G.presionada[31]) {
        if (no_abajo(x2, y2)) {
            pac->dy = 1;
            pac->dx = 0;
            G.posicion2 = 80;
        } else {
            if (pac->dy > 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion2 = 80;
            }
        }
    }

    /* Z -> A */
    if (G.presionada[30]) {
        if (no_izquierda(x2, y2)) {
            pac->dy = 0;
            pac->dx = -1;
            G.posicion2 = 88;
        } else {
            if (pac->dx < 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion2 = 88;
            }
        }
    }

    /* C -> D */
    if (G.presionada[32]) {
        if (no_derecha(x2, y2)) {
            pac->dy = 0;
            pac->dx = 1;
            G.posicion2 = 84;
        } else {
            if (pac->dx > 0) {
                pac->dy = 0;
                pac->dx = 0;
                G.posicion2 = 84;
            }
        }
    }

    if (G.presionada[3]) G.perdi_vida2 = 1;

    switch (orig_celda(y2, x2)) {
    case 'n':
        pon_celda_juego(y2, x2, 32);
        borra_punto_GROSO((uint8_t)(x2 - 1), (uint8_t)(y2 - 1));
        G.puntaje2 += 10;
        G.cantidad--;
        Scoreme2();
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        if (G.velp2 > 1) G.velp2--;
        break;

    case 46:
        pon_celda_juego(y2, x2, 32);
        borra_punto((uint8_t)(x2 - 1), (uint8_t)(y2 - 1));
        G.puntaje2 += 10;
        G.cantidad--;
        Scoreme2();
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        break;

    case 44:
        pon_celda_juego(y2, x2, 32);
        borra_punto_GROSO((uint8_t)(x2 - 1), (uint8_t)(y2 - 1));
        setcol(248, 0, 0, 63);
        G.puntaje2 += 20;
        Scoreme2();
        G.cantidad--;
        G.ultimo = 2;
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;

        if (G.st == 1) {
            G.velm = (uint8_t)(G.guarda_velm + 2);
            G.st = 0;
            G.posm = 66;
        }

        if (G.st2 == 1) {
            G.velm2 = (uint8_t)(G.guarda_velm + 2);
            G.st2 = 0;
            G.posm2 = 66;
        }

        if (G.st3 == 1) {
            G.velm3 = (uint8_t)(G.guarda_velm + 2);
            G.st3 = 0;
            G.posm3 = 66;
        }

        if (G.st4 == 1) {
            G.velm4 = (uint8_t)(G.guarda_velm + 2);
            G.st4 = 0;
            G.posm4 = 66;
        }

        G.conta_morfar = G.dificultad;
        G.cuanto = 1;
        break;
    }
}

void orig_dibuja_laberinto(void)
{
    uint8_t X, Y;

    G.cantidad = 0;
    G.onscreen[1].on = 1;
    for (X = 1; X <= 28; X++)
        for (Y = 1; Y <= 20; Y++) {
            switch (orig_celda(Y, X)) {
            case 200: G.posicion = 18; break;
            case 201: G.posicion = 20; break;
            case 187: G.posicion = 19; break;
            case 188: G.posicion = 17; break;
            case 205: G.posicion = 16; break;
            case 186: G.posicion = 21; break;
            case 32:  G.posicion = 22; break;
            case 46:  G.posicion = 23;
                      G.cantidad++;
                      break;
            case 44:  G.posicion = 24;
                      G.cantidad++;
                      break;
            case 181: G.posicion = 64; break;
            case 198: G.posicion = 63; break;
            case 202: G.posicion = 58; break;
            case 203: G.posicion = 57; break;
            case 204: G.posicion = 59; break;
            case 208: G.posicion = 62; break;
            case 210: G.posicion = 61; break;
            case 185: G.posicion = 60; break;
            case 206: G.posicion = 104; break;
            case 61:  G.posicion = 65; break;
            case '<': G.posicion = 106; break;
            case '>': G.posicion = 107; break;
            case 'm': G.posicion = 105; break;
            case 'n': G.posicion = 93;
                      G.cantidad++;
                      break;
            }
            G.onscreen[1].x = (int16_t)(X * 11);
            G.onscreen[1].y = (int16_t)(Y * 9);
            G.onscreen[1].num = G.posicion;
            G.os = 2;
            show();
        }

    fondo();

    /* MUESTRA LA CANTIDAD DE VIDAS EN LA PANTALLA */
    G.onscreen[1].num = 9;
    G.onscreen[1].y = -1;

    G.onscreen[1].x = 18;
    show();

    G.onscreen[1].num = 85;
    G.onscreen[1].x = 178;
    show();

    fondo();

    G.onscreen[1].on = 0;
}

void orig_cargar_nivel(uint8_t nivel)
{
    const uint8_t *p;
    uint8_t k, n;

    /* reset; seek (archivo,nivel); read: PACMAN.LVL tiene 101 registros
       (0..100).  Con nivel >= 101 (modo test) el read no completa el
       registro y con $I+ (el EXE llama a IOCheck, 06E6:04F4, tras cada E/S)
       termina con Runtime error 100. */
    if (nivel > 100) {
        runerror(100);
        return;
    }
    p = G.lvl + (uint32_t)nivel * ORIG_REG_BYTES;

    /* seek (archivo,nivel); read (archivo,p); */
    G.dificultad = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));

    for (k = 1; k <= 20; k++)
        pon_fila(k, p + 4 + (k - 1) * ORIG_FILA_BYTES);   /* pantalla^[k] := p.p[k] */
    G.velm = p[3];
    G.velm2 = p[3];
    G.velm3 = p[3];
    G.velm4 = p[3];
    G.guarda_velm = p[3];

    G.velp = p[2];
    G.velp2 = p[2];

    G.ret_fino_m = p[585];
    G.ret_fino_p = p[584];

    n = p[586];
    if (n > 40) n = 40;
    for (k = 0; k <= n; k++)
        G.titulo[k] = k ? p[586 + k] : n;
}

/* Un cuerpo del repeat de main_loop2 (WaitRetrace incluido).
 * Devuelve el valor del until. */
uint8_t orig_main_loop2_iter(void)
{
    WaitRetrace();
    G.c_principal++;

    /* CONTADORES VELOCIDAD DEL PACMAN 1 Y 2 */
    G.conta2++;
    G.conta3++;

    /* CONTADORES VELOCIDAD DE  LOS MONSTRUOS */
    G.contam1++;
    G.contam2++;
    G.contam3++;
    G.contam4++;

    /* byte mod byte: con velp = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velp == 0) return runerror(200);
    if (G.c_principal % G.velp == 0) {
        if (G.conta2 >= G.ret_fino_p) {
            G.conta2 = 0;
            G.avanzap = 0;
        } else {
            G.avanzap = 1;
        }
    } else
        G.avanzap = 0;

    /* byte mod byte: con velp2 = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velp2 == 0) return runerror(200);
    if (G.c_principal % G.velp2 == 0) {
        if (G.conta3 >= G.ret_fino_p) {
            G.conta3 = 0;
            G.avanzap2 = 0;
        } else {
            G.avanzap2 = 1;
        }
    } else
        G.avanzap2 = 0;

    /* byte mod byte: con velm = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velm == 0) return runerror(200);
    if (G.c_principal % G.velm == 0) {
        if (G.contam1 >= G.ret_fino_m) {
            G.contam1 = 0;
            G.avanzam = 0;
        } else {
            G.avanzam = 1;
        }
    } else
        G.avanzam = 0;

    /* byte mod byte: con velm2 = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velm2 == 0) return runerror(200);
    if (G.c_principal % G.velm2 == 0) {
        if (G.contam2 >= G.ret_fino_m) {
            G.contam2 = 0;
            G.avanzam2 = 0;
        } else {
            G.avanzam2 = 1;
        }
    } else
        G.avanzam2 = 0;

    /* byte mod byte: con velm3 = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velm3 == 0) return runerror(200);
    if (G.c_principal % G.velm3 == 0) {
        if (G.contam3 >= G.ret_fino_m) {
            G.contam3 = 0;
            G.avanzam3 = 0;
        } else {
            G.avanzam3 = 1;
        }
    } else
        G.avanzam3 = 0;

    /* byte mod byte: con velm4 = 0 (registro 0 de PACMAN.LVL, modo test con
       nivel 0) TP7 cae en INT 0 -> Runtime error 200 */
    if (G.velm4 == 0) return runerror(200);
    if (G.c_principal % G.velm4 == 0) {
        if (G.contam4 >= G.ret_fino_m) {
            G.contam4 = 0;
            G.avanzam4 = 0;
        } else {
            G.avanzam4 = 1;
        }
    } else
        G.avanzam4 = 0;

    /* CONTADORES PARA DETERMINAR EN QUE CUADRO DE LA ANIMACION DEBE
       ESTAR CADA UNO DE LOS SPRITES */
    G.contador++;
    if (G.contador >= 12) G.contador = 0;
    G.divisor = (uint8_t)(G.contador / 3);

    G.contam++;
    if (G.contam >= 60) G.contam = 0;
    G.divimons = (uint8_t)(G.contam / 30);

    if (G.vidas > 0) {
        /* SI EL PACMAN SE ENCUENTRA EN UN CUADRADO ENTONCES QUE HAGA EL CICLO */
        if (en_foco(&G.p1)) ciclo_PACMAN(&G.p1);
        /* SI PUEDE AVANZAR EL PACMAN 1, QUE AVANCE */

        if (!G.perdi_vida) {
            if (si_avanza(G.p1))
                if (G.avanzap) {
                    G.p1.px = (uint16_t)((int32_t)G.p1.px + G.p1.dx);
                    G.p1.py = (uint16_t)((int32_t)G.p1.py + G.p1.dy);
                }
        } else {
            G.cm1++;
            switch (G.cm1) {
            case 20: G.onscreen[0].num = 3; break;
            case 40: G.onscreen[0].num = 11; break;
            case 60: G.onscreen[0].num = 7; break;
            case 80: G.onscreen[0].num = 13; break;
            case 100: G.onscreen[0].num = 3; break;
            case 120: G.onscreen[0].num = 11; break;
            case 140: G.onscreen[0].num = 7; break;
            case 160: G.onscreen[0].num = 13; break;
            case 180: G.onscreen[0].num = 3; break;
            case 200: G.onscreen[0].num = 11; break;
            case 220: G.onscreen[0].num = 7; break;

            case 300:
                G.onscreen[0].on = 0;
                G.vidas = (uint8_t)(G.vidas - 1);
                muestra_vidas();
                break;

            case 340:
                G.x = 13;
                G.y = 11;
                G.p1.px = (uint16_t)(G.x * 11);
                G.p1.py = (uint16_t)(G.y * 9);
                G.p1.dx = -1;
                G.p1.dy = 0;
                G.posicion = 12;
                break;
            case 390:
                G.onscreen[0].on = 1;
                G.onscreen[0].num = 13;
                break;
            case 430:
                G.perdi_vida = 0;
                G.cm1 = 0;
                G.conta_inmunidad_1 = 300;
                break;
            }
        }

        if (G.conta_inmunidad_1 > 0) {
            G.conta_inmunidad_1--;
            G.onscreen[0].on = G.s;
            if (G.conta_inmunidad_1 == 0) G.onscreen[0].on = 1;
        }

        /* POSICIONAMIENTO EN LA PANTALLA DEL PACMAN 1 */
        if (G.p1.px < 12) {
            G.p1.px = 296;
            G.onscreen[0].on = 0;
            show();
            G.onscreen[0].on = 1;
        }

        if (G.p1.px > 296) {
            G.p1.px = 12;
            G.onscreen[0].on = 0;
            show();
            G.onscreen[0].on = 1;
        }

        if (!G.perdi_vida) G.onscreen[0].num = (int16_t)(G.posicion + G.divisor);

        G.onscreen[0].x = (int16_t)((int32_t)G.p1.px - 2);
        G.onscreen[0].y = (int16_t)((int32_t)G.p1.py - 2);

        /* EN ESTA PARTE COMPRUEBO SI COLISIONA CON UN MONSTRUO....
           SI ESTADO = 1 ENTONCES PIERDO VIDA
           SI NO ME MORFO UN FANTASMITA */
        /* PACMAN.EXE suma y compara en 16 bits sin signo (add/sub ax, ja/jc). */
        if ((G.m.px < (uint16_t)(G.p1.px + 7u)) &&
            (G.m.px > (uint16_t)(G.p1.px - 7u)) &&
            (G.m.py < (uint16_t)(G.p1.py + 6u)) &&
            (G.m.py > (uint16_t)(G.p1.py - 6u)) &&
            (!G.perdi_vida))
            switch (G.st) {
            case 1:
                if (G.conta_inmunidad_1 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida = 1;
                        me_cagastes();
                    }
                break;
            case 0:
                G.st = 2;
                G.onscreen[1].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje = G.puntaje + 200; break;
                case 2: G.puntaje = G.puntaje + 400; break;
                case 3: G.puntaje = G.puntaje + 800; break;
                case 4:
                    G.puntaje = G.puntaje + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[1].num = 103;
                        G.vidas = (uint8_t)(G.vidas + 1);
                        G.conta_morfados = 0;
                        muestra_vidas();
                    }
                    break;
                }
                G.onscreen[0].on = 0;
                show();

                sonido_fantasma();

                G.onscreen[1].num = 92;
                show();

                G.onscreen[0].on = 1;
                G.cuanto++;
                G.posm = 68;
                Scoreme();
                G.velm = 1;
                break;
            }

        if ((G.m2.px < (uint16_t)(G.p1.px + 7u)) &&
            (G.m2.px > (uint16_t)(G.p1.px - 7u)) &&
            (G.m2.py < (uint16_t)(G.p1.py + 6u)) &&
            (G.m2.py > (uint16_t)(G.p1.py - 6u)) &&
            (!G.perdi_vida))
            switch (G.st2) {
            case 1:
                if (G.conta_inmunidad_1 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida = 1;
                        me_cagastes();
                    }
                break;
            case 0:
                G.st2 = 2;
                G.onscreen[2].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje = G.puntaje + 200; break;
                case 2: G.puntaje = G.puntaje + 400; break;
                case 3: G.puntaje = G.puntaje + 800; break;
                case 4:
                    G.puntaje = G.puntaje + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[2].num = 103;
                        G.vidas = (uint8_t)(G.vidas + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[0].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[2].num = 92;
                show();

                G.cuanto++;
                G.onscreen[0].on = 1;
                G.posm2 = 68;
                Scoreme();
                G.velm2 = 1;
                break;
            }

        if ((G.m3.px < (uint16_t)(G.p1.px + 7u)) &&
            (G.m3.px > (uint16_t)(G.p1.px - 7u)) &&
            (G.m3.py < (uint16_t)(G.p1.py + 6u)) &&
            (G.m3.py > (uint16_t)(G.p1.py - 6u)) &&
            (!G.perdi_vida))
            switch (G.st3) {
            case 1:
                if (G.conta_inmunidad_1 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida = 1;
                        me_cagastes();
                    }
                break;
            case 0:
                G.st3 = 2;
                G.onscreen[3].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje = G.puntaje + 200; break;
                case 2: G.puntaje = G.puntaje + 400; break;
                case 3: G.puntaje = G.puntaje + 800; break;
                case 4:
                    G.puntaje = G.puntaje + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[3].num = 103;
                        G.vidas = (uint8_t)(G.vidas + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[0].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[3].num = 92;
                show();

                G.cuanto++;
                G.onscreen[0].on = 1;
                G.posm3 = 68;
                Scoreme();
                G.velm3 = 1;
                break;
            }

        if ((G.m4.px < (uint16_t)(G.p1.px + 7u)) &&
            (G.m4.px > (uint16_t)(G.p1.px - 7u)) &&
            (G.m4.py < (uint16_t)(G.p1.py + 6u)) &&
            (G.m4.py > (uint16_t)(G.p1.py - 6u)) &&
            (!G.perdi_vida))
            switch (G.st4) {
            case 1:
                if (G.conta_inmunidad_1 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida = 1;
                        me_cagastes();
                    }
                break;
            case 0:
                G.st4 = 2;
                G.onscreen[4].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje = G.puntaje + 200; break;
                case 2: G.puntaje = G.puntaje + 400; break;
                case 3: G.puntaje = G.puntaje + 800; break;
                case 4:
                    G.puntaje = G.puntaje + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[4].num = 103;
                        G.vidas = (uint8_t)(G.vidas + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[0].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[4].num = 92;
                show();
                G.cuanto++;
                G.onscreen[0].on = 1;
                G.posm4 = 68;
                Scoreme();
                G.velm4 = 1;
                break;
            }
    } /* super if */

    if (G.vidas2 > 0) {
        /* SI EL PACMAN2 SE ENCUENTRA EN UN CUADRADO ENTONCES QUE HAGA EL CICLO */
        if (en_foco(&G.p2)) ciclo_PACMAN2(&G.p2);
        /* SI PUEDE AVANZAR EL PACMAN 2, QUE AVANCE */

        if (!G.perdi_vida2) {
            if (si_avanza(G.p2))
                if (G.avanzap2) {
                    G.p2.px = (uint16_t)((int32_t)G.p2.px + G.p2.dx);
                    G.p2.py = (uint16_t)((int32_t)G.p2.py + G.p2.dy);
                }
        } else {
            G.cm2++;
            switch (G.cm2) {
            case 20: G.onscreen[5].num = 85; break;
            case 40: G.onscreen[5].num = 81; break;
            case 60: G.onscreen[5].num = 89; break;
            case 80: G.onscreen[5].num = 77; break;
            case 100: G.onscreen[5].num = 85; break;
            case 120: G.onscreen[5].num = 81; break;
            case 140: G.onscreen[5].num = 89; break;
            case 160: G.onscreen[5].num = 77; break;
            case 180: G.onscreen[5].num = 85; break;
            case 200: G.onscreen[5].num = 81; break;
            case 220: G.onscreen[5].num = 89; break;

            case 300:
                G.onscreen[5].on = 0;
                G.vidas2 = (uint8_t)(G.vidas2 - 1);
                muestra_vidas();
                break;

            case 340:
                G.x2 = 15;
                G.y2 = 11;
                G.p2.px = (uint16_t)(G.x2 * 11);
                G.p2.py = (uint16_t)(G.y2 * 9);
                G.p2.dx = 1;
                G.p2.dy = 0;
                G.posicion2 = 84;
                break;

            case 390:
                G.onscreen[5].on = 1;
                G.onscreen[5].num = 85;
                break;
            case 430:
                G.perdi_vida2 = 0;
                G.cm2 = 0;
                G.conta_inmunidad_2 = 300;
                break;
            }
        }

        if (G.conta_inmunidad_2 > 0) {
            G.conta_inmunidad_2--;
            G.onscreen[5].on = G.s;
            if (G.conta_inmunidad_2 == 0) G.onscreen[5].on = 1;
        }

        /* POSICIONAMIENTO EN LA PANTALLA DEL PACMAN 2 */
        if (G.p2.px < 12) {
            G.p2.px = 296;
            G.onscreen[5].on = 0;
            show();
            G.onscreen[5].on = 1;
        }

        if (G.p2.px > 296) {
            G.p2.px = 12;
            G.onscreen[5].on = 0;
            show();
            G.onscreen[5].on = 1;
        }

        if (!G.perdi_vida2) G.onscreen[5].num = (int16_t)(G.posicion2 + G.divisor);
        G.onscreen[5].x = (int16_t)((int32_t)G.p2.px - 2);
        G.onscreen[5].y = (int16_t)((int32_t)G.p2.py - 2);
        /* EN ESTA PARTE COMPRUEBO SI COLISIONA CON UN MONSTRUO.... (EL PACMAN 2) */
        if ((G.m.px < (uint16_t)(G.p2.px + 7u)) &&
            (G.m.px > (uint16_t)(G.p2.px - 7u)) &&
            (G.m.py < (uint16_t)(G.p2.py + 6u)) &&
            (G.m.py > (uint16_t)(G.p2.py - 6u)) &&
            (!G.perdi_vida2))
            switch (G.st) {
            case 1:
                if (G.conta_inmunidad_2 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida2 = 1;
                        me_cagastes();
                    }
                break;
            case 0:
                G.st = 2;
                G.onscreen[1].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje2 = G.puntaje2 + 200; break;
                case 2: G.puntaje2 = G.puntaje2 + 400; break;
                case 3: G.puntaje2 = G.puntaje2 + 800; break;
                case 4:
                    G.puntaje2 = G.puntaje2 + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[1].num = 103;
                        G.vidas2 = (uint8_t)(G.vidas2 + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[5].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[1].num = 92;
                show();
                G.cuanto++;
                G.onscreen[5].on = 1;
                G.posm = 68;
                Scoreme2();
                G.velm = 1;
                break;
            }

        if ((G.m2.px < (uint16_t)(G.p2.px + 7u)) &&
            (G.m2.px > (uint16_t)(G.p2.px - 7u)) &&
            (G.m2.py < (uint16_t)(G.p2.py + 6u)) &&
            (G.m2.py > (uint16_t)(G.p2.py - 6u)) &&
            (!G.perdi_vida2))
            switch (G.st2) {
            case 1:
                if (G.conta_inmunidad_2 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida2 = 1;
                        me_cagastes();
                    }
                break;

            case 0:
                G.st2 = 2;
                G.onscreen[2].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje2 = G.puntaje2 + 200; break;
                case 2: G.puntaje2 = G.puntaje2 + 400; break;
                case 3: G.puntaje2 = G.puntaje2 + 800; break;
                case 4:
                    G.puntaje2 = G.puntaje2 + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[2].num = 103;
                        G.vidas2 = (uint8_t)(G.vidas2 + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[5].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[2].num = 92;
                show();
                G.cuanto++;
                G.onscreen[5].on = 1;
                G.posm2 = 68;
                Scoreme2();
                G.velm2 = 1;
                break;
            }

        if ((G.m3.px < (uint16_t)(G.p2.px + 7u)) &&
            (G.m3.px > (uint16_t)(G.p2.px - 7u)) &&
            (G.m3.py < (uint16_t)(G.p2.py + 6u)) &&
            (G.m3.py > (uint16_t)(G.p2.py - 6u)) &&
            (!G.perdi_vida2))
            switch (G.st3) {
            case 1:
                if (G.conta_inmunidad_2 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida2 = 1;
                        me_cagastes();
                    }
                break;

            case 0:
                G.st3 = 2;
                G.onscreen[3].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje2 = G.puntaje2 + 200; break;
                case 2: G.puntaje2 = G.puntaje2 + 400; break;
                case 3: G.puntaje2 = G.puntaje2 + 800; break;
                case 4:
                    G.puntaje2 = G.puntaje2 + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[3].num = 103;
                        G.vidas2 = (uint8_t)(G.vidas2 + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[5].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[3].num = 92;
                show();
                G.cuanto++;
                G.onscreen[5].on = 1;
                G.posm3 = 68;
                Scoreme2();
                G.velm3 = 1;
                break;
            }

        if ((G.m4.px < (uint16_t)(G.p2.px + 7u)) &&
            (G.m4.px > (uint16_t)(G.p2.px - 7u)) &&
            (G.m4.py < (uint16_t)(G.p2.py + 6u)) &&
            (G.m4.py > (uint16_t)(G.p2.py - 6u)) &&
            (!G.perdi_vida2))
            switch (G.st4) {
            case 1:
                if (G.conta_inmunidad_2 == 0)
                    if (!G.cheat_mode) {
                        G.perdi_vida2 = 1;
                        me_cagastes();
                    }
                break;

            case 0:
                G.st4 = 2;
                G.onscreen[4].num = (int16_t)(71 + G.cuanto);
                switch (G.cuanto) {
                case 1: G.puntaje2 = G.puntaje2 + 200; break;
                case 2: G.puntaje2 = G.puntaje2 + 400; break;
                case 3: G.puntaje2 = G.puntaje2 + 800; break;
                case 4:
                    G.puntaje2 = G.puntaje2 + 1600;
                    G.conta_morfados++;
                    if (G.conta_morfados == 6) {
                        G.onscreen[4].num = 103;
                        G.vidas2 = (uint8_t)(G.vidas2 + 1);
                        muestra_vidas();
                        G.conta_morfados = 0;
                    }
                    break;
                }
                G.onscreen[5].on = 0;
                show();

                sonido_fantasma();
                G.onscreen[4].num = 92;
                show();
                G.cuanto++;
                G.onscreen[5].on = 1;
                G.posm4 = 68;
                Scoreme2();
                G.velm4 = 1;
                break;
            }
    } /* if re-brutaso */

    if (G.competitive)
        if ((G.st == 0) || (G.st2 == 0) || (G.st3 == 0) || (G.st4 == 0)) {
            if ((G.vidas > 0) && (G.vidas2 > 0)) {
                if ((G.p1.px < (uint16_t)(G.p2.px + 7u)) &&
                    (G.p1.px > (uint16_t)(G.p2.px - 7u)) &&
                    (G.p1.py < (uint16_t)(G.p2.py + 6u)) &&
                    (G.p1.py > (uint16_t)(G.p2.py - 6u)) &&
                    (!G.perdi_vida) &&
                    (!G.perdi_vida2)) {
                    switch (G.ultimo) {
                    case 1:
                        if (G.conta_inmunidad_2 == 0) {
                            G.perdi_vida2 = 1;
                            G.vidas = (uint8_t)(G.vidas + 1);
                            me_cagastes();
                        }
                        break;
                    case 2:
                        if (G.conta_inmunidad_1 == 0) {
                            G.perdi_vida = 1;
                            G.vidas2 = (uint8_t)(G.vidas2 + 1);
                            me_cagastes();
                        }
                        break;
                    }
                }
            }
        }

    /* COMIENZO FRUTAS */

    if (!G.onscreen[6].on) G.conta_fruta++;

    if (G.conta_fruta == G.aparece_fruta) {
        G.onscreen[6].on = 1;
        G.fruta_on = 1;
    }

    if (G.onscreen[6].on) G.conta_mientras_fruta++;

    if (G.conta_mientras_fruta >= 1200) {
        G.onscreen[6].on = 0;
        G.fruta_on = 0;
        G.conta_fruta = 0;
        G.aparece_fruta = (uint16_t)(random(900) + 900);
        G.onscreen[6].num = (int16_t)(random(5) + 94);
        G.conta_mientras_fruta = 0;
    }

    if ((G.p1.px == 154) && (G.p1.py == 99) && G.fruta_on) {
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        G.fruta_on = 0;
        switch (G.onscreen[6].num) {
        case 94:
            G.puntaje = G.puntaje + 200;
            G.onscreen[6].num = 72;
            break;
        case 95:
            G.puntaje = G.puntaje + 500;
            G.onscreen[6].num = 99;
            break;
        case 96:
            G.puntaje = G.puntaje + 1000;
            G.onscreen[6].num = 100;
            break;
        case 97:
            G.puntaje = G.puntaje + 2000;
            G.onscreen[6].num = 101;
            break;
        case 98:
            G.puntaje = G.puntaje + 5000;
            G.onscreen[6].num = 102;
            break;
        }
        G.conta_fruta = 0;
        G.conta_mientras_fruta = 0;
        G.conta_puntaje = 150;
        Scoreme();
    }

    if ((G.p2.px == 154) && (G.p2.py == 99) && G.fruta_on) {
        G.conta_sonido = 0;
        G.sonido_pastilla = 1;
        G.fruta_on = 0;
        switch (G.onscreen[6].num) {
        case 94:
            G.puntaje2 = G.puntaje2 + 200;
            G.onscreen[6].num = 72;
            break;
        case 95:
            G.puntaje2 = G.puntaje2 + 500;
            G.onscreen[6].num = 99;
            break;
        case 96:
            G.puntaje2 = G.puntaje2 + 1000;
            G.onscreen[6].num = 100;
            break;
        case 97:
            G.puntaje2 = G.puntaje2 + 2000;
            G.onscreen[6].num = 101;
            break;
        case 98:
            G.puntaje2 = G.puntaje2 + 5000;
            G.onscreen[6].num = 102;
            break;
        }
        G.conta_fruta = 0;
        G.conta_mientras_fruta = 0;
        G.conta_puntaje = 150;
        Scoreme2();
    }

    if (G.conta_puntaje > 10) G.conta_puntaje--;

    if (G.conta_puntaje == 10) {
        G.conta_puntaje = 0;
        G.onscreen[6].on = 0;
        randomize();
        G.aparece_fruta = (uint16_t)(random(900) + 900);
        G.onscreen[6].num = (int16_t)(random(5) + 94);
    }

    /* AQUI COMIENZA EL CICLO DE LOS FANTASMONES. . . */
    /* CONTADOR PARA QUE SALGAN LOS FANTASMAS */
    if (G.contasalida > 0)
        G.contasalida--;
    if (G.contasalida == 10) pon_celda(8, 14, 32);
    /* CONTADOR POR EL TIEMPO QUE ME LOS PUEDO MORFAR */
    if (G.conta_morfar > 0)
        G.conta_morfar--;

    if (G.conta_morfar == 10) {
        G.cuanto = 1;
        G.ultimo = 0;
        if (G.st == 0) {
            G.velm = G.guarda_velm;
            G.posm = 25;
            G.st = 1;
        }

        if (G.st2 == 0) {
            G.velm2 = G.guarda_velm;
            G.posm2 = 25;
            G.st2 = 1;
        }

        if (G.st3 == 0) {
            G.velm3 = G.guarda_velm;
            G.posm3 = 25;
            G.st3 = 1;
        }

        if (G.st4 == 0) {
            G.velm4 = G.guarda_velm;
            G.posm4 = 25;
            G.st4 = 1;
        }
    }

    if (G.conta_morfar < 200) {
        if (G.divimons == 0) setcol(248, 0, 0, 63);
        else
            setcol(248, 63, 63, 63);
    }

    /* CICLO DE LOS MONSTRUOS CUANDO ESTAN DENTRO DE UN CUADRADO */
    if (G.vidas > 0) {
        if (en_foco(&G.m) && G.avanzam) ciclo_Monstruos(&G.m, &G.p1, &G.posm, G.st);
        if (en_foco(&G.m2) && G.avanzam2) ciclo_Monstruos(&G.m2, &G.p1, &G.posm2, G.st2);
    } else {
        if (en_foco(&G.m) && G.avanzam) ciclo_Monstruos(&G.m, &G.p2, &G.posm, G.st);
        if (en_foco(&G.m2) && G.avanzam2) ciclo_Monstruos(&G.m2, &G.p2, &G.posm2, G.st2);
    }

    if (G.vidas2 > 0) {
        if (en_foco(&G.m3) && G.avanzam3) ciclo_Monstruos(&G.m3, &G.p2, &G.posm3, G.st3);
        if (en_foco(&G.m4) && G.avanzam4) ciclo_Monstruos(&G.m4, &G.p2, &G.posm4, G.st4);
    } else {
        if (en_foco(&G.m3) && G.avanzam3) ciclo_Monstruos(&G.m3, &G.p1, &G.posm3, G.st3);
        if (en_foco(&G.m4) && G.avanzam4) ciclo_Monstruos(&G.m4, &G.p1, &G.posm4, G.st4);
    }

    /* SI PUEDE AVANZAR EL MONSTRUO 1, QUE AVANCE */
    if (G.avanzam) {
        G.m.px = (uint16_t)((int32_t)G.m.px + G.m.dx);
        G.m.py = (uint16_t)((int32_t)G.m.py + G.m.dy);
    }
    /* SI PUEDE AVANZAR EL MONSTRUO 2, QUE AVANCE */
    if (G.avanzam2) {
        G.m2.px = (uint16_t)((int32_t)G.m2.px + G.m2.dx);
        G.m2.py = (uint16_t)((int32_t)G.m2.py + G.m2.dy);
    }
    /* SI PUEDE AVANZAR EL MONSTRUO 3, QUE AVANCE */
    if (G.avanzam3) {
        G.m3.px = (uint16_t)((int32_t)G.m3.px + G.m3.dx);
        G.m3.py = (uint16_t)((int32_t)G.m3.py + G.m3.dy);
    }
    /* SI PUEDE AVANZAR EL MONSTRUO 4, QUE AVANCE */
    if (G.avanzam4) {
        G.m4.px = (uint16_t)((int32_t)G.m4.px + G.m4.dx);
        G.m4.py = (uint16_t)((int32_t)G.m4.py + G.m4.dy);
    }

    if (G.m.px < 12) {
        G.onscreen[1].on = 0;
        show();
        G.m.px = 296;
        G.onscreen[1].x = (int16_t)(G.m.px - 2);
        G.onscreen[1].on = 1;
    }

    if (G.m.px > 296) {
        G.m.px = 12;
        G.onscreen[1].on = 0;
        show();
        G.onscreen[1].x = (int16_t)(G.m.px - 2);
        G.onscreen[1].on = 1;
    }

    if (G.m2.px < 12) {
        G.m2.px = 296;
        G.onscreen[2].on = 0;
        show();
        G.onscreen[2].on = 1;
        G.onscreen[2].x = (int16_t)(G.m2.px - 2);
    }

    if (G.m2.px > 296) {
        G.m2.px = 12;
        G.onscreen[2].on = 0;
        show();
        G.onscreen[2].on = 1;
        G.onscreen[2].x = (int16_t)(G.m2.px - 2);
    }

    if (G.m3.px < 12) {
        G.m3.px = 296;
        G.onscreen[3].on = 0;
        show();
        G.onscreen[3].on = 1;
        G.onscreen[3].x = (int16_t)(G.m3.px - 2);
    }

    if (G.m3.px > 296) {
        G.m3.px = 12;
        G.onscreen[3].on = 0;
        show();
        G.onscreen[3].x = (int16_t)(G.m3.px - 2);
        G.onscreen[3].on = 1;
    }

    if (G.m4.px < 12) {
        G.m4.px = 296;
        G.onscreen[4].on = 0;
        show();
        G.onscreen[4].on = 1;
        G.onscreen[4].x = (int16_t)(G.m4.px - 2);
    }

    if (G.m4.px > 296) {
        G.m4.px = 12;
        G.onscreen[4].on = 0;
        show();
        G.onscreen[4].on = 1;
        G.onscreen[4].x = (int16_t)(G.m4.px - 2);
    }

    /* SEGUN EL ESTADO DEL MONSTRUO 1 ENTONCES QUE MUESTRE BICHO AZULADO O
       BICHO NORMAL */
    if (G.avanzam) {
        switch (G.st) {
        case 1:
            G.onscreen[1].num = (int16_t)(G.posm + G.divimons);
            G.onscreen[1].x = (int16_t)((int32_t)G.m.px - 2);
            G.onscreen[1].y = (int16_t)((int32_t)G.m.py - 2);
            break;
        case 0:
            G.onscreen[1].num = (int16_t)(G.posm + G.divimons);
            G.onscreen[1].x = (int16_t)((int32_t)G.m.px - 2);
            G.onscreen[1].y = (int16_t)((int32_t)G.m.py - 2);
            break;
        case 2:
            G.onscreen[1].num = G.posm;
            G.onscreen[1].x = (int16_t)((int32_t)G.m.px - 2);
            G.onscreen[1].y = (int16_t)((int32_t)G.m.py - 2);
            if ((G.m.px == 154) && (G.m.py == 81)) {
                G.velm = G.guarda_velm;
                G.st = 1;
            }
            break;
        }
    }
    /* MONSTRUO 2 */
    if (G.avanzam2) {
        switch (G.st2) {
        case 1:
            G.onscreen[2].num = (int16_t)(G.posm2 + G.divimons + 8);
            G.onscreen[2].x = (int16_t)((int32_t)G.m2.px - 2);
            G.onscreen[2].y = (int16_t)((int32_t)G.m2.py - 2);
            break;
        case 0:
            G.onscreen[2].num = (int16_t)(G.posm2 + G.divimons);
            G.onscreen[2].x = (int16_t)((int32_t)G.m2.px - 2);
            G.onscreen[2].y = (int16_t)((int32_t)G.m2.py - 2);
            break;
        case 2:
            G.onscreen[2].num = G.posm2;
            G.onscreen[2].x = (int16_t)((int32_t)G.m2.px - 2);
            G.onscreen[2].y = (int16_t)((int32_t)G.m2.py - 2);
            if ((G.m2.px == 154) && (G.m2.py == 81)) {
                G.velm2 = G.guarda_velm;
                G.st2 = 1;
            }
            break;
        }
    }
    /* MONSTRUO 3 */
    if (G.avanzam3) {
        switch (G.st3) {
        case 1:
            G.onscreen[3].num = (int16_t)(G.posm3 + G.divimons + 16);
            G.onscreen[3].x = (int16_t)((int32_t)G.m3.px - 2);
            G.onscreen[3].y = (int16_t)((int32_t)G.m3.py - 2);
            break;
        case 0:
            G.onscreen[3].num = (int16_t)(G.posm3 + G.divimons);
            G.onscreen[3].x = (int16_t)((int32_t)G.m3.px - 2);
            G.onscreen[3].y = (int16_t)((int32_t)G.m3.py - 2);
            break;
        case 2:
            G.onscreen[3].num = G.posm3;
            G.onscreen[3].x = (int16_t)((int32_t)G.m3.px - 2);
            G.onscreen[3].y = (int16_t)((int32_t)G.m3.py - 2);
            if ((G.m3.px == 154) && (G.m3.py == 81)) {
                G.velm3 = G.guarda_velm;
                G.st3 = 1;
            }
            break;
        }
    }
    /* MONSTRUO 4 */
    if (G.avanzam4) {
        switch (G.st4) {
        case 1:
            G.onscreen[4].num = (int16_t)(G.posm4 + G.divimons + 24);
            G.onscreen[4].x = (int16_t)((int32_t)G.m4.px - 2);
            G.onscreen[4].y = (int16_t)((int32_t)G.m4.py - 2);
            break;
        case 0:
            G.onscreen[4].num = (int16_t)(G.posm4 + G.divimons);
            G.onscreen[4].x = (int16_t)((int32_t)G.m4.px - 2);
            G.onscreen[4].y = (int16_t)((int32_t)G.m4.py - 2);
            break;
        case 2:
            G.onscreen[4].num = G.posm4;
            G.onscreen[4].x = (int16_t)((int32_t)G.m4.px - 2);
            G.onscreen[4].y = (int16_t)((int32_t)G.m4.py - 2);
            if ((G.m4.px == 154) && (G.m4.py == 81)) {
                G.velm4 = G.guarda_velm;
                G.st4 = 1;
            }
            break;
        }
    }
    /* IMPRIMIR 8 SPRITES EN PANTALLA */
    G.os = 7;
    show();
    bip();
    if (G.divimons == 1) {
        setcol(158, 52, 42, 0);
        if ((G.conta_morfados == 5) && (G.cuanto == 4))
            setcol(248, 63, 0, 0);
    } else {
        setcol(158, 0, 0, 0);
        if ((G.conta_morfados == 5) && (G.cuanto == 4))
            setcol(248, 0, 0, 63);
    }

    G.s = (uint8_t)!G.s;

    return (uint8_t)(G.presionada[1] || ((G.vidas == 0) && (G.vidas2 == 0)) ||
                     (G.cantidad == 0));
}

void orig_inicializa_variables2(void)
{
    if (G.vidas > 0) {
        G.cm1 = 0;
        G.conta_inmunidad_1 = 0;

        /* POSICION DEL PACMAN  EN LA MATRIZ */
        G.x = 13;
        G.y = 11;
        /* POSICION DEL PACMAN EN LA PANTALLA */
        G.p1.px = (uint16_t)(G.x * 11);
        G.p1.py = (uint16_t)(G.y * 9);
        /* DIRECCION DEL PACMAN */
        G.p1.dx = -1;
        G.p1.dy = 0;
        G.posicion = 12;
        /* ESTAMPAR EN LA PANTALLA EL PACMAN */
        G.onscreen[0].num = G.posicion;
        G.onscreen[0].on = 1;
        G.onscreen[0].y = (int16_t)(G.p1.py - 2);
        G.onscreen[0].x = (int16_t)(G.p1.px - 2);
        G.perdi_vida = 0;
    }

    if (G.vidas2 > 0) {
        G.cm2 = 0;
        G.conta_inmunidad_2 = 0;

        G.x2 = 15;
        G.y2 = 11;
        G.p2.px = (uint16_t)(G.x2 * 11);
        G.p2.py = (uint16_t)(G.y2 * 9);
        G.p2.dx = 1;
        G.p2.dy = 0;
        G.posicion2 = 84;
        G.onscreen[5].num = G.posicion2;
        G.onscreen[5].on = 1;
        G.onscreen[5].y = (int16_t)(G.p2.py - 2);
        G.onscreen[5].x = (int16_t)(G.p2.px - 2);
        G.perdi_vida2 = 0;
    }

    /* POSICIONES DE LAS ANIMACIONES DE LOS MONSTRUOS */
    G.posm = 29;
    G.posm2 = 37;
    G.posm3 = 45;
    G.posm4 = 53;
    /* POSICION EN LA PANTALLA DEL MONSTRUO 1 */
    G.m.px = (12 * 11);
    G.m.py = (9 * 9);
    G.m.dx = 1;
    G.m.dy = 0;
    /* MONSTRUO 2 */
    G.m2.px = (13 * 11);
    G.m2.py = (9 * 9);
    G.m2.dx = 1;
    G.m2.dy = 0;
    /* MONSTRUO 3 */
    G.m3.px = (14 * 11);
    G.m3.py = (9 * 9);
    G.m3.dx = 1;
    G.m3.dy = 0;
    /* MONSTRUO 4 */
    G.m4.px = (15 * 11);
    G.m4.py = (9 * 9);
    G.m4.dx = 1;
    G.m4.dy = 0;
    /* CONTADOR DE SALIDA. QUE CUENTE HASTA 350 PARA SALIR */
    G.contasalida = 350;
    /* ESTAMPAR EN LA PANTALLA EL MONSTRUO 1 */
    G.onscreen[1].num = G.posm;
    G.onscreen[1].on = 1;
    G.onscreen[1].y = (int16_t)(G.m.py - 2);
    G.onscreen[1].x = (int16_t)(G.m.px - 2);
    /* MONSTRUO 2 */
    G.onscreen[2].num = G.posm2;
    G.onscreen[2].on = 1;
    G.onscreen[2].y = (int16_t)(G.m2.py - 2);
    G.onscreen[2].x = (int16_t)(G.m2.px - 2);
    /* MONSTRUO 3 */
    G.onscreen[3].num = G.posm3;
    G.onscreen[3].on = 1;
    G.onscreen[3].y = (int16_t)(G.m3.py - 2);
    G.onscreen[3].x = (int16_t)(G.m3.px - 2);
    /* MONSTRUO 4 */
    G.onscreen[4].num = G.posm4;
    G.onscreen[4].on = 1;
    G.onscreen[4].y = (int16_t)(G.m4.py - 2);
    G.onscreen[4].x = (int16_t)(G.m4.px - 2);
    /* INICIALIZACION DE LAS VARIABLES DE ESTADO DE LOS MONSTRUOS */
    G.st = 1;
    G.st2 = 1;
    G.st3 = 1;
    G.st4 = 1;

    G.posm = 29;
    G.posm2 = 29;
    G.posm3 = 29;
    G.posm4 = 29;
    G.ultimo = 0;

    /* inicializa variable contador frutas */
    G.conta_fruta = 0;

    /* inicializa variable cuando aparece la fruta. . . */
    randomize();
    G.aparece_fruta = (uint16_t)(random(900) + 900);

    G.conta_mientras_fruta = 0;
    G.conta_puntaje = 0;
    G.fruta_on = 0;

    /* posiciona la fruta */
    G.onscreen[6].on = 0;
    G.onscreen[6].x = 154;
    G.onscreen[6].y = 99;
    G.onscreen[6].num = (int16_t)(random(5) + 94);

    G.os = 7;
    show();
}

void orig_sube_nivel2(void)
{
    G.nivel++;

    G.onscreen[1].on = 0;
    G.onscreen[2].on = 0;
    G.onscreen[3].on = 0;
    G.onscreen[4].on = 0;
    G.onscreen[6].on = 0;
    G.os = 7;
    show();

    G.onscreen[1].x = 0;
    G.onscreen[2].x = 0;
    G.onscreen[3].x = 0;
    G.onscreen[4].x = 0;
    G.onscreen[6].x = 0;
    G.onscreen[7].x = 0;
    G.onscreen[1].y = 0;
    G.onscreen[2].y = 0;
    G.onscreen[3].y = 0;
    G.onscreen[4].y = 0;
    G.onscreen[6].y = 0;
    G.os = 7;
    show();

    G.onscreen[0].on = 0;
    G.onscreen[5].on = 0;
    G.os = 6;
    show();

    G.onscreen[0].x = 0;
    G.onscreen[0].y = 0;
    G.onscreen[5].x = 0;
    G.onscreen[5].y = 0;
    G.os = 6;
    show();

    setcol(146, 25, 15, 2);
}

/* ---------------------------------------------------------------------- */
/* players2 (PACMAN.PAS) en tramos                                         */

void orig_players2_inicio(uint8_t nivel, uint8_t vidas, uint8_t vidas2,
                          uint8_t competitive)
{
    /* Menu: vidas := ..; vidas2 := ..; nivel := nivini; competitive (F2/F3) */
    G.vidas = vidas;
    G.vidas2 = vidas2;
    G.nivel = nivel;
    G.competitive = competitive;
    orig_players2_comienzo();
}

void orig_players2_comienzo(void)
{
    G.salida = 0;
    G.puntaje = 0;
    G.puntaje2 = 0;

    G.conta_morfados = 0;

    borra_pantallas();
    /* loadCOL ('PACMAN.COL',pac_col): G.pac_col */

    orig_nivel_inicio();
    if (G.runerror)
        return;
    orig_vida_inicio();
}

void orig_nivel_inicio(void)
{
    /* COMIENZO DEL JUEGO!!!!!!! (cuerpo del repeat externo) */
    orig_cargar_nivel(G.nivel);
    if (G.runerror)
        return;

    orig_dibuja_laberinto();
    muestra_vidas();
    /* gotoxy (2,25); write ('Level '); write (nivel); */
    texto(2, 25, "Level ", 0);
    texto(8, 25, entero(G.nivel), G.nivel);

    orig_inicializa_variables2();
    Scoreme();
    Scoreme2();
    muestra_vidas();
    fadein(G.pac_col);
}

void orig_vida_inicio(void)
{
    /* COMIENZO DE LAS VIDAS */
    wait_ms(700);

    /* CICLO DEL JUEGO */
    sound(100);
    wait_ms(3);
    nosound();
}

uint8_t orig_players2_tras_main_loop2(void)
{
    nosound();

    G.conta_sonido = 0;
    G.sonido_pastilla = 0;

    if (G.presionada[1]) G.salida = 1;

    if (!(G.salida || ((G.vidas == 0) && (G.vidas2 == 0)) || (G.cantidad == 0)))
        return ORIG_P2_SIGUE_VIDA;

    /* SI LA CANTIDAD DE PUNTOS ES 0 ENTONCES SUBE DE NIVEL */
    if (G.cantidad == 0) {
        orig_sube_nivel2();
        if ((G.nivel % 10) == 0) {
            if (G.vidas > 0) G.vidas++;
            if (G.vidas2 > 0) G.vidas2++;
        }
    }

    Fade_to_black2(G.pac_col);

    borra_pantallas();

    if (((G.vidas == 0) && (G.vidas2 == 0)) || G.salida || (G.nivel == 101))
        return ORIG_P2_FIN;
    return ORIG_P2_SIGUE_NIVEL;
}

void orig_players2_fin(void)
{
    uint8_t k;
    for (k = 0; k <= 6; k++)
        G.onscreen[k].on = 0;
    G.os = 7;
    show();

    for (k = 0; k <= 6; k++)
        G.onscreen[k].x = 0;
    for (k = 0; k <= 6; k++)
        G.onscreen[k].y = 0;
    G.os = 7;
    show();

    borra_pantallas();
}

static void setzeros(void)
{
    uint16_t t;
    for (t = 0; t <= 255; t++)
        setcol((uint8_t)t, 0, 0, 0);
}

/* Final de players2 despues de orig_players2_fin (PACMAN.PAS):
 *   if nivel = 101 then muestra_final;
 *       { loadcol ('fin.col',c); load_screen ('fin.vga',act); fadein (c);
 *         repeat until keypressed; fade_to_black2 (c); }
 *   port[$21]:=0; open_records (records);
 *   if nivel <> 101 then begin loadcol ('gameo.col',col2); setzeros;
 *       load_screen ('gameo.vga',act); fadein (col2); wait_ms(2500);
 *       fade_to_black (col2); end;
 *   loadcol ('dpac2.col',presen_col); setzeros;
 *   load_screen ('salida.vga',act); fadein (presen_col);
 * fin_col, gameo_col, presen_col: FIN.COL, GAMEO.COL, DPAC2.COL (768 bytes).
 * La espera de tecla de muestra_final y las pantallas .VGA quedan a cargo de
 * la plataforma.  Fade_to_black (con volumen del MOD) hace los mismos setcol
 * y WaitRetrace que Fade_to_black2. */
void orig_players2_cierre(const uint8_t *fin_col, const uint8_t *gameo_col,
                          const uint8_t *presen_col)
{
    if (G.nivel == 101) {
        fadein(fin_col);
        Fade_to_black2(fin_col);
    }
    if (G.nivel != 101) {
        setzeros();
        fadein(gameo_col);
        wait_ms(2500);
        Fade_to_black2(gameo_col);
    }
    setzeros();
    fadein(presen_col);
    /* conta_intercambio := 0; W_pantalla := false;  (estado del menu) */
}

/* ---------------------------------------------------------------------- */
/* v2: epilogo de players2, bloque principal y menu (PACMAN.PAS)           */

static void load_screen(uint8_t id)
{
    /* load_screen (nombre, act): blockread de 64000 bytes sobre la VGA */
    emite(ORIG_EV_LOAD_SCREEN, id, 0, 0, 0, 0, 0);
}

const char *orig_pantalla_nombre(uint8_t id)
{
    switch (id) {
    case ORIG_PANTALLA_GAMEO: return "GAMEO.VGA";
    case ORIG_PANTALLA_FIN: return "FIN.VGA";
    default: return "SALIDA.VGA";
    }
}

/* muestra_final (PACMAN.PAS 645-657), hasta el repeat until keypressed */
uint8_t orig_muestra_final_inicio(const uint8_t *fin_col)
{
    if (G.nivel != 101)
        return 0;
    /* loadcol ('fin.col',c); */
    load_screen(ORIG_PANTALLA_FIN);
    fadein(fin_col);
    /* repeat until keypressed; */
    emite(ORIG_EV_ESPERA_TECLA, 0, 0, 0, 0, 0, 0);
    return 1;
}

void orig_players2_epilogo(const uint8_t *fin_col, const uint8_t *gameo_col,
                           const uint8_t *presen_col)
{
    if (G.nivel == 101)
        Fade_to_black2(fin_col);        /* fin de muestra_final */

    /* port[$21]:=0; open_records (records);  (sin efecto en el juego) */

    if (G.nivel != 101) {
        /* loadcol ('gameo.col',col2); */
        setzeros();
        load_screen(ORIG_PANTALLA_GAMEO);
        fadein(gameo_col);
        wait_ms(2500);
        Fade_to_black(gameo_col);
    }

    /* loadcol ('dpac2.col',presen_col); */
    setzeros();
    load_screen(ORIG_PANTALLA_SALIDA);
    fadein(presen_col);
    G.conta_intercambio = 0;
    G.W_pantalla = 0;
}

void orig_programa_inicio(uint8_t param, uint8_t nivini_test,
                          const uint8_t *presen_col)
{
    /* clrscr; open_records(records); */
    G.salida = 0;
    /* getmem(Pantalla,sizeof(panta)); pausa2 := 0; retraso_fade := 0;
       pausa := 0; */
    G.cheat_mode = 0;
    if (param == ORIG_PARAM_CHEAT) G.cheat_mode = 1;

    G.nivini = 1;
    if (param == ORIG_PARAM_TEST) {
        /* write ('Nivel inicial:'); readln (nivini); */
        texto(1, 1, "Nivel inicial:", 0);
        G.nivini = nivini_test;
    }

    /* ReadSprites ('PACMAN.DAT'); compile; */
    G.conta_sonido = 0;
    G.sonido_pastilla = 0;
    /* setgraph; DirectVideo := False; loadcol ('dpac2.col',presen_col); */
    load_screen(ORIG_PANTALLA_SALIDA);
    fadein(presen_col);

    G.c_principal = 0;
    G.conta_intercambio = 0;
    G.W_pantalla = 0;
}

void orig_menu_iter_inicio(void)
{
    WaitRetrace();
    G.conta_intercambio++;
    /* for retraso := 1 to pausa do;  (pausa = 0) */
    G.menu_paso = 0;
}

uint8_t orig_menu_paso(const uint8_t *presen_col)
{
    while (G.menu_paso < 3) {
        uint8_t k = G.menu_paso++;
        if (G.presionada[59 + k]) {
            Fade_to_black(presen_col);
            /* CANTIDAD DE VIDAS */
            if (k == 1) G.competitive = 0;    /* F2 */
            if (k == 2) G.competitive = 1;    /* F3 (F1 no lo toca) */
            G.vidas = 5;
            G.vidas2 = (uint8_t)(k == 0 ? 0 : 5);
            G.nivel = G.nivini;
            orig_players2_comienzo();
            return ORIG_MENU_JUEGO;
        }
    }
    /* until presionada[1]; */
    return G.presionada[1] ? ORIG_MENU_SALIR : ORIG_MENU_SIGUE;
}

void orig_programa_fin(const uint8_t *presen_col)
{
    Fade_to_black(presen_col);
    /* freemem(Pantalla,sizeof(panta)); */
    emite(ORIG_EV_TEXTMODE, 3, 0, 0, 0, 0, 0);
    /* writeln ('Ahhh!!! DOS Again!...'); */
    texto(1, 1, "Ahhh!!! DOS Again!...", 0);
}

/* ---------------------------------------------------------------------- */

void orig_init(const uint8_t *lvl, const uint8_t *pac_col,
               orig_evento_fn evento, orig_semilla_fn semilla)
{
    uint16_t k;
    uint8_t *z = (uint8_t *)&G;
    for (k = 0; k < (uint16_t)sizeof(G); k++)
        z[k] = 0;
    G.lvl = lvl;
    G.pac_col = pac_col;
    G.evento = evento;
    G.semilla = semilla;
    /* PACMAN.INI */
    G.ms_beep = 1;
    G.ms_retrace = 10;
    /* main: conta_sonido := 0; sonido_pastilla := false; c_principal := 0;
       cheat_mode := false */
    G.cfg.modelo_direccion = ORIG_DIR_PILA;
    G.cfg.cs_hi = 17;                /* LOADFIX: segmento >= 1000h */
    G.cfg.seg_sprite = 0x4989u;      /* L + 37E7h con L = 11A2h */
    orig_memoria_vecina();
}
