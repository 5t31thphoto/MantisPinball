// PINMANTIS PC harness: runs the real engine headless with scripted input,
// writes frames (PPM) and the synthesized audio (WAV) for inspection.
//   build: tools/host/build.sh   run: tools/host/pinhost [outdir] [seconds]
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/engine/app.h"
#include "../../src/engine/plat.h"

static double g_simMs = 0;
static std::string g_assets;

namespace plat {
uint32_t ms() { return (uint32_t)g_simMs; }
static int motorChanges = 0;
void motor(uint8_t level) { (void)level; motorChanges++; }
void *bigAlloc(size_t b) { return calloc(1, b); }
bool loadImage(const char *name, const uint8_t *, uint32_t, uint16_t *dst, int w, int h) {
  std::string p = g_assets + "/" + name + "_deck.rgb565";
  FILE *f = fopen(p.c_str(), "rb");
  if (!f) { fprintf(stderr, "missing %s\n", p.c_str()); return false; }
  size_t n = fread(dst, 2, (size_t)w * h, f);
  fclose(f);
  return n == (size_t)w * h;
}
bool loadBlob(const char *, void *, size_t) { return false; }
void saveBlob(const char *, const void *, size_t) {}
void setVolume(uint8_t) {}
void setScreenFlip(bool) {}
}  // namespace plat

static void writePPM(const char *path, const uint16_t *fb) {
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (int i = 0; i < SCR_W * SCR_H; i++) {
    uint16_t c = fb[i];
    unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63),
                            (unsigned char)((c & 31) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

static void writeWav(const char *path, const std::vector<int16_t> &s, int rate) {
  FILE *f = fopen(path, "wb");
  uint32_t dataLen = (uint32_t)s.size() * 2, riff = 36 + dataLen, fmtLen = 16, byteRate = rate * 2;
  uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
  uint32_t r = rate; fwrite(&r, 4, 1, f); fwrite(&byteRate, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&dataLen, 4, 1, f);
  fwrite(s.data(), 2, s.size(), f);
  fclose(f);
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : "/tmp/pinout";
  double seconds = argc > 2 ? atof(argv[2]) : 20.0;
  int frameEvery = argc > 3 ? atoi(argv[3]) : 3;  // save every Nth rendered frame
  g_assets = std::string(argv[0]);
  g_assets = g_assets.substr(0, g_assets.find_last_of('/')) + "/assets";
  std::string mk = std::string("mkdir -p ") + out;
  if (system(mk.c_str())) {}

  static App app;
  static FrameRenderer fr;
  static FrameSnap snap;
  app.init();
  std::vector<int16_t> audio;
  static uint16_t fb[SCR_W * SCR_H];
  const double dt = 1.0 / 600.0;
  int step = 0, frame = 0, saved = 0;
  int16_t abuf[400];
  double audioAcc = 0;
  // scripted touch state
  RawInput in;
  int autoFlipL = 0, autoFlipR = 0;
  int flips = 0, drains = 0;

  while (g_simMs < seconds * 1000.0) {
    double t = g_simMs / 1000.0;
    in = RawInput();
    // --- script ---
    if (t > 0.6 && t < 0.7) { in.n = 1; in.t[0] = {160, 157, true}; }            // tap BREAK SHOT card
    extern bool g_plungerReady;
    static double readySince = -1, plungeStart = -1;
    if (app.scene == SC_PLAY && g_plungerReady && plungeStart < 0) {
      if (readySince < 0) readySince = t;
      if (t - readySince > 0.8) plungeStart = t;
    }
    if (!g_plungerReady && plungeStart < 0) readySince = -1;
    double tl = plungeStart >= 0 ? t - plungeStart : -1;                              // plunger pull
    if (tl > 0.9) { plungeStart = -1; readySince = -1; }
    if (tl > 0 && tl < 0.9) {
      in.n = 1;
      int y = 110 + (int)(fmin(tl / 0.6, 1.0) * (40 + (step % 7) * 6));
      in.t[0] = {220, (int16_t)y, true};
    }
    // autoplay: flip when the cue ball is over a flipper and coming down
    if (app.scene == SC_PLAY && t > 2.5) {
      Physics &p = app.phys;
      for (int i = 0; i < p.nBalls; i++) {
        Ball &b = p.balls[i];
        if (!b.alive || !b.gravity) continue;
        for (int f = 0; f < 2; f++) {
          Flipper &fl = p.flip[f];
          float tipx = fl.px + cosf(fl.rest) * fl.len;
          float minx = fminf(fl.px, tipx) - 4, maxx = fmaxf(fl.px, tipx) + 4;
          if (b.x > minx && b.x < maxx && b.y > fl.py - 28 && b.y < fl.py + 10 && b.vy > -50) {
            int &cd = f == 0 ? autoFlipL : autoFlipR;
            if (cd <= -240) { cd = 90; flips++; }
          }
        }
      }
      if (autoFlipL > 0) in.t[in.n++] = {40, 170, true};
      if (autoFlipR > 0 && in.n < 2) in.t[in.n++] = {280, 170, true};
      autoFlipL--; autoFlipR--;
    }
    if (step % 2 == 0) app.input(in);
    uint8_t before = app.ball;
    app.step((float)dt);
    if (app.ball != before) drains++;
    g_simMs += dt * 1000.0;
    // audio in lockstep
    audioAcc += dt * 24000.0;
    while (audioAcc >= 240) {
      app.synth.render(abuf, 240);
      audio.insert(audio.end(), abuf, abuf + 240);
      audioAcc -= 240;
    }
    // render at 30 fps
    if (step % 20 == 0) {
      app.snapshot(snap);
      fr.begin(snap, app, 1.0f / 30.0f);
      for (int y0 = 0; y0 < SCR_H; y0 += 40) {
        Surface sf = {fb + y0 * SCR_W, y0, 40};
        fr.strip(sf, snap, app);
      }
      if (frame % frameEvery == 0) {
        char path[512];
        snprintf(path, sizeof(path), "%s/f%05d.ppm", out, saved++);
        writePPM(path, fb);
      }
      frame++;
    }
    if (getenv("TRACE") && step % 300 == 0) {
      Physics &p = app.phys;
      for (int i = 0; i < p.nBalls; i++) if (p.balls[i].alive && p.balls[i].gravity)
        printf("t=%.1f cue (%.1f,%.1f) v(%.0f,%.0f) scene=%d\n", t, p.balls[i].x, p.balls[i].y, p.balls[i].vx, p.balls[i].vy, app.scene);
    }
    step++;
  }
  char wp[512];
  snprintf(wp, sizeof(wp), "%s/audio.wav", out);
  writeWav(wp, audio, 24000);
  printf("frames=%d saved=%d score=%lu ball=%d scene=%d autoflips=%d drains=%d\n", frame, saved,
         (unsigned long)app.score, app.ball, app.scene, flips, drains);
  return 0;
}
