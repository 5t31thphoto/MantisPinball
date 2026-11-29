#pragma once
// PINMANTIS physical sound synthesis.
// Impacts are modal: an exciter (click + filtered noise burst) rings a small
// bank of damped resonators tuned to the material (phenolic pool balls,
// felt-over-rubber cushions, lacquered wood, steel wire, solenoid plungers).
// Rolling is continuous filtered noise driven by ball speed and surface.
#include <stdint.h>

enum SndId : uint8_t {
  S_CLACK = 0, S_CUSHION, S_WOOD, S_METAL, S_RUBBER, S_SLING,
  S_FLIP_UP, S_FLIP_DN, S_FLIP_HIT, S_POCKET, S_DRAIN, S_PLUNGER_PULL, S_LAUNCH,
  S_GATE, S_KNOCKER, S_NUDGE, S_TILT, S_UI_MOVE, S_UI_OK,
  S_JINGLE_SHORT, S_JINGLE_AWARD, S_JINGLE_BIG, S_JINGLE_OVER, S_JINGLE_START,
  S_COUNT
};

struct SndEvent { uint8_t id; uint8_t param; uint16_t delayMs; float amp; };

#define SYNTH_VOICES 20
#define SYNTH_QUEUE 64

class Synth {
 public:
  void init(int sampleRate);
  // thread-safe for one producer (physics/game thread) and one consumer (audio)
  void post(uint8_t id, float amp, uint8_t param = 0, uint16_t delayMs = 0);
  // continuous rolling: speed px/s, surface 0 = felt, 1 = wood/metal lane
  void setRoll(float cueSpeed, float otherSpeed, uint8_t surface) {
    rollCue = cueSpeed; rollOther = otherSpeed; rollSurf = surface;
  }
  void render(int16_t *out, int n);
  float master = 0.85f;
  volatile bool muted = false;

 private:
  struct Mode { float a1, a2, y1, y2; };
  struct Voice {
    bool active;
    uint32_t delay;      // samples before start
    uint32_t age;
    Mode m[5];
    uint8_t nm;
    float excite[5];     // impulse per mode (applied at start)
    float noiseAmp, noiseDecay, lpA, lpZ, hp, hpZ;
    float toneAmp, toneDecay, tonePh, toneInc, toneInc2;  // musical voice
    float gain;
  };
  void start(const SndEvent &e);
  Voice *alloc();
  void addModes(Voice &v, const float (*md)[3], int n, float amp);
  void addNoise(Voice &v, float amp, float ms, float lpHz, bool highpass);
  void addTone(Voice &v, float hz, float amp, float decayS, uint32_t delaySamples);
  void jingle(const uint8_t *notes, int n, int stepMs, float amp);

  int rate = 24000;
  Voice v[SYNTH_VOICES];
  SndEvent q[SYNTH_QUEUE];
  volatile uint16_t qHead = 0, qTail = 0;
  uint32_t rng = 0x1234567;
  float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int32_t)rng * (1.0f / 2147483648.0f); }
  // rolling state
  volatile float rollCue = 0, rollOther = 0;
  volatile uint8_t rollSurf = 0;
  float rollAmp = 0, rollAmp2 = 0, bpLow = 0, bpBand = 0, rumble = 0;
  float dcZ = 0;
};
