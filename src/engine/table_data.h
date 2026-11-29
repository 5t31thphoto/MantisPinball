#pragma once
// Plain data emitted by the offline table tools (tools/tables/*.py).
#include <stdint.h>
#ifndef PROGMEM
#define PROGMEM
#endif

struct ColliderDef { float ax, ay, bx, by, rad; uint8_t mat, flags; };
struct PocketDef { float x, y, r; };
struct FlipperDef { float px, py, len, r0, r1, restDeg, upDeg; };
struct LampDef { float x, y, r; uint8_t cr, cg, cb; };
