/* GPL-2.0-or-later.  VGA modo 13h de Double Pacman sobre planos OCS.
 *
 * Reproduce lo que hacia el original sobre la VGA:
 *   - FSPRITE3 (ACT = VGA, MID, BACK; Show con sus tres pasos y sus reglas de
 *     recorte, verificadas en el desensamblado de PACMAN.EXE),
 *   - borra_punto/borra_punto_GROSO sobre BACK^, fondo, borra_pantallas,
 *   - write con TextAttr 79 por BIOS (glifo 8x8 opaco, fondo 0),
 *   - load_screen de SALIDA/GAMEO/FIN,
 *   - el DAC de 256 colores de 6 bits (setcol), pasado a OCS como
 *     (v*15+31)/63 por canal.
 *
 * Todo se dibuja en la VGA "logica"; vga_flush (llamada en el borrado
 * vertical) la copia a la pantalla visible y reconstruye el copper. */
#ifndef DP_VGA_H
#define DP_VGA_H
#include <stdint.h>

#define DP_ROW 200u               /* bytes por fila de pixeles (5 x 40) */
#define DP_SCREEN 40000u
#define DP_LINE0 72u              /* primera linea de video (DIWSTRT 0x48) */

enum { DP_MODE_GAME = 0, DP_MODE_SALIDA, DP_MODE_GAMEO, DP_MODE_FIN, DP_MODE_EGG };

extern uint8_t vga_dac[256][3];   /* DAC, 6 bits por componente */
extern uint16_t vga_dac12[256];   /* el mismo en RGB12 de OCS */
extern uint8_t vga_mode;

void vga_init(void);
void vga_show(void);              /* FSPRITE3.Show con G.onscreen / G.os */
void vga_fondo(void);
void vga_borra_pantallas(void);
void vga_borra_punto(uint8_t x, uint8_t y, uint8_t groso);
void vga_text(int16_t col, int16_t row, const char *s);
void vga_load_screen(uint8_t id);
/* Cartel de FSPRITE3 sin registrar en 80x25 (hires); vga_flush lo hace
 * parpadear como la VGA en modo texto. */
void vga_egg(void);
/* Devuelve +1 si algun componente subio, -1 si bajo, 0 si no cambio. */
int vga_setcol(uint8_t i, uint8_t r, uint8_t g, uint8_t b);
/* Los 256 setcol de un paso de fundido (ORIG_EV_FADE_PASO) de una vez.
 * Devuelve bit 0 si algun color subio y bit 1 si alguno bajo (lo que
 * devolverian los vga_setcol uno a uno). */
uint8_t vga_fade_step(const uint8_t *dac, uint16_t k, uint8_t in);
/* Pasa a vga_dac / vga_dac12 un fundido pendiente (antes de leerlos). */
void vga_dac_sync(void);
/* Copiar lo modificado a la pantalla visible y actualizar el copper.  Solo
 * en el borrado vertical (fuera de las lineas 72..271). */
void vga_flush(void);
uint8_t vga_pending(void);              /* hay cambios sin pasar a pantalla */
void vga_commit_dark(void);
void vga_flush_safe(void);              /* copia lo que no esta bajo el haz */
void vga_tty(int16_t *col, int16_t *row, const char *s);   /* teletipo del BIOS */             /* en negro: pasa ya lo pendiente */
/* Para la pantalla inicial y el banco de pruebas */
uint8_t *vga_buffer(unsigned which);   /* 0 VGA, 1 MID, 2 BACK, 3 visible */
const uint16_t *vga_copper(void);
uint32_t vga_band_slots(void);         /* slots de fruta activos (pruebas) */
#endif
