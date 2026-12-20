/* GPL-2.0. Small ROM-DOS startup launcher: no Workbench utility required. */
#include "amiga_exec.h"
#include <stdint.h>
static void *dos;
static uint32_t call_dos(unsigned offset, uint32_t arg) {
  register void *a6 __asm__("a6") = dos;
  register uint32_t d1 __asm__("d1") = arg;
  register uint32_t d0 __asm__("d0");
  if (offset == 150) {
    __asm__ volatile("jsr -150(%%a6)"
                     : "=d"(d0)
                     : "a"(a6), "d"(d1)
                     : "d2", "d3", "a0", "a1", "cc", "memory");
  } else {
    __asm__ volatile("jsr -156(%%a6)"
                     : "=d"(d0)
                     : "a"(a6), "d"(d1)
                     : "d2", "d3", "a0", "a1", "cc", "memory");
  }
  return d0;
}
int dp_amiga_main(void) {
  register void *a6 __asm__("a6") = dp_exec_base();
  register const char *a1 __asm__("a1") = "dos.library";
  register uint32_t d0 __asm__("d0") = 0;
  uint32_t segment;
  int result = 20;
  __asm__ volatile("jsr -552(%%a6)"
                   : "+d"(d0)
                   : "a"(a6), "a"(a1)
                   : "d1", "a0", "cc", "memory");
  dos = (void *)d0;
  if (!dos)
    return 20;
  segment = call_dos(150, (uint32_t)"DoublePacman");
  if (segment) {
    /* Como lo llama el CLI: a0 = linea de argumentos (vacia), d0 = largo */
    register uint32_t r0 __asm__("d0") = 1;
    register const char *ra0 __asm__("a0") = "\n";
    register uint32_t entry __asm__("a1") = (segment << 2) + 4;
    /* start.S del juego guarda d2-d7/a2-a6 */
    __asm__ volatile("jsr (%%a1)"
                     : "+d"(r0), "+a"(ra0), "+a"(entry)
                     :
                     : "d1", "cc", "memory");
    result = (int)r0;
    call_dos(156, segment);
  }
  /* A failed LoadSeg still owns a reference to dos.library. */
  {
    register void *e6 __asm__("a6") = dp_exec_base();
    register void *e1 __asm__("a1") = dos;
    __asm__ volatile("jsr -414(%%a6)" ::"a"(e6), "a"(e1)
                     : "d0", "d1", "a0", "cc", "memory");
  }
  return result;
}
