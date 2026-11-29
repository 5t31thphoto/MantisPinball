#pragma once
#include <stdint.h>
#ifndef PROGMEM
#define PROGMEM
#endif

struct GlyphInfo { uint32_t off; uint8_t w, h; int8_t xo, yo; uint8_t adv; };
struct FontData {
  const uint8_t *bits;
  const GlyphInfo *g;
  uint8_t first, last, lineH, ascent;
};
