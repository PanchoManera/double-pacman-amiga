/* Double Pacman Amiga, derivado del juego GPL-2.0 de Mauro Cifuentes (1994).
 *
 * orig_core: traduccion LITERAL a C del motor Turbo Pascal 7 original
 * (reference/original/src: PACMAN.PAS, CICLO1.INC, MONSTER1.INC, PAC2.PAS,
 * MULTITEC.PAS).  Mismos nombres, mismos tipos, mismo orden de sentencias.
 *
 *   byte     -> uint8_t   (wrap modulo 256)
 *   shortint -> int8_t
 *   word     -> uint16_t
 *   integer  -> int16_t
 *   longint  -> int32_t
 *   boolean  -> uint8_t (0/1)
 *
 * Apto para 68000 con -mshort (int de 16 bits): solo tipos de ancho fijo,
 * sin float, sin malloc, sin libc (solo <stdint.h>).
 *
 * Todo lo que el original hacia contra el hardware (Sound/NoSound, wait_ms,
 * show de FSPRITE3, setcol, borra_punto sobre back^, gotoxy/write, fades)
 * sale por un unico callback de eventos, sincronico y en el orden exacto en
 * que el original lo ejecutaba.  La plataforma dibuja/suena con eso; el
 * estado (onscreen[], pantalla, contadores) se puede leer en G durante el
 * callback, igual que FSPRITE3 leia onscreen[] dentro de show.
 */
#ifndef ORIG_CORE_H
#define ORIG_CORE_H
#include <stdint.h>

/* Registro 'registro' de PACMAN.LVL: 627 bytes, el 0 es dummy, 1..100 */
#define ORIG_REG_BYTES 627u
#define ORIG_NIVELES 101u

/* tipo_pacman (PAC2.PAS) */
typedef struct {
    uint16_t px, py;     /* word */
    int8_t dx, dy;       /* shortint */
} tipo_pacman;

/* OnScreen_Part_Type de FSPRITE3 (inferido del uso: x,y aceptan -1) */
typedef struct {
    int16_t x, y;
    int16_t num;
    uint8_t on;
} orig_onscreen_t;

/* pantalla^ : array[1..20] of string[28] en memoria plana.  La fila f
 * (1..20) empieza en mem[1 + f*29]; mem[1+f*29] es el byte de longitud (28)
 * y mem[1+f*29+c] es el caracter c (1..28).  Filas 0 y 21 son guardas en
 * cero (memoria fuera del getmem original).  Con $R- el original podia
 * indexar columna 0 (byte de longitud) o 29 (longitud de la fila siguiente);
 * la disposicion plana lo reproduce. */
#define ORIG_FILA_BYTES 29
#define ORIG_PANT_BYTES (1 + 22 * ORIG_FILA_BYTES + 1)

/* ---- Eventos ---------------------------------------------------------- */
enum {
    ORIG_EV_SOUND = 1,       /* a = hz                                   */
    ORIG_EV_NOSOUND,         /*                                          */
    ORIG_EV_WAIT,            /* a = ms, b = ORIG_WAIT_*, c = ORIG_RETRACE_* */
    ORIG_EV_SHOW,            /* a = os (cantidad de sprites a mostrar)   */
    ORIG_EV_RANDOMIZE,       /* valor = nuevo RandSeed                   */
    ORIG_EV_RANDOM,          /* a = rango, b = resultado                 */
    ORIG_EV_MUESTRA_VIDAS,   /* (gotoxy 5,1 vidas / gotoxy 25,1 vidas2)  */
    ORIG_EV_TEXT,            /* a = x, b = y, texto = cadena escrita     */
    ORIG_EV_BLOCK,           /* a = ORIG_BLOQUE_*, b = pasos, c = ms/paso*/
    ORIG_EV_SETCOL,          /* a = numcol, b = r, c = g, d = b          */
    ORIG_EV_BORRA_PUNTO,     /* a = x, b = y (parametros de borra_punto) */
    ORIG_EV_BORRA_PUNTO_GROSO,
    ORIG_EV_FONDO,           /* BACK^:=ACT; MID^:=BACK^; ACT:=BACK^      */
    ORIG_EV_BORRA_PANTALLAS, /* fillchar(back^,64000,0); mid^:=back^; ACT:=BACK^ */
    /* Agregados (v2, ver final del archivo) */
    ORIG_EV_LOAD_SCREEN,     /* a = ORIG_PANTALLA_*: load_screen(nombre,act)
                                (la imagen va directo a la VGA visible)    */
    ORIG_EV_ESPERA_TECLA,    /* muestra_final: repeat until keypressed       */
    ORIG_EV_TEXTMODE,        /* a = modo (3): textmode al salir del programa */
    ORIG_EV_RUNERROR         /* a = codigo de error de ejecucion de TP7
                                (100 lectura de PACMAN.LVL fuera de rango,
                                200 division por cero); el programa original
                                termina ahi.  Tambien queda en G.runerror. */
    ,ORIG_EV_FADE_PASO       /* (v4) solo con G.fade_compacto: los 256 setcol
                                de un paso de fadein / Fade_to_black(2) en un
                                evento.  a = k (paso, desde 1), b =
                                ORIG_RETRACE_FADEIN o _FADEOUT, dac = paleta
                                destino (NULL = negro).  El color t de ese
                                paso lo da orig_fade_color; la traza los
                                expande y el oraculo los compara uno a uno. */
};

enum { ORIG_WAIT_MS = 0, ORIG_WAIT_RETRACE = 1, ORIG_WAIT_LITTLE_BIT = 2 };
/* c de ORIG_EV_WAIT con b = ORIG_WAIT_RETRACE: de donde viene la espera
 * (agregado v3; la traza del oraculo no lo imprime). */
enum { ORIG_RETRACE_NORMAL = 0, ORIG_RETRACE_FADEIN = 1, ORIG_RETRACE_FADEOUT = 2 };
enum { ORIG_BLOQUE_SONIDO_FANTASMA = 0, ORIG_BLOQUE_ME_CAGASTES = 1 };

typedef struct {
    uint8_t tipo;
    int16_t a, b, c, d;
    int32_t valor;
    const char *texto;   /* solo ORIG_EV_TEXT; valido durante el callback */
    const uint8_t *dac;  /* (v4) solo ORIG_EV_FADE_PASO */
} orig_evento_t;

typedef void (*orig_evento_fn)(const orig_evento_t *e);
typedef int32_t (*orig_semilla_fn)(void);   /* valor de RandSeed para Randomize */

/* Modelo del local no inicializado 'direccion' de ciclo_Monstruos.
 * En el EXE original es [bp-1], donde el chequeo de pila (call far) deja
 * el byte alto del CS principal en cada llamada; normal/cagado/ojitos no
 * asignan nada en pasillos rectos (a,b solos o d,i solos).
 * Ver orig_core.c (comentario "MODELO PILA") para la deduccion.          */
enum {
    ORIG_DIR_PILA = 0,    /* direccion := cfg.cs_hi en cada llamada (defecto) */
    ORIG_DIR_CERO = 1,    /* direccion := 0 en cada llamada (sin efecto)      */
    ORIG_DIR_PERSISTE = 2 /* conserva el ultimo valor de ciclo_Monstruos      */
};

typedef struct {
    uint8_t modelo_direccion;   /* ORIG_DIR_*                                  */
    uint8_t cs_hi;              /* byte alto del CS del programa principal
                                   (17 = LOADFIX; 1..4 = fantasmas "raros") */
    uint16_t seg_sprite;        /* segmento del 1er bloque de pixeles de
                                   ReadSprites (fila 21 de pantalla^)       */
} orig_cfg_t;

/* ---- Estado global: mismos nombres que el original ------------------- */
typedef struct {
    /* PACMAN.PAS globals usados por el juego */
    uint16_t cm1, conta_inmunidad_1;
    uint16_t cm2, conta_inmunidad_2;
    uint8_t ret_fino_p, ret_fino_m;
    uint16_t conta_mientras_fruta, conta_fruta, aparece_fruta;
    uint8_t conta_morfados, conta2, conta3;
    uint8_t c_principal, velm, velm2, velm3, velm4, velp, velp2, guarda_velm,
            contam1, contam2, contam3, contam4;
    uint8_t avanzam, avanzam2, avanzam3, avanzam4, avanzap, avanzap2,
            fruta_on, competitive, s, cheat_mode;
    int8_t posicion2, posicion;
    uint16_t cantidad, contam, contador;
    uint8_t divimons, divisor;
    uint8_t ultimo, vidas, vidas2, x, y, x2, y2;
    tipo_pacman p1, p2, m, m2, m3, m4;
    uint8_t posm, posm2, posm3, posm4, st, st2, st3, st4;
    uint16_t conta_morfar;
    uint8_t perdi_vida, perdi_vida2;
    uint16_t contasalida;
    uint8_t cuanto;
    uint16_t dificultad;
    int32_t puntaje, puntaje2;
    uint8_t nivel;
    uint8_t salida, sonido_pastilla;
    uint8_t conta_puntaje, conta_sonido;
    uint16_t ms_retrace, ms_beep;     /* PACMAN.INI: 10 y 1 */
    uint8_t titulo[41];               /* string[40]: [0] = longitud */

    /* Unidad System de TP7 */
    int32_t RandSeed;

    /* MULTITEC */
    uint8_t presionada[128];

    /* FSPRITE3 */
    orig_onscreen_t onscreen[8];
    int16_t os;

    /* pantalla^ (tipo_laberinto) */
    uint8_t pantalla_mem[ORIG_PANT_BYTES];

    /* Entorno (no es estado del juego) */
    const uint8_t *lvl;               /* PACMAN.LVL completo (63327 bytes) */
    const uint8_t *pac_col;           /* PACMAN.COL (768 bytes) o 0        */
    orig_evento_fn evento;
    orig_semilla_fn semilla;
    orig_cfg_t cfg;
    uint8_t direccion_persiste;

    /* ---- Agregados v2 (al final para no mover los campos anteriores) ---- */
    /* PACMAN.PAS, bloque principal y menu */
    uint8_t nivini;                   /* nivel inicial (1, o el de 'test')  */
    int32_t conta_intercambio;        /* longint: inc por iteracion de menu */
    uint8_t W_pantalla;               /* boolean, solo se asigna            */
    /* Estado del menu descompuesto: proxima tecla F a revisar (0 = F1,
       1 = F2, 2 = F3, 3 = ya se revisaron las tres) en la iteracion actual */
    uint8_t menu_paso;
    /* Error de ejecucion de TP7 (0 = ninguno).  Ver ORIG_EV_RUNERROR. */
    uint8_t runerror;
    /* Lecturas/escrituras de pantalla^ fuera de las filas 1..21 que modela
       orig_celda (fila 0, fila >= 22).  En PACMAN.EXE esas direcciones caen
       en memoria de sprites por la aritmetica de 16 bits; no se modela
       porque no es alcanzable (ver orig_core.c, "ARITMETICA DE 16 BITS").
       Si alguna vez es != 0, la paridad con el EXE no esta garantizada. */
    uint16_t fuera_modelo;
    /* (v4) 1 = cada paso de fundido sale como un ORIG_EV_FADE_PASO en vez de
     * 256 ORIG_EV_SETCOL (lo pone la plataforma despues de orig_init). */
    uint8_t fade_compacto;
} orig_estado_t;

/* (v4) Color t (r,g,b de 6 bits) que el paso 'e' (ORIG_EV_FADE_PASO) manda
 * con setcol. */
void orig_fade_color(const orig_evento_t *e, uint8_t t, uint8_t rgb[3]);

extern orig_estado_t G;

/* pantalla^[f, c] con la semantica de memoria del original */
uint8_t orig_celda(int16_t f, int16_t c);
/* Reescribe la fila 21 (heap de TP7 tras pantalla^) segun cfg.seg_sprite.
 * orig_init la llama con el valor por defecto. */
void orig_memoria_vecina(void);

/* Inicializa G a cero (como las globales de TP), ms_retrace=10, ms_beep=1,
 * RandSeed=0, cfg por defecto.  lvl debe apuntar a PACMAN.LVL completo. */
void orig_init(const uint8_t *lvl, const uint8_t *pac_col,
               orig_evento_fn evento, orig_semilla_fn semilla);

/* --- Rutinas traducidas (visibles para pruebas/plataforma) ------------- */
uint16_t orig_random(uint16_t rango);   /* Random(rango) de TP7 */
void orig_randomize(void);
void orig_cargar_nivel(uint8_t nivel);
void orig_dibuja_laberinto(void);
void orig_inicializa_variables2(void);
void orig_sube_nivel2(void);
uint8_t orig_en_foco(tipo_pacman *pac);
uint8_t orig_si_avanza(tipo_pacman pac);
void orig_posXY(tipo_pacman pac, uint8_t *x, uint8_t *y);

/* Frecuencia del paso 'paso' (0-based) de un sonido bloqueante.
 * sonido_fantasma: 505 pasos; me_cagastes: 502 pasos.  Cada paso dura
 * wait_a_little_bit (ms_beep).  Al terminar, NoSound. */
uint16_t orig_bloque_pasos(uint8_t bloque);
uint16_t orig_bloque_frecuencia(uint8_t bloque, uint16_t paso);

/* --- players2 descompuesto en tramos ---------------------------------
 *
 *   orig_players2_inicio(nivel, vidas, vidas2, competitive)
 *       = players2 hasta antes del primer main_loop2 (incluye
 *         orig_nivel_inicio y orig_vida_inicio)
 *   repetir:
 *       fin = orig_main_loop2_iter();       -- un cuerpo del repeat
 *       si fin:
 *          r = orig_players2_tras_main_loop2();
 *          ORIG_P2_SIGUE_VIDA  -> orig_vida_inicio()
 *          ORIG_P2_SIGUE_NIVEL -> orig_nivel_inicio(); orig_vida_inicio()
 *          ORIG_P2_FIN         -> orig_players2_fin() (opcional)
 */
enum { ORIG_P2_SIGUE_VIDA = 0, ORIG_P2_SIGUE_NIVEL = 1, ORIG_P2_FIN = 2 };

void orig_players2_inicio(uint8_t nivel, uint8_t vidas, uint8_t vidas2,
                          uint8_t competitive);
void orig_nivel_inicio(void);   /* cargar_nivel .. fadein */
void orig_vida_inicio(void);    /* wait_ms(700); sound(100); wait_ms(3); nosound */

/* Una iteracion de main_loop2: WaitRetrace y todo el cuerpo del repeat.
 * Devuelve 1 si la condicion del until se cumple. */
uint8_t orig_main_loop2_iter(void);

uint8_t orig_players2_tras_main_loop2(void);
void orig_players2_fin(void);   /* apaga onscreen[0..6] y show x2 */
/* Resto de players2 tras orig_players2_fin: muestra_final si nivel = 101,
 * pantalla de game over si no, y fadein de la presentacion.  Paletas de
 * FIN.COL, GAMEO.COL y DPAC2.COL (768 bytes cada una). */
void orig_players2_cierre(const uint8_t *fin_col, const uint8_t *gameo_col,
                          const uint8_t *presen_col);

/* ======================================================================
 * AGREGADOS v2: programa completo (bloque principal de PACMAN.PAS 834-935),
 * menu con partidas encadenadas y epilogo de players2 (PACMAN.PAS 757-814).
 * Verificado contra el oraculo Pascal con TRACE-SPEC v2 (escenarios 'menu').
 *
 * Paletas: presen_col = DPAC2.COL, gameo_col = GAMEO.COL, fin_col = FIN.COL
 * (768 bytes, 0..63 por componente).  Las imagenes .VGA no pasan por el
 * motor: se piden con ORIG_EV_LOAD_SCREEN.
 *
 * Flujo (la plataforma llama; cada llamada emite sus eventos en orden):
 *
 *   orig_programa_inicio(param, nivini_test, presen_col);
 *   loop por cuadro de menu:
 *     orig_menu_iter_inicio();            -- WaitRetrace; inc(conta_intercambio)
 *     repetir:
 *       r = orig_menu_paso(presen_col);   -- revisa F1, F2, F3 en ese orden
 *       ORIG_MENU_SIGUE  -> siguiente cuadro de menu
 *       ORIG_MENU_SALIR  -> orig_programa_fin(presen_col); fin del programa
 *       ORIG_MENU_JUEGO  -> players2 ya arranco (como orig_players2_inicio
 *                           pero sin tocar competitive en F1, que se hereda);
 *                           jugar como siempre: orig_main_loop2_iter /
 *                           orig_players2_tras_main_loop2 / ... hasta
 *                           ORIG_P2_FIN, y entonces:
 *                             orig_players2_fin();
 *                             if (orig_muestra_final_inicio(fin_col))
 *                                 esperar KeyPressed;
 *                             orig_players2_epilogo(fin_col, gameo_col,
 *                                                   presen_col);
 *                           y volver a orig_menu_paso (misma iteracion de
 *                           menu: sigue con la F siguiente y el until Esc).
 *
 * El estado que players2 no reinicia (c_principal, conta2/3, contam1..4,
 * contador, contam, s, cuanto, conta_morfar, competitive, onscreen[], ...)
 * pasa de una partida a la siguiente igual que en DOS: no llamar a
 * orig_init entre partidas.
 *
 * G.runerror != 0 tras cualquier llamada: el original termino con
 * "Runtime error N" (nivel inicial 0 -> 200 en la primera iteracion por
 * 'c_principal mod velp' con velp = 0; nivel inicial >= 101 -> 100 al leer
 * PACMAN.LVL).  No seguir llamando al motor.
 * ==================================================================== */

/* paramstr(1) del original */
enum { ORIG_PARAM_NINGUNO = 0, ORIG_PARAM_CHEAT = 1, ORIG_PARAM_TEST = 2 };
/* imagenes de load_screen */
enum { ORIG_PANTALLA_SALIDA = 0, ORIG_PANTALLA_GAMEO = 1, ORIG_PANTALLA_FIN = 2 };
/* resultado de orig_menu_paso */
enum { ORIG_MENU_SIGUE = 0, ORIG_MENU_JUEGO = 1, ORIG_MENU_SALIR = 2 };

/* Nombre de archivo exacto (mayusculas) de una pantalla: "SALIDA.VGA",
 * "GAMEO.VGA", "FIN.VGA".  Las paletas son DPAC2.COL, GAMEO.COL, FIN.COL. */
const char *orig_pantalla_nombre(uint8_t id);

/* Bloque principal desde 'salida := false' hasta antes del repeat del menu:
 * cheat_mode (param = CHEAT), nivini (param = TEST: emite el
 * write('Nivel inicial:') y toma nivini_test como lo leido por readln;
 * si no, 1), conta_sonido := 0, sonido_pastilla := false, salida.vga +
 * fadein(presen_col), c_principal := 0, conta_intercambio := 0.
 * Llamar despues de orig_init. */
void orig_programa_inicio(uint8_t param, uint8_t nivini_test,
                          const uint8_t *presen_col);
/* Comienzo de una iteracion del menu: WaitRetrace; inc(conta_intercambio);
 * (for retraso := 1 to pausa: pausa = 0).  Reinicia G.menu_paso. */
void orig_menu_iter_inicio(void);
/* Resto de la iteracion del menu (ver flujo arriba).  Lee G.presionada. */
uint8_t orig_menu_paso(const uint8_t *presen_col);
/* Fin del programa tras el until del menu: Fade_to_black(presen_col);
 * textmode(3); writeln('Ahhh!!! DOS Again!...'). */
void orig_programa_fin(const uint8_t *presen_col);

/* players2 desde el menu con G.vidas, G.vidas2, G.nivel y G.competitive ya
 * asignados (lo que hace orig_menu_paso).  Igual que orig_players2_inicio
 * pero sin escribir esos campos. */
void orig_players2_comienzo(void);

/* Despues de orig_players2_fin: 'if nivel = 101 then muestra_final' hasta
 * el 'repeat until keypressed' (load_screen fin.vga, fadein(fin_col),
 * ORIG_EV_ESPERA_TECLA).  Devuelve 1 si la plataforma debe esperar una
 * tecla (KeyPressed), 0 si nivel <> 101 (no hace nada). */
uint8_t orig_muestra_final_inicio(const uint8_t *fin_col);
/* Resto de players2: fade_to_black2(fin_col) si nivel = 101; si no,
 * setzeros + gameo.vga + fadein + wait_ms(2500) + fade_to_black; despues
 * setzeros + salida.vga + fadein(presen_col); conta_intercambio := 0;
 * W_pantalla := false.  Reemplaza a orig_players2_cierre (que no emite
 * LOAD_SCREEN ni ESPERA_TECLA y se conserva por compatibilidad). */
void orig_players2_epilogo(const uint8_t *fin_col, const uint8_t *gameo_col,
                           const uint8_t *presen_col);

#endif
