#ifndef DP_INPUT_H
#define DP_INPUT_H
#include <stdint.h>
enum { DP_UP = 1, DP_DOWN = 2, DP_LEFT = 4, DP_RIGHT = 8, DP_FIRE = 16 };
/* Pure decoder is independently testable without reading custom hardware. */
static inline uint8_t dp_decode_joy(uint16_t joy, uint8_t cia,
                                    unsigned player) {
  uint8_t v = 0;
  unsigned x = (joy >> 1) & 1, y = (joy >> 9) & 1;
  if (x)
    v |= DP_RIGHT;
  if (y)
    v |= DP_LEFT;
  if (((joy >> 8) & 1) ^ y)
    v |= DP_UP;
  if ((joy & 1) ^ x)
    v |= DP_DOWN;
  if (!(cia & (1u << (6 + player))))
    v |= DP_FIRE;
  return v;
}
uint8_t dp_platform_joystick(unsigned player);
#endif
