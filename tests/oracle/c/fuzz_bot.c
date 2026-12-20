/* Double Pacman Amiga - generador de escenarios para tests/oracle/fuzz.py.
 *
 * Juega en lazo cerrado sobre el motor C literal (src/orig) y escribe por
 * stdout un escenario en el formato de tests/oracle/TRACE-SPEC.md.  El
 * escenario es solo entrada: despues se reproduce en el oraculo Pascal y en
 * el motor C y se comparan las trazas, asi que la calidad del bot (o un
 * error del motor C) no afecta la validez de la comparacion.
 *
 * uso: fuzz_bot --seed N --level L --mode M --iterations N [--seeds s...]
 *               [--cs-hi N] [--esc-at N] [--sacrificio P] [--caos P]
 *               [--param none|cheat|test] [--lvl RUTA] [--col RUTA]
 *      fuzz_bot --menu --seed N --games G --game-iters N [--param P]
 *               [--nivini N] [--corte N] [...]
 *
 * --menu genera un escenario 'menu 1' (TRACE-SPEC v2): el programa entero.
 * Espera en el menu, elige F1/F2/F3 (a veces dos a la vez), juega G
 * partidas encadenadas (cada una: bot hasta --game-iters iteraciones y
 * despues termina con sacrificios '1'/'2' hasta el game over, o con Esc),
 * en cada epilogo suelta las teclas (o deja una F o Esc apretada) y al final
 * sale con Esc.  --corte N pone 'iterations' en N (corte a mitad de camino);
 * sin --corte el tope queda por encima del total.
 *
 * Cada jugador alterna fases elegidas al azar (semilla --seed):
 *   bot    BFS al punto/pastilla mas cercano, persigue fantasmas azules y la
 *          fruta, evita fantasmas normales (a veces no);
 *   caos   combinaciones de teclas al azar (una, diagonales, tres, cuatro,
 *          ninguna) que cambian cada 1..25 iteraciones;
 *   quieto sin teclas.
 * En cualquier fase puede agregar una tecla perpendicular (diagonal) y, con
 * probabilidad --sacrificio por iteracion, pulsar '1'/'2' de 1 a 3 iteraciones.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "orig_core.h"

#define MAX_SEEDS 1024

static uint8_t lvl_buf[ORIG_NIVELES * ORIG_REG_BYTES];
static uint8_t col_buf[768];
static int32_t seeds[MAX_SEEDS];
static int nseeds, iseed;

static uint32_t rs = 1;
static uint32_t rnd(void)
{
    /* xorshift32 */
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}
static int rn(int n) { return (int)(rnd() % (uint32_t)n); }
static int chance(double p) { return (rnd() & 0xFFFFFF) < (uint32_t)(p * 16777216.0); }

static int32_t semilla(void)
{
    if (nseeds == 0) return 0;
    if (iseed < nseeds) return seeds[iseed++];
    return seeds[nseeds - 1];
}

static void evento(const orig_evento_t *e) { (void)e; }

/* teclas tal como las tendria presionada[] en los drivers de traza */
static uint8_t cur[128];
static FILE *body;

static void pon_teclas(long it, const int *sc, int n)
{
    uint8_t nuevo[128];
    int k;
    memset(nuevo, 0, sizeof nuevo);
    for (k = 0; k < n; k++) nuevo[sc[k] & 127] = 1;
    if (memcmp(nuevo, cur, sizeof cur)) {
        fprintf(body, "keys %ld", it);
        for (k = 0; k < 128; k++) if (nuevo[k]) fprintf(body, " %d", k);
        fprintf(body, "\n");
        memcpy(cur, nuevo, sizeof cur);
    }
    memcpy(G.presionada, cur, sizeof cur);
}

static int read_file(const char *path, uint8_t *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) { fprintf(stderr, "no se puede abrir %s\n", path); return -1; }
    n = fread(buf, 1, size, f);
    fclose(f);
    return n == size ? 0 : -1;
}

enum { F_BOT, F_CAOS, F_QUIETO };

typedef struct {
    int up, down, left, right, sacr;   /* scancodes */
    int fase, fin_fase;
    int evita;                          /* bot: evita fantasmas */
    int caos_cada, caos_prox;
    uint8_t teclas[4];                  /* up down left right presionadas */
    int diag;                           /* tecla extra perpendicular, -1 = no */
    int sacr_hasta;
    int diag_prob_x100;
} jugador_t;

static jugador_t J[2];
static double prob_sacr = 0.0007, prob_caos = 0.3;

static int transitable(int x, int y, int dx)
{
    uint8_t c;
    if (x < 1 || x > 28 || y < 1 || y > 20) return 0;
    c = orig_celda((int16_t)y, (int16_t)x);
    if (c == ' ' || c == '.' || c == ',' || c == 'n') return 1;
    if (c == '*' && dx > 0) return 1;
    return 0;
}

/* BFS desde (sx,sy); devuelve direccion 0..3 (arriba, abajo, izq, der) del
 * primer paso hacia el objetivo mas cercano, o -1. */
static int bfs(int sx, int sy, const tipo_pacman *fantasmas, const uint8_t *est,
               int evita, int quiere_presas, int quiere_fruta)
{
    static int16_t cola[600];
    static int8_t primero[21][29];
    static uint8_t visto[21][29], peligro[21][29], presa[21][29];
    static const int DX[4] = {0, 0, -1, 1}, DY[4] = {-1, 1, 0, 0};
    int k, h = 0, t = 0, pas;
    for (pas = 0; pas < 2; pas++) {
        int con_evitar = evita && pas == 0;
        memset(visto, 0, sizeof visto);
        memset(peligro, 0, sizeof peligro);
        memset(presa, 0, sizeof presa);
        for (k = 0; k < 4; k++) {
            int gx = fantasmas[k].px / 11, gy = fantasmas[k].py / 9, ax, ay;
            if (est[k] == 1 && con_evitar)
                for (ax = -1; ax <= 1; ax++)
                    for (ay = -1; ay <= 1; ay++)
                        if (gx + ax >= 0 && gx + ax <= 28 && gy + ay >= 0 && gy + ay <= 20)
                            peligro[gy + ay][gx + ax] = 1;
            if (est[k] == 0 && quiere_presas && gx >= 0 && gx <= 28 && gy >= 0 && gy <= 20)
                presa[gy][gx] = 1;
        }
        if (quiere_fruta) presa[11][14] = 1;
        h = t = 0;
        if (sx < 1 || sx > 28 || sy < 1 || sy > 20) return -1;
        visto[sy][sx] = 1;
        primero[sy][sx] = -1;
        cola[t++] = (int16_t)(sy * 29 + sx);
        while (h < t) {
            int x = cola[h] % 29, y = cola[h] / 29;
            h++;
            if (primero[y][x] >= 0) {
                uint8_t c = orig_celda((int16_t)y, (int16_t)x);
                if (presa[y][x]) return primero[y][x];
                if (!quiere_presas && (c == '.' || c == ',' || c == 'n')) return primero[y][x];
            }
            for (k = 0; k < 4; k++) {
                int nx = x + DX[k], ny = y + DY[k];
                /* tunel: px > 296 -> 12 y px < 12 -> 296 (CICLO1.INC) */
                if (k == 3 && x == 26 && transitable(27, y, 1) && transitable(2, y, 1)) nx = 2;
                else if (k == 2 && x == 2 && transitable(1, y, -1) && transitable(26, y, -1)) nx = 26;
                if (!transitable(nx, ny, DX[k])) continue;
                if (visto[ny][nx]) continue;
                if (con_evitar && peligro[ny][nx]) continue;
                visto[ny][nx] = 1;
                primero[ny][nx] = (int8_t)(primero[y][x] >= 0 ? primero[y][x] : k);
                cola[t++] = (int16_t)(ny * 29 + nx);
            }
        }
    }
    return -1;
}

static void nueva_fase(jugador_t *j, long it)
{
    double r = (double)(rnd() % 1000) / 1000.0;
    if (r < prob_caos) j->fase = F_CAOS;
    else if (r < prob_caos + 0.05) j->fase = F_QUIETO;
    else j->fase = F_BOT;
    j->fin_fase = (int)it + 40 + rn(900);
    j->evita = chance(0.8);
    j->caos_cada = 1 + rn(25);
    j->caos_prox = (int)it;
    j->diag_prob_x100 = rn(4) == 0 ? rn(60) : 0;
}

static void decide(jugador_t *j, int idx, long it)
{
    tipo_pacman *p = idx == 0 ? &G.p1 : &G.p2;
    uint8_t muerto = idx == 0 ? G.perdi_vida : G.perdi_vida2;
    if (it >= j->fin_fase) nueva_fase(j, it);
    if (j->fase == F_QUIETO) {
        memset(j->teclas, 0, 4);
        j->diag = -1;
    } else if (j->fase == F_CAOS) {
        if (it >= j->caos_prox) {
            int k, modo = rn(6);
            memset(j->teclas, 0, 4);
            j->diag = -1;
            if (modo == 1 || modo == 2) j->teclas[rn(4)] = 1;
            else if (modo == 3) { j->teclas[rn(2)] = 1; j->teclas[2 + rn(2)] = 1; }
            else if (modo == 4) { for (k = 0; k < 4; k++) j->teclas[k] = 1; j->teclas[rn(4)] = 0; }
            else if (modo == 5) { for (k = 0; k < 4; k++) j->teclas[k] = (uint8_t)rn(2); }
            j->caos_prox = (int)it + j->caos_cada + rn(j->caos_cada + 1);
        }
    } else if (!muerto && p->px % 11 == 0 && p->py % 9 == 0) {
        tipo_pacman f[4];
        uint8_t est[4];
        int d = -1, presas;
        f[0] = G.m; f[1] = G.m2; f[2] = G.m3; f[3] = G.m4;
        est[0] = G.st; est[1] = G.st2; est[2] = G.st3; est[3] = G.st4;
        presas = (est[0] == 0 || est[1] == 0 || est[2] == 0 || est[3] == 0);
        if (presas || G.fruta_on)
            d = bfs(p->px / 11, p->py / 9, f, est, j->evita, 1, G.fruta_on);
        if (d < 0)
            d = bfs(p->px / 11, p->py / 9, f, est, j->evita, 0, 0);
        if (d < 0) d = rn(4);
        memset(j->teclas, 0, 4);
        j->teclas[d] = 1;
        j->diag = -1;
        if (j->diag_prob_x100 && rn(100) < j->diag_prob_x100)
            j->diag = d < 2 ? 2 + rn(2) : rn(2);
    }
    if (j->sacr_hasta < it && chance(prob_sacr))
        j->sacr_hasta = (int)it + rn(3);
}

static int arma(int *sc)
{
    int n = 0, i, k;
    for (i = 0; i < 2; i++) {
        jugador_t *j = &J[i];
        int codes[4];
        codes[0] = j->up; codes[1] = j->down; codes[2] = j->left; codes[3] = j->right;
        for (k = 0; k < 4; k++)
            if (j->teclas[k] || j->diag == k) sc[n++] = codes[k];
    }
    return n;
}

static void arma_jugadores(uint8_t v2)
{
    int a;
    J[0].up = 72; J[0].down = 80; J[0].left = 75; J[0].right = 77; J[0].sacr = 2;
    J[1].up = 17; J[1].down = 31; J[1].left = 30; J[1].right = 32; J[1].sacr = 3;
    for (a = 0; a < 2; a++) {
        J[a].diag = -1;
        J[a].sacr_hasta = -1;
        nueva_fase(&J[a], 1);
    }
    if (v2 == 0 && !chance(0.2)) { J[1].fase = F_QUIETO; J[1].fin_fase = 0x7FFFFFFF; }
}

/* Programa completo (escenario 'menu 1'). */
static int menu_main(int games, long game_iters, int param, int nivini, long corte)
{
    char *buf = NULL;
    size_t len = 0;
    long it = 0;
    int jugadas = 0, salir = 0, k;
    long espera = rn(40);
    body = open_memstream(&buf, &len);
    if (!body) return 2;
    memset(cur, 0, sizeof cur);
    orig_programa_inicio((uint8_t)param, (uint8_t)nivini, NULL);
    while (!salir && it < 400000) {
        uint8_t r;
        int sc[4], n = 0;
        it++;
        if (espera > 0) {
            espera--;
        } else if (jugadas < games) {
            int c = rn(100);
            sc[n++] = 59 + rn(3);
            if (c < 8) sc[n++] = 59 + rn(3);           /* dos F a la vez */
            if (c >= 8 && c < 11) sc[n++] = 1;         /* F con Esc */
        } else {
            sc[n++] = 1;
        }
        pon_teclas(it, sc, n);
        orig_menu_iter_inicio();
        for (;;) {
            r = orig_menu_paso(NULL);
            if (G.runerror) { salir = 1; break; }
            if (r != ORIG_MENU_JUEGO) break;
            /* ---- una partida ---- */
            {
                long g_it = 0, presup = game_iters / 2 + rn((int)game_iters + 1);
                int fin_esc = chance(0.15), e;
                int ep[4], nep = 0;
                arma_jugadores(G.vidas2);
                jugadas++;
                for (;;) {
                    uint8_t f;
                    int s2[16], m = 0;
                    it++;
                    g_it++;
                    if (g_it <= presup) {
                        decide(&J[0], 0, it);
                        decide(&J[1], 1, it);
                        m = arma(s2);
                        if (J[0].sacr_hasta >= it) s2[m++] = 2;
                        if (J[1].sacr_hasta >= it) s2[m++] = 3;
                    } else if (fin_esc) {
                        s2[m++] = 1;
                    } else {
                        /* sacrificar todas las vidas: '1' y '2' (con algo de
                           movimiento para no quedar trabado entre celdas) */
                        decide(&J[0], 0, it);
                        decide(&J[1], 1, it);
                        m = arma(s2);
                        s2[m++] = 2;
                        s2[m++] = 3;
                    }
                    pon_teclas(it, s2, m);
                    f = orig_main_loop2_iter();
                    if (G.runerror) { salir = 1; break; }
                    if (f) {
                        uint8_t rr = orig_players2_tras_main_loop2();
                        if (rr == ORIG_P2_FIN) break;
                        if (rr == ORIG_P2_SIGUE_NIVEL) orig_nivel_inicio();
                        orig_vida_inicio();
                    }
                    if (it > 380000) { salir = 1; break; }
                }
                if (salir) break;
                /* epilogo: soltar todo (lo comun), dejar una F, Esc, o nada */
                e = rn(100);
                if (e < 75) nep = 0;
                else if (e < 87) ep[nep++] = 59 + rn(3);
                else if (e < 92) ep[nep++] = 1;
                else nep = -1;
                if (nep >= 0) {
                    fprintf(body, "epikeys %d", jugadas);
                    for (k = 0; k < nep; k++) fprintf(body, " %d", ep[k]);
                    fprintf(body, "\n");
                    memset(cur, 0, sizeof cur);
                    for (k = 0; k < nep; k++) cur[ep[k]] = 1;
                    memcpy(G.presionada, cur, sizeof cur);
                }
                orig_players2_fin();
                orig_muestra_final_inicio(NULL);
                orig_players2_epilogo(NULL, NULL, NULL);
                espera = rn(60);
            }
        }
        if (r == ORIG_MENU_SALIR) salir = 1;
    }
    fclose(body);
    printf("menu 1\n");
    if (param == ORIG_PARAM_CHEAT) printf("param cheat\n");
    if (param == ORIG_PARAM_TEST) printf("param test\nnivini %d\n", nivini);
    printf("iterations %ld\n", corte > 0 ? corte : it + 10);
    if (nseeds) {
        printf("seeds");
        for (k = 0; k < nseeds; k++) printf(" %ld", (long)seeds[k]);
        printf("\n");
    }
    fwrite(buf, 1, len, stdout);
    free(buf);
    return 0;
}

int main(int argc, char **argv)
{
    const char *lvl_path = "reference/original/src/PACMAN.LVL";
    const char *col_path = "reference/original/src/PACMAN.COL";
    const char *mode = "single";
    int level = 1, a, cs_hi = 17;
    long seg_sprite = 0x4989;
    long iterations = 3000, esc_at = 0, it;
    uint8_t v1 = 5, v2 = 0, comp = 0;
    int prev[16], nprev = -1;
    int prev_sacr = 0;
    int menu = 0, games = 2, param = ORIG_PARAM_NINGUNO, nivini = 1;
    long game_iters = 3000, corte = 0;

    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--seed") && a + 1 < argc) rs = (uint32_t)strtoul(argv[++a], NULL, 0) * 2654435761u + 12345u;
        else if (!strcmp(argv[a], "--level") && a + 1 < argc) level = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--mode") && a + 1 < argc) mode = argv[++a];
        else if (!strcmp(argv[a], "--iterations") && a + 1 < argc) iterations = atol(argv[++a]);
        else if (!strcmp(argv[a], "--esc-at") && a + 1 < argc) esc_at = atol(argv[++a]);
        else if (!strcmp(argv[a], "--cs-hi") && a + 1 < argc) cs_hi = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--seg-sprite") && a + 1 < argc) seg_sprite = strtol(argv[++a], NULL, 0);
        else if (!strcmp(argv[a], "--sacrificio") && a + 1 < argc) prob_sacr = atof(argv[++a]);
        else if (!strcmp(argv[a], "--caos") && a + 1 < argc) prob_caos = atof(argv[++a]);
        else if (!strcmp(argv[a], "--lvl") && a + 1 < argc) lvl_path = argv[++a];
        else if (!strcmp(argv[a], "--col") && a + 1 < argc) col_path = argv[++a];
        else if (!strcmp(argv[a], "--menu")) menu = 1;
        else if (!strcmp(argv[a], "--games") && a + 1 < argc) games = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--game-iters") && a + 1 < argc) game_iters = atol(argv[++a]);
        else if (!strcmp(argv[a], "--nivini") && a + 1 < argc) nivini = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--corte") && a + 1 < argc) corte = atol(argv[++a]);
        else if (!strcmp(argv[a], "--param") && a + 1 < argc) {
            const char *m = argv[++a];
            if (!strcmp(m, "cheat")) param = ORIG_PARAM_CHEAT;
            else if (!strcmp(m, "test")) param = ORIG_PARAM_TEST;
            else param = ORIG_PARAM_NINGUNO;
        }
        else if (!strcmp(argv[a], "--seeds")) {
            char *end;
            while (a + 1 < argc) {
                long long v = strtoll(argv[a + 1], &end, 0);
                if (end == argv[a + 1] || *end) break;
                if (nseeds < MAX_SEEDS) seeds[nseeds++] = (int32_t)v;
                a++;
            }
        } else { fprintf(stderr, "fuzz_bot: opcion desconocida %s\n", argv[a]); return 2; }
    }
    if (rs == 0) rs = 1;
    if (!strcmp(mode, "single")) { v1 = 5; v2 = 0; comp = 0; }
    else if (!strcmp(mode, "cooperative")) { v1 = 5; v2 = 5; comp = 0; }
    else if (!strcmp(mode, "competitive")) { v1 = 5; v2 = 5; comp = 1; }
    else { fprintf(stderr, "fuzz_bot: modo desconocido\n"); return 2; }
    if (read_file(lvl_path, lvl_buf, sizeof lvl_buf) || read_file(col_path, col_buf, sizeof col_buf))
        return 2;
    if (menu) {
        orig_init(lvl_buf, col_buf, evento, semilla);
        G.cfg.cs_hi = (uint8_t)cs_hi;
        G.cfg.seg_sprite = (uint16_t)seg_sprite;
        orig_memoria_vecina();
        return menu_main(games, game_iters, param, nivini, corte);
    }

    printf("level %d\nmode %s\niterations %ld\n", level, mode, iterations);
    if (param == ORIG_PARAM_CHEAT) printf("param cheat\n");
    if (nseeds) {
        printf("seeds");
        for (a = 0; a < nseeds; a++) printf(" %ld", (long)seeds[a]);
        printf("\n");
    }

    J[0].up = 72; J[0].down = 80; J[0].left = 75; J[0].right = 77; J[0].sacr = 2;
    J[1].up = 17; J[1].down = 31; J[1].left = 30; J[1].right = 32; J[1].sacr = 3;
    for (a = 0; a < 2; a++) {
        J[a].diag = -1;
        J[a].sacr_hasta = -1;
        nueva_fase(&J[a], 1);
    }
    /* en modo single el jugador 2 casi siempre queda quieto */
    if (v2 == 0 && !chance(0.2)) { J[1].fase = F_QUIETO; J[1].fin_fase = 0x7FFFFFFF; }

    orig_init(lvl_buf, col_buf, evento, semilla);
    G.cfg.cs_hi = (uint8_t)cs_hi;
    G.cfg.seg_sprite = (uint16_t)seg_sprite;
    orig_memoria_vecina();
    G.cheat_mode = (uint8_t)(param == ORIG_PARAM_CHEAT);
    orig_players2_inicio((uint8_t)level, v1, v2, comp);
    if (G.runerror) return 0;

    for (it = 1;; it++) {
        int sc[16], n, k, changed, sacr_now = 0;
        uint8_t fin;
        if (esc_at && it >= esc_at) {
            n = 1; sc[0] = 1;
        } else {
            decide(&J[0], 0, it);
            decide(&J[1], 1, it);
            n = arma(sc);
            if (J[0].sacr_hasta >= it) { sc[n++] = 2; sacr_now = 1; }
            if (J[1].sacr_hasta >= it) { sc[n++] = 3; sacr_now = 1; }
        }
        changed = (n != nprev);
        for (k = 0; !changed && k < n; k++) if (sc[k] != prev[k]) changed = 1;
        if (changed || (sacr_now != prev_sacr && sacr_now)) {
            printf("keys %ld", it);
            for (k = 0; k < n; k++) printf(" %d", sc[k]);
            printf("\n");
            memcpy(prev, sc, sizeof sc);
            nprev = n;
        }
        prev_sacr = sacr_now;
        memset(G.presionada, 0, sizeof G.presionada);
        for (k = 0; k < n; k++) G.presionada[sc[k]] = 1;

        fin = orig_main_loop2_iter();
        if (G.runerror) break;
        if (G.vidas == 0 && G.vidas2 == 0) break;
        if (G.presionada[1]) break;
        if (it >= iterations) break;
        if (fin) {
            uint8_t r = orig_players2_tras_main_loop2();
            if (r == ORIG_P2_FIN) break;
            if (r == ORIG_P2_SIGUE_NIVEL) orig_nivel_inicio();
            orig_vida_inicio();
        }
    }
    return 0;
}
