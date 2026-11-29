#pragma once
// PINMANTIS renderer. The screen is drawn in horizontal strips (Surface);
// every primitive clips to the strip, so the device can DMA one strip while
// the next is being drawn.
#include <stdint.h>
#include "mathx.h"
#include "camera.h"
#include "font_types.h"

#define SCR_W 320
#define SCR_H 240
#define DMD_H 32
#define DMD_COLS 160
#define DMD_ROWS 16

extern const FontData &F_SMALL;
extern const FontData &F_UI;
extern const FontData &F_TITLE;
extern const FontData &F_BIG;

struct Surface {
  uint16_t *px;   // SCR_W * h pixels, native RGB565
  int y0, h;
};

// ---------- colour ----------
static inline void unpack565(uint16_t c, int &r, int &g, int &b) {
  r = (c >> 11) & 31; g = (c >> 5) & 63; b = c & 31;
}
static inline uint16_t pack565(int r, int g, int b) {
  return (uint16_t)((r << 11) | (g << 5) | b);
}
static inline uint16_t rgbf(float r, float g, float b) {  // 0..1 floats
  int ri = (int)(r * 31.0f + 0.5f), gi = (int)(g * 63.0f + 0.5f), bi = (int)(b * 31.0f + 0.5f);
  return pack565(clampi(ri, 0, 31), clampi(gi, 0, 63), clampi(bi, 0, 31));
}
uint16_t blend565(uint16_t dst, uint16_t src, int a256);
uint16_t add565(uint16_t dst, int r5, int g6, int b5);
uint16_t mul565(uint16_t c, int m256);

// ---------- 2D primitives ----------
namespace gfx {
void fill(Surface &s, int x, int y, int w, int h, uint16_t c);
void fillA(Surface &s, int x, int y, int w, int h, uint16_t c, int a256);
void dim(Surface &s, int x, int y, int w, int h, int m256);
void vgrad(Surface &s, int x, int y, int w, int h, uint16_t top, uint16_t bot);
void roundRect(Surface &s, int x, int y, int w, int h, int r, uint16_t c, int a256 = 256);
void roundRectLine(Surface &s, int x, int y, int w, int h, int r, uint16_t c, int a256 = 256);
void circle(Surface &s, float cx, float cy, float r, uint16_t c, int a256 = 256);
void glow(Surface &s, float cx, float cy, float rx, float ry, float r, float g, float b);
void blit(Surface &s, int x, int y, int w, int h, const uint16_t *src, int stride);
int textWidth(const FontData &f, const char *t);
void text(Surface &s, const FontData &f, int x, int y, const char *t, uint16_t c, int align = 0, int a256 = 256);
}

// ---------- 3D scene ----------
struct SceneLight { V3 pos; float r, g, b, power; };
struct SceneLook {
  SceneLight lights[3];
  int nLights = 0;
  float ambient = 0.18f;
  float floorR = 0.05f, floorG = 0.3f, floorB = 0.2f;   // reflected deck colour
  float skyR = 0.9f, skyG = 0.8f, skyB = 0.7f;          // reflected lamp/sky colour
  // cabinet side walls
  float wallH = 34.0f;
  float wallR = 0.22f, wallG = 0.08f, wallB = 0.05f;
  float neonR = 0.1f, neonG = 0.95f, neonB = 0.85f;
  float roomR = 0.03f, roomG = 0.02f, roomB = 0.05f;
  // flippers
  uint16_t flipBody = 0xFFFF, flipRubber = 0x2104, flipEdge = 0xFFFF;
};

enum BallStyle : uint8_t { BS_CHROME = 0, BS_CUE, BS_POOL };

struct BallDraw {
  float x, y, z, r;
  float rot[9];
  uint8_t style, num;
  uint8_t fade;      // 255 = normal, 0 = invisible (falling into a pocket)
  uint8_t shrink;    // 255 = full size
  bool shadow;
};

struct FlipperDraw { float px, py, len, r0, r1, ang; };

class DeckRenderer {
 public:
  const uint16_t *deck = nullptr;
  int W = 240, H = 480;
  void prepare(const SceneLook &look);
  void render(Surface &s, const CameraRig &cam) const;
 private:
  uint16_t outside(const CameraRig &cam, V3 d) const;
  uint16_t wallLut[64];
  uint16_t roomTop, roomBot;
  float wallH = 34;
};

void drawBallShadow(Surface &s, const CameraRig &cam, const BallDraw &b, const SceneLook &look);
void drawBall(Surface &s, const CameraRig &cam, const BallDraw &b, const SceneLook &look);
void drawFlipper(Surface &s, const CameraRig &cam, const FlipperDraw &f, const SceneLook &look);
void drawLampGlow(Surface &s, const CameraRig &cam, float x, float y, float r,
                  float cr, float cg, float cb, float intensity);
void drawRingGlow(Surface &s, const CameraRig &cam, float x, float y, float r,
                  float cr, float cg, float cb, float intensity);

// ---------- DMD ----------
struct Dmd {
  uint8_t dot[DMD_ROWS][DMD_COLS];
  void clear() { for (int y = 0; y < DMD_ROWS; y++) for (int x = 0; x < DMD_COLS; x++) dot[y][x] = 0; }
  int textW(const char *s, int scale) const;
  void text(int x, int y, const char *s, uint8_t inten, int scale);
  void center(int y, const char *s, uint8_t inten, int scale) { text((DMD_COLS - textW(s, scale)) / 2, y, s, inten, scale); }
  void rect(int x, int y, int w, int h, uint8_t inten);
};
void drawDmd(Surface &s, const Dmd &d, float r, float g, float b);
