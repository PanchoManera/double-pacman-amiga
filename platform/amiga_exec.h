#ifndef DP_AMIGA_EXEC_H
#define DP_AMIGA_EXEC_H
/* ExecBase lives at address4 on every classic Amiga; express it as hardware
 * assembly so C null-pointer/array-bounds optimizations do not apply. */
static inline void *dp_exec_base(void) {
  void *base;
  __asm__ volatile("move.l 4.w,%0" : "=a"(base));
  return base;
}
#endif
