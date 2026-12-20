/* Double Pacman Amiga - traza comun del motor C literal (src/orig).
 * Formato: tests/oracle/TRACE-SPEC.md (v2).
 *
 * uso: trace_main [opciones] escenario.txt > traza.txt
 *   --lvl RUTA        PACMAN.LVL (por defecto reference/original/src/PACMAN.LVL)
 *   --col RUTA        PACMAN.COL (por defecto reference/original/src/PACMAN.COL)
 *   --fin RUTA, --gameo RUTA, --presen RUTA
 *                     FIN.COL, GAMEO.COL, DPAC2.COL (por defecto en
 *                     reference/original/src)
 *   --direccion M     pila | cero | persiste   (modelo del local 'direccion')
 *   --seg-sprite N    segmento del 1er bloque de ReadSprites (fila 21 de
 *                     pantalla^; por defecto 0x4989, como el oraculo)
 *   --cs-hi N         byte alto del CS principal (modelo pila; por defecto 17,
 *                     igual que --cs-hi del oraculo Pascal)
 *
 * Sale con 3 si el motor accedio a pantalla^ fuera de la zona modelada
 * (G.fuera_modelo, ver orig_core.c "ARITMETICA DE 16 BITS").
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "orig_core.h"

#define MAX_SEEDS 4096
#define MAX_KEYS 65536

static int32_t seeds[MAX_SEEDS];
static int nseeds, iseed;

typedef struct {
    long iter;
    int n;
    uint8_t sc[128];
} keyline_t;
static keyline_t keys[MAX_KEYS], epikeys[MAX_KEYS];
static int nkeys, nepikeys, key_next;

static uint8_t lvl_buf[ORIG_NIVELES * ORIG_REG_BYTES];
static uint8_t col_buf[768];
static uint8_t fin_buf[768], gameo_buf[768], presen_buf[768];

static long tick, iterations = 1000;
static long games_ended;

static int32_t semilla(void)
{
    if (nseeds == 0)
        return 0;
    if (iseed < nseeds)
        return seeds[iseed++];
    return seeds[nseeds - 1];
}

static void evento(const orig_evento_t *e)
{
    int k;
    switch (e->tipo) {
    case ORIG_EV_SOUND: printf("E sound %d\n", e->a); break;
    case ORIG_EV_NOSOUND: printf("E nosound\n"); break;
    case ORIG_EV_WAIT: printf("E wait %d\n", e->a); break;
    case ORIG_EV_SHOW:
        printf("E show %d", G.os);
        for (k = 0; k < G.os && k < 8; k++)
            printf(" %u,%d,%d,%d", G.onscreen[k].on, G.onscreen[k].num,
                   G.onscreen[k].x, G.onscreen[k].y);
        putchar('\n');
        break;
    case ORIG_EV_RANDOMIZE: printf("E randomize\n"); break;
    case ORIG_EV_RANDOM: printf("E random %u %u\n", (unsigned)(uint16_t)e->a,
                                (unsigned)(uint16_t)e->b); break;
    case ORIG_EV_MUESTRA_VIDAS: printf("E muestra_vidas\n"); break;
    case ORIG_EV_TEXT: printf("E text %d %d %s\n", e->a, e->b, e->texto); break;
    case ORIG_EV_BLOCK:
        printf("E block %s %d\n",
               e->a == ORIG_BLOQUE_SONIDO_FANTASMA ? "sonido_fantasma" : "me_cagastes",
               e->b);
        break;
    case ORIG_EV_SETCOL:
        printf("E setcol %u %u %u %u\n", (unsigned)(uint8_t)e->a, (unsigned)(uint8_t)e->b,
               (unsigned)(uint8_t)e->c, (unsigned)(uint8_t)e->d);
        break;
    case ORIG_EV_FADE_PASO:
        /* el paso compacto que usa el Amiga, expandido a sus 256 setcol */
        for (k = 0; k < 256; k++) {
            uint8_t rgb[3];
            orig_fade_color(e, (uint8_t)k, rgb);
            printf("E setcol %d %u %u %u\n", k, rgb[0], rgb[1], rgb[2]);
        }
        break;
    case ORIG_EV_LOAD_SCREEN:
        printf("E load_screen %s\n", orig_pantalla_nombre((uint8_t)e->a));
        break;
    case ORIG_EV_ESPERA_TECLA: printf("E keypressed\n"); break;
    case ORIG_EV_TEXTMODE: printf("E textmode %d\n", e->a); break;
    default: break;   /* borra_punto, fondo, runerror: no forman parte de la traza */
    }
}

static int read_file(const char *path, uint8_t *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) {
        fprintf(stderr, "no se puede abrir %s\n", path);
        return -1;
    }
    n = fread(buf, 1, size, f);
    fclose(f);
    if (n != size) {
        fprintf(stderr, "%s: %zu bytes, se esperaban %zu\n", path, n, size);
        return -1;
    }
    return 0;
}

static void fin(const char *motivo)
{
    if (G.runerror)
        printf("END runerror %u\n", G.runerror);
    else
        printf("END %s\n", motivo);
    fflush(stdout);
    if (G.fuera_modelo) {
        fprintf(stderr, "trace_c: %u accesos a pantalla^ fuera de la zona modelada\n",
                G.fuera_modelo);
        exit(3);
    }
    exit(0);
}

static void chequea_error(void)
{
    if (G.runerror)
        fin("runerror");
}

/* Igual que apply_keys del oraculo: cada linea keys se aplica una sola vez,
 * al llegar a su iteracion; entre lineas presionada[] queda como este (las
 * epikeys tambien la cambian). */
static void aplica_teclas(long it)
{
    int k;
    while (key_next < nkeys && keys[key_next].iter <= it) {
        memset(G.presionada, 0, sizeof G.presionada);
        for (k = 0; k < keys[key_next].n; k++)
            G.presionada[keys[key_next].sc[k] & 127] = 1;
        key_next++;
    }
}

static void tick_begin(void)
{
    if (tick >= iterations)
        fin("iterations");
    tick++;
    aplica_teclas(tick);
}

static void linea_I(const char *tag, long it)
{
    printf("%s %ld", tag, it);
    printf(" nivel=%u c_principal=%u conta2=%u conta3=%u contam1=%u contam2=%u contam3=%u contam4=%u",
           G.nivel, G.c_principal, G.conta2, G.conta3, G.contam1, G.contam2, G.contam3, G.contam4);
    printf(" velp=%u velp2=%u velm=%u velm2=%u velm3=%u velm4=%u guarda_velm=%u",
           G.velp, G.velp2, G.velm, G.velm2, G.velm3, G.velm4, G.guarda_velm);
    printf(" avanzap=%u avanzap2=%u avanzam=%u avanzam2=%u avanzam3=%u avanzam4=%u",
           G.avanzap, G.avanzap2, G.avanzam, G.avanzam2, G.avanzam3, G.avanzam4);
    printf(" vidas=%u vidas2=%u puntaje=%ld puntaje2=%ld",
           G.vidas, G.vidas2, (long)G.puntaje, (long)G.puntaje2);
    printf(" p1.px=%u p1.py=%u p1.dx=%d p1.dy=%d p2.px=%u p2.py=%u p2.dx=%d p2.dy=%d",
           G.p1.px, G.p1.py, G.p1.dx, G.p1.dy, G.p2.px, G.p2.py, G.p2.dx, G.p2.dy);
    printf(" m.px=%u m.py=%u m.dx=%d m.dy=%d m2.px=%u m2.py=%u m2.dx=%d m2.dy=%d",
           G.m.px, G.m.py, G.m.dx, G.m.dy, G.m2.px, G.m2.py, G.m2.dx, G.m2.dy);
    printf(" m3.px=%u m3.py=%u m3.dx=%d m3.dy=%d m4.px=%u m4.py=%u m4.dx=%d m4.dy=%d",
           G.m3.px, G.m3.py, G.m3.dx, G.m3.dy, G.m4.px, G.m4.py, G.m4.dx, G.m4.dy);
    printf(" posm=%u posm2=%u posm3=%u posm4=%u st=%u st2=%u st3=%u st4=%u posicion=%d posicion2=%d",
           G.posm, G.posm2, G.posm3, G.posm4, G.st, G.st2, G.st3, G.st4, G.posicion, G.posicion2);
    printf(" conta_morfar=%u cuanto=%u conta_morfados=%u ultimo=%u",
           G.conta_morfar, G.cuanto, G.conta_morfados, G.ultimo);
    printf(" perdi_vida=%u perdi_vida2=%u cm1=%u cm2=%u conta_inmunidad_1=%u conta_inmunidad_2=%u s=%u",
           G.perdi_vida, G.perdi_vida2, G.cm1, G.cm2, G.conta_inmunidad_1, G.conta_inmunidad_2, G.s);
    printf(" conta_mientras_fruta=%u conta_fruta=%u aparece_fruta=%u fruta_on=%u",
           G.conta_mientras_fruta, G.conta_fruta, G.aparece_fruta, G.fruta_on);
    printf(" cantidad=%u contam=%u contador=%u divimons=%u divisor=%u",
           G.cantidad, G.contam, G.contador, G.divimons, G.divisor);
    printf(" sonido_pastilla=%u conta_sonido=%u contasalida=%u dificultad=%u randseed=%ld",
           G.sonido_pastilla, G.conta_sonido, G.contasalida, G.dificultad, (long)G.RandSeed);
    printf(" conta_puntaje=%u conta_intercambio=%ld competitive=%u\n",
           G.conta_puntaje, (long)G.conta_intercambio, G.competitive);
}

static void lineas_O(void)
{
    int k;
    for (k = 0; k < 8; k++)
        printf("O %d %u %d %d %d\n", k, G.onscreen[k].on, G.onscreen[k].num,
               G.onscreen[k].x, G.onscreen[k].y);
}

/* players2 desde despues de su comienzo (orig_players2_inicio o
 * orig_menu_paso = ORIG_MENU_JUEGO) hasta que vuelve. */
static void partida(void)
{
    uint8_t snap[ORIG_PANT_BYTES];
    int e, i;
    chequea_error();
    for (;;) {
        uint8_t f;
        int fila;
        tick_begin();
        memcpy(snap, G.pantalla_mem, sizeof snap);
        f = orig_main_loop2_iter();
        chequea_error();
        linea_I("I", tick);
        lineas_O();
        for (fila = 1; fila <= 20; fila++) {
            int base = 1 + fila * ORIG_FILA_BYTES;
            if (memcmp(snap + base, G.pantalla_mem + base, ORIG_FILA_BYTES)) {
                printf("M %d ", fila);
                fwrite(G.pantalla_mem + base + 1, 1, 28, stdout);
                putchar('\n');
            }
        }
        if (f) {
            uint8_t r = orig_players2_tras_main_loop2();
            if (r == ORIG_P2_FIN)
                break;
            if (r == ORIG_P2_SIGUE_NIVEL) {
                orig_nivel_inicio();
                chequea_error();
            }
            orig_vida_inicio();
        }
    }
    /* epilogo (punto P13 del oraculo): epikeys de esta partida */
    games_ended++;
    for (e = 0; e < nepikeys; e++)
        if (epikeys[e].iter == games_ended) {
            memset(G.presionada, 0, sizeof G.presionada);
            for (i = 0; i < epikeys[e].n; i++)
                G.presionada[epikeys[e].sc[i] & 127] = 1;
        }
    orig_players2_fin();
    if (orig_muestra_final_inicio(fin_buf)) {
        /* repeat until keypressed: el oraculo devuelve true enseguida */
    }
    orig_players2_epilogo(fin_buf, gameo_buf, presen_buf);
}

static long num_arg(const char *s)
{
    return strtol(s, NULL, 0);
}

static int lee_teclas(keyline_t *k)
{
    char *tok = strtok(NULL, " \t\r\n");
    if (!tok) return -1;
    k->iter = atol(tok);
    k->n = 0;
    while ((tok = strtok(NULL, " \t\r\n")) && k->n < 128)
        k->sc[k->n++] = (uint8_t)atoi(tok);
    return 0;
}

int main(int argc, char **argv)
{
    const char *lvl_path = "reference/original/src/PACMAN.LVL";
    const char *col_path = "reference/original/src/PACMAN.COL";
    const char *fin_path = "reference/original/src/FIN.COL";
    const char *gameo_path = "reference/original/src/GAMEO.COL";
    const char *presen_path = "reference/original/src/DPAC2.COL";
    const char *esc_path = NULL;
    int modelo = ORIG_DIR_PILA;
    int cs_hi = -1;
    long seg_sprite = -1;
    int level = 1, menu = 0, nivini = 1;
    uint8_t param = ORIG_PARAM_NINGUNO;
    uint8_t v1 = 5, v2 = 0, comp = 0;
    FILE *f;
    char line[8192];
    int a;

    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--lvl") && a + 1 < argc) lvl_path = argv[++a];
        else if (!strcmp(argv[a], "--col") && a + 1 < argc) col_path = argv[++a];
        else if (!strcmp(argv[a], "--fin") && a + 1 < argc) fin_path = argv[++a];
        else if (!strcmp(argv[a], "--gameo") && a + 1 < argc) gameo_path = argv[++a];
        else if (!strcmp(argv[a], "--presen") && a + 1 < argc) presen_path = argv[++a];
        else if (!strcmp(argv[a], "--direccion") && a + 1 < argc) {
            const char *m = argv[++a];
            if (!strcmp(m, "pila")) modelo = ORIG_DIR_PILA;
            else if (!strcmp(m, "cero")) modelo = ORIG_DIR_CERO;
            else if (!strcmp(m, "persiste")) modelo = ORIG_DIR_PERSISTE;
            else { fprintf(stderr, "modelo desconocido %s\n", m); return 2; }
        } else if (!strcmp(argv[a], "--cs-hi") && a + 1 < argc) cs_hi = (int)num_arg(argv[++a]);
        else if (!strcmp(argv[a], "--seg-sprite") && a + 1 < argc) seg_sprite = num_arg(argv[++a]);
        else if (argv[a][0] == '-' && argv[a][1]) { fprintf(stderr, "opcion desconocida %s\n", argv[a]); return 2; }
        else esc_path = argv[a];
    }
    if (!esc_path) {
        fprintf(stderr, "uso: %s [opciones] escenario.txt\n", argv[0]);
        return 2;
    }

    f = fopen(esc_path, "r");
    if (!f) { fprintf(stderr, "no se puede abrir %s\n", esc_path); return 2; }
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#'), *tok;
        if (h) *h = 0;
        tok = strtok(line, " \t\r\n");
        if (!tok) continue;
        if (!strcmp(tok, "level")) level = atoi(strtok(NULL, " \t\r\n"));
        else if (!strcmp(tok, "mode")) {
            const char *m = strtok(NULL, " \t\r\n");
            if (!strcmp(m, "single")) { v1 = 5; v2 = 0; comp = 0; }
            else if (!strcmp(m, "cooperative")) { v1 = 5; v2 = 5; comp = 0; }
            else if (!strcmp(m, "competitive")) { v1 = 5; v2 = 5; comp = 1; }
            else { fprintf(stderr, "modo desconocido %s\n", m); return 2; }
        } else if (!strcmp(tok, "iterations")) iterations = atol(strtok(NULL, " \t\r\n"));
        else if (!strcmp(tok, "menu")) menu = atoi(strtok(NULL, " \t\r\n")) != 0;
        else if (!strcmp(tok, "nivini")) nivini = atoi(strtok(NULL, " \t\r\n"));
        else if (!strcmp(tok, "param")) {
            const char *m = strtok(NULL, " \t\r\n");
            if (!strcmp(m, "cheat")) param = ORIG_PARAM_CHEAT;
            else if (!strcmp(m, "test")) param = ORIG_PARAM_TEST;
            else if (!strcmp(m, "none")) param = ORIG_PARAM_NINGUNO;
            else { fprintf(stderr, "param desconocido %s\n", m); return 2; }
        } else if (!strcmp(tok, "seeds")) {
            while ((tok = strtok(NULL, " \t\r\n")) && nseeds < MAX_SEEDS)
                seeds[nseeds++] = (int32_t)strtoll(tok, NULL, 0);
        } else if (!strcmp(tok, "keys")) {
            if (nkeys >= MAX_KEYS || lee_teclas(&keys[nkeys++])) {
                fprintf(stderr, "linea keys invalida\n"); return 2;
            }
        } else if (!strcmp(tok, "epikeys")) {
            if (nepikeys >= MAX_KEYS || lee_teclas(&epikeys[nepikeys++])) {
                fprintf(stderr, "linea epikeys invalida\n"); return 2;
            }
        } else {
            fprintf(stderr, "linea desconocida: %s\n", tok);
            return 2;
        }
    }
    fclose(f);
    if (level < 0 || level > 255) { fprintf(stderr, "level fuera de rango\n"); return 2; }
    if (nivini < 0 || nivini > 255) { fprintf(stderr, "nivini fuera de rango\n"); return 2; }

    if (read_file(lvl_path, lvl_buf, sizeof lvl_buf)) return 2;
    if (read_file(col_path, col_buf, sizeof col_buf)) return 2;
    if (read_file(fin_path, fin_buf, sizeof fin_buf)) return 2;
    if (read_file(gameo_path, gameo_buf, sizeof gameo_buf)) return 2;
    if (read_file(presen_path, presen_buf, sizeof presen_buf)) return 2;

    orig_init(lvl_buf, col_buf, evento, semilla);
    G.fade_compacto = (uint8_t)!getenv("ORIG_FADE_LARGO");
    G.cfg.modelo_direccion = (uint8_t)modelo;
    if (cs_hi >= 0) G.cfg.cs_hi = (uint8_t)cs_hi;
    if (seg_sprite >= 0) {
        G.cfg.seg_sprite = (uint16_t)seg_sprite;
        orig_memoria_vecina();
    }

    if (menu) {
        /* programa completo: presentacion, menu y partidas encadenadas */
        orig_programa_inicio(param, (uint8_t)nivini, presen_buf);
        for (;;) {
            uint8_t r;
            tick_begin();
            orig_menu_iter_inicio();
            for (;;) {
                r = orig_menu_paso(presen_buf);
                chequea_error();
                if (r != ORIG_MENU_JUEGO)
                    break;
                partida();
            }
            linea_I("N", tick);
            lineas_O();
            if (r == ORIG_MENU_SALIR) {
                orig_programa_fin(presen_buf);
                fin("salida");
            }
        }
    }

    /* players2 solo, como F1/F2/F3 del menu recien arrancado el programa */
    G.cheat_mode = (uint8_t)(param == ORIG_PARAM_CHEAT);
    orig_players2_inicio((uint8_t)level, v1, v2, comp);
    partida();
    fin((G.vidas == 0 && G.vidas2 == 0) ? "gameover" : "until");
    return 0;
}
