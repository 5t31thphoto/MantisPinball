#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "audio.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// mode tables: {Hz, T60 seconds, gain}
static const float MD_CLACK[][3]   = {{2650, 0.034f, 0.55f}, {4120, 0.024f, 0.42f}, {5900, 0.015f, 0.28f}, {1480, 0.02f, 0.12f}};
static const float MD_CUSHION[][3] = {{148, 0.09f, 0.75f}, {372, 0.055f, 0.40f}, {810, 0.035f, 0.18f}};
static const float MD_WOOD[][3]    = {{560, 0.07f, 0.5f}, {1240, 0.045f, 0.32f}, {2310, 0.028f, 0.18f}};
static const float MD_METAL[][3]   = {{1730, 0.34f, 0.30f}, {2870, 0.26f, 0.22f}, {4430, 0.18f, 0.15f}, {6080, 0.11f, 0.08f}};
static const float MD_RUBBER[][3]  = {{205, 0.04f, 0.6f}, {540, 0.028f, 0.3f}};
static const float MD_COIL[][3]    = {{76, 0.12f, 0.95f}, {162, 0.075f, 0.5f}, {1850, 0.03f, 0.16f}, {2930, 0.02f, 0.1f}};
static const float MD_CLACKPL[][3] = {{1150, 0.032f, 0.32f}, {2480, 0.02f, 0.16f}};
static const float MD_SNAP[][3]    = {{2600, 0.022f, 0.25f}, {3900, 0.015f, 0.12f}};
static const float MD_THUD[][3]    = {{188, 0.08f, 0.65f}, {468, 0.05f, 0.3f}};
static const float MD_DRAIN[][3]   = {{92, 0.16f, 0.85f}, {205, 0.09f, 0.4f}};
static const float MD_SPRING[][3]  = {{820, 0.38f, 0.25f}, {2460, 0.26f, 0.13f}, {3310, 0.2f, 0.07f}};
static const float MD_GATE[][3]    = {{3200, 0.045f, 0.2f}, {4700, 0.03f, 0.1f}};
static const float MD_KNOCK[][3]   = {{58, 0.28f, 1.0f}, {420, 0.32f, 0.35f}, {1270, 0.2f, 0.12f}};
static const float MD_BOX[][3]     = {{55, 0.18f, 0.9f}, {131, 0.1f, 0.4f}, {700, 0.06f, 0.15f}};
static const float MD_BUZZ[][3]    = {{110, 0.7f, 0.5f}, {220, 0.6f, 0.35f}, {330, 0.55f, 0.25f}, {440, 0.5f, 0.18f}, {550, 0.45f, 0.12f}};

// semitone table offset from A4 handled in jingle()
static const uint8_t JG_SHORT[] = {76, 79, 84};
static const uint8_t JG_AWARD[] = {72, 76, 79, 84, 79, 84, 88};
static const uint8_t JG_BIG[] = {60, 64, 67, 72, 76, 79, 84, 0, 84, 88, 91, 96};
static const uint8_t JG_OVER[] = {72, 67, 64, 60, 55, 52, 48};
static const uint8_t JG_START[] = {67, 72, 76, 79, 0, 76, 79, 84};

void Synth::init(int sr) {
  rate = sr;
  memset(v, 0, sizeof(v));
  qHead = qTail = 0;
}

void Synth::post(uint8_t id, float amp, uint8_t param, uint16_t delayMs) {
  uint16_t h = qHead;
  uint16_t nh = (uint16_t)((h + 1) % SYNTH_QUEUE);
  if (nh == qTail) return;  // full: drop
  q[h].id = id; q[h].amp = amp; q[h].param = param; q[h].delayMs = delayMs;
  qHead = nh;
}

Synth::Voice *Synth::alloc() {
  Voice *best = nullptr;
  uint32_t oldest = 0;
  for (int i = 0; i < SYNTH_VOICES; i++) {
    if (!v[i].active) { memset(&v[i], 0, sizeof(Voice)); return &v[i]; }
    if (v[i].age >= oldest) { oldest = v[i].age; best = &v[i]; }
  }
  memset(best, 0, sizeof(Voice));
  return best;
}

void Synth::addModes(Voice &vc, const float (*md)[3], int n, float amp) {
  for (int i = 0; i < n && vc.nm < 5; i++) {
    float det = 1.0f + noise() * 0.025f;
    float f = md[i][0] * det;
    if (f > rate * 0.45f) continue;
    float w = 2.0f * (float)M_PI * f / rate;
    float r = expf(-6.9f / (md[i][1] * rate));
    Mode &m = vc.m[vc.nm];
    m.a1 = 2.0f * r * cosf(w);
    m.a2 = r * r;
    m.y1 = m.y2 = 0;
    vc.excite[vc.nm] = md[i][2] * amp * sinf(w) * 1.0f;
    vc.nm++;
  }
}

void Synth::addNoise(Voice &vc, float amp, float ms, float lpHz, bool highpass) {
  vc.noiseAmp = amp;
  vc.noiseDecay = expf(-1.0f / (ms * 0.001f * rate));
  float x = expf(-2.0f * (float)M_PI * lpHz / rate);
  vc.lpA = x;
  vc.hp = highpass ? 1.0f : 0.0f;
}

void Synth::addTone(Voice &vc, float hz, float amp, float decayS, uint32_t delaySamples) {
  vc.toneAmp = amp;
  vc.toneDecay = expf(-1.0f / (decayS * rate));
  vc.toneInc = hz / rate;
  vc.toneInc2 = hz * 2.0f / rate;
  vc.delay = delaySamples;
}

void Synth::jingle(const uint8_t *notes, int n, int stepMs, float amp) {
  for (int i = 0; i < n; i++) {
    if (!notes[i]) continue;
    float hz = 440.0f * powf(2.0f, (notes[i] - 69) / 12.0f);
    Voice *vc = alloc();
    vc->active = true;
    vc->gain = 1;
    addTone(*vc, hz, amp, 0.22f, (uint32_t)(i * stepMs * rate / 1000));
  }
}

void Synth::start(const SndEvent &e) {
  float a = e.amp;
  if (a <= 0.001f) return;
  uint32_t dly = (uint32_t)e.delayMs * rate / 1000;
  auto mk = [&](const float (*md)[3], int n, float amp, float nAmp, float nMs, float nHz, bool hp, uint32_t extraDelay) {
    Voice *vc = alloc();
    vc->active = true;
    vc->gain = 1;
    vc->delay = dly + extraDelay;
    addModes(*vc, md, n, amp);
    if (nAmp > 0) addNoise(*vc, nAmp * amp, nMs, nHz, hp);
  };
#define N(arr) (int)(sizeof(arr) / sizeof(arr[0]))
  switch (e.id) {
    case S_CLACK: mk(MD_CLACK, N(MD_CLACK), a, 0.35f, 2.2f, 7000, true, 0); break;
    case S_CUSHION: mk(MD_CUSHION, N(MD_CUSHION), a, 0.45f, 7.0f, 900, false, 0); break;
    case S_WOOD: mk(MD_WOOD, N(MD_WOOD), a, 0.3f, 4.0f, 3000, false, 0); break;
    case S_METAL: mk(MD_METAL, N(MD_METAL), a * 0.8f, 0.25f, 2.5f, 6000, true, 0); break;
    case S_RUBBER: mk(MD_RUBBER, N(MD_RUBBER), a, 0.4f, 5.0f, 1500, false, 0); break;
    case S_SLING:
      mk(MD_COIL, N(MD_COIL), 0.8f * a, 0.5f, 11.0f, 700, false, 0);
      mk(MD_RUBBER, N(MD_RUBBER), a, 0.3f, 4.0f, 1500, false, 0);
      mk(MD_SNAP, N(MD_SNAP), a, 0.2f, 2.0f, 6000, true, 0);
      break;
    case S_FLIP_UP:
      mk(MD_COIL, N(MD_COIL), a, 0.55f, 12.0f, 650, false, 0);
      mk(MD_CLACKPL, N(MD_CLACKPL), a, 0.2f, 2.0f, 5000, true, 30);
      break;
    case S_FLIP_DN:
      mk(MD_COIL, N(MD_COIL), 0.38f * a, 0.25f, 8.0f, 500, false, 0);
      mk(MD_CLACKPL, N(MD_CLACKPL), 0.5f * a, 0.1f, 2.0f, 4000, true, 0);
      break;
    case S_FLIP_HIT: mk(MD_RUBBER, N(MD_RUBBER), a, 0.35f, 4.0f, 2000, false, 0); break;
    case S_POCKET:
      mk(MD_THUD, N(MD_THUD), a, 0.5f, 9.0f, 1100, false, 0);
      mk(MD_CLACK, N(MD_CLACK), 0.32f * a, 0.15f, 2.0f, 6000, true, rate * 38 / 1000);
      mk(MD_CLACK, N(MD_CLACK), 0.18f * a, 0.1f, 2.0f, 6000, true, rate * 74 / 1000);
      {  // the ball rolling away down the gully
        Voice *vc = alloc();
        vc->active = true; vc->gain = 1; vc->delay = dly + rate * 95 / 1000;
        addNoise(*vc, 0.55f * a, 340.0f, 260.0f, false);
      }
      break;
    case S_DRAIN:
      mk(MD_DRAIN, N(MD_DRAIN), a, 0.6f, 14.0f, 500, false, 0);
      {
        Voice *vc = alloc();
        vc->active = true; vc->gain = 1; vc->delay = dly + rate * 60 / 1000;
        addNoise(*vc, 0.6f * a, 520.0f, 200.0f, false);
      }
      break;
    case S_PLUNGER_PULL: mk(MD_SPRING, N(MD_SPRING), 0.25f * a, 0.0f, 1, 1000, false, 0); break;
    case S_LAUNCH:
      mk(MD_SPRING, N(MD_SPRING), a, 0.2f, 3.0f, 4000, true, 0);
      mk(MD_THUD, N(MD_THUD), 0.6f * a, 0.4f, 6.0f, 900, false, 0);
      break;
    case S_GATE: mk(MD_GATE, N(MD_GATE), a, 0.1f, 1.5f, 6000, true, 0); break;
    case S_KNOCKER: mk(MD_KNOCK, N(MD_KNOCK), a, 0.6f, 15.0f, 800, false, 0); break;
    case S_NUDGE: mk(MD_BOX, N(MD_BOX), a, 0.6f, 20.0f, 400, false, 0); break;
    case S_TILT: mk(MD_BUZZ, N(MD_BUZZ), a * 0.5f, 0.0f, 1, 100, false, 0); break;
    case S_UI_MOVE: { Voice *vc = alloc(); vc->active = true; vc->gain = 1; vc->delay = dly; addTone(*vc, 1320, 0.18f * a, 0.04f, dly); } break;
    case S_UI_OK: jingle(JG_SHORT, N(JG_SHORT), 45, 0.22f * a); break;
    case S_JINGLE_SHORT: jingle(JG_SHORT, N(JG_SHORT), 70, 0.26f * a); break;
    case S_JINGLE_AWARD: jingle(JG_AWARD, N(JG_AWARD), 75, 0.26f * a); break;
    case S_JINGLE_BIG: jingle(JG_BIG, N(JG_BIG), 85, 0.28f * a); break;
    case S_JINGLE_OVER: jingle(JG_OVER, N(JG_OVER), 150, 0.26f * a); break;
    case S_JINGLE_START: jingle(JG_START, N(JG_START), 95, 0.26f * a); break;
    default: break;
  }
#undef N
}

void Synth::render(int16_t *out, int n) {
  while (qTail != qHead) {
    SndEvent e = q[qTail];
    qTail = (uint16_t)((qTail + 1) % SYNTH_QUEUE);
    start(e);
  }
  // rolling targets
  float cue = rollCue, oth = rollOther;
  float tAmp = cue > 30 ? powf(fminf(cue / 1600.0f, 1.3f), 1.25f) * (rollSurf ? 0.16f : 0.085f) : 0;
  float tAmp2 = oth > 20 ? powf(fminf(oth / 1600.0f, 1.3f), 1.2f) * 0.05f : 0;
  float fc = (rollSurf ? 260.0f : 150.0f) + cue * (rollSurf ? 0.35f : 0.12f);
  float f = 2.0f * sinf((float)M_PI * fminf(fc, 3000.0f) / rate);
  float qd = rollSurf ? 0.9f : 1.3f;
  float ra = rollAmp, ra2 = rollAmp2;
  float dA = (tAmp - ra) / n, dA2 = (tAmp2 - ra2) / n;

  for (int i = 0; i < n; i++) {
    float s = 0;
    for (int k = 0; k < SYNTH_VOICES; k++) {
      Voice &vc = v[k];
      if (!vc.active) continue;
      if (vc.delay) { vc.delay--; continue; }
      float vs = 0;
      if (vc.age == 0) {
        for (int m = 0; m < vc.nm; m++) vc.m[m].y1 = vc.excite[m];
      }
      for (int m = 0; m < vc.nm; m++) {
        Mode &md = vc.m[m];
        float y = md.a1 * md.y1 - md.a2 * md.y2;
        md.y2 = md.y1; md.y1 = y;
        vs += y;
      }
      if (vc.noiseAmp > 0.0005f) {
        float x = noise() * vc.noiseAmp;
        vc.noiseAmp *= vc.noiseDecay;
        vc.lpZ = x + (vc.lpZ - x) * vc.lpA;
        float o = vc.lpZ;
        if (vc.hp > 0) { o = x - vc.lpZ; }
        vs += o;
      }
      if (vc.toneAmp > 0.0005f) {
        vc.tonePh += vc.toneInc;
        if (vc.tonePh >= 1) vc.tonePh -= 1;
        float ph = vc.tonePh * 2.0f * (float)M_PI;
        float env = vc.age < 120 ? vc.age / 120.0f : 1.0f;
        vs += (sinf(ph) * 0.8f + sinf(ph * 2.0f) * 0.22f + sinf(ph * 3.0f) * 0.08f) * vc.toneAmp * env;
        vc.toneAmp *= vc.toneDecay;
      }
      vs *= vc.gain;
      s += vs;
      vc.age++;
      if ((vc.age & 255) == 0) {
        float e = fabsf(vc.toneAmp) + vc.noiseAmp;
        for (int m = 0; m < vc.nm; m++) e += fabsf(vc.m[m].y1) + fabsf(vc.m[m].y2);
        if (e < 0.0008f) vc.active = false;
      }
    }
    // rolling: band-passed noise (state-variable filter) + low rumble
    ra += dA; ra2 += dA2;
    float x = noise();
    bpLow += f * bpBand;
    float high = x - bpLow - qd * bpBand;
    bpBand += f * high;
    rumble += (x - rumble) * 0.02f;
    s += bpBand * ra * 1.6f + rumble * ra * 2.2f + bpBand * ra2;

    // DC block + soft clip
    float y = s - dcZ;
    dcZ += y * 0.0015f;
    y *= master * 2.0f;
    y = y / (1.0f + fabsf(y));          // smooth saturation, never hard-clips
    if (muted) y = 0;
    int vi = (int)(y * 32000.0f);
    out[i] = (int16_t)(vi > 32767 ? 32767 : (vi < -32768 ? -32768 : vi));
  }
  rollAmp = tAmp; rollAmp2 = tAmp2;
}
