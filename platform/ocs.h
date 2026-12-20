/* GPL-2.0-or-later.  Servicios de AmigaOS para Double Pacman (ocs.c).
 * En el banco de pruebas (DP_HOST) los implementa tests/host/host_hw.c. */
#ifndef DP_OCS_H
#define DP_OCS_H
#include <stdint.h>

/* Argumentos del CLI (guardados por start.S: a0 = cadena, d0 = largo) */
extern const char *dp_arg_ptr;
extern uint32_t dp_arg_len;

int dp_os_init(void);                 /* abre dos.library; 0 si falla      */
void dp_os_exit(void);
/* Toma la pantalla, el blitter y las interrupciones (Forbid/Disable). */
int dp_os_open(void);
void dp_os_close(void);
void dp_os_write(const char *s, uint16_t n);     /* Output() del CLI    */
int16_t dp_os_read(char *buf, uint16_t max);     /* Input(); -1 = EOF   */
/* Hora del dia en 1/50 s: battclock.resource si existe, si no DateStamp
 * (la hora del sistema; sin SetClock, el tiempo desde el arranque). */
uint32_t dp_os_daytime(void);
uint32_t dp_os_free_chip(void);
void dp_os_delay(uint32_t ticks);    /* dos Delay (1/50 s)              */
/* Lineas PAL (64 us) desde clock_init: con eso dp_os_close adelanta la
 * hora del sistema, que no corre con las interrupciones apagadas. */
uint32_t dp_lines_elapsed(void);
#endif
