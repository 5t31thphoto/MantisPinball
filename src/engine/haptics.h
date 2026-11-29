#pragma once
// Haptics for the Core2's coin vibration motor (an ERM on the power chip's
// LDO: level = voltage, slow spin-up, no active braking). To make short
// impacts readable we overdrive at full voltage for a few ms (gets the mass
// spinning fast), drop to a hold level sized to the impact, then cut.
// Pulses merge: a new hit only takes over if it is stronger than what's left.
#include <stdint.h>

class Haptics {
 public:
  float strength = 1.0f;   // user setting 0..1
  // s: 0..1 impact strength; lengthScale stretches the hold (coils feel longer)
  void impact(float s, float lengthScale = 1.0f);
  // returns motor level to apply now (0..255)
  uint8_t update(uint32_t nowMs);
  void stop() { kickEnd = holdEnd = 0; }
 private:
  uint32_t kickEnd = 0, holdEnd = 0;
  uint8_t holdLevel = 0;
  float remaining(uint32_t now) const;
  uint32_t now_ = 0;
};
