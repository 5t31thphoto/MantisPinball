#include "haptics.h"

float Haptics::remaining(uint32_t now) const {
  if (now >= holdEnd) return 0;
  return (float)holdLevel / 255.0f;
}

void Haptics::impact(float s, float lengthScale) {
  s *= strength;
  if (s < 0.06f) return;
  if (s > 1) s = 1;
  if (s < remaining(now_) * 0.85f) return;
  uint32_t kick = (uint32_t)(5 + 11 * s);                  // overdrive ms
  uint32_t hold = (uint32_t)((8 + 34 * s) * lengthScale);  // body of the hit
  kickEnd = now_ + kick;
  holdEnd = kickEnd + hold;
  holdLevel = (uint8_t)(110 + 120 * s);
}

uint8_t Haptics::update(uint32_t nowMs) {
  now_ = nowMs;
  if (nowMs < kickEnd) return 255;
  if (nowMs < holdEnd) return holdLevel;
  return 0;
}
