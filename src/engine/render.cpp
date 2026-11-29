#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "render.h"
#include <string.h>
#include "../gen/fonts.h"

const FontData &F_SMALL = FONT_SMALL;
const FontData &F_UI = FONT_UI;
const FontData &F_TITLE = FONT_TITLE;
const FontData &F_BIG = FONT_BIG;

// ============================================================
//  colour helpers
// ============================================================
uint16_t blend565(uint16_t d, uint16_t s, int a) {
  if (a >= 256) return s;
  if (a <= 0) return d;
  int dr, dg, db, sr, sg, sb;
  unpack565(d, dr, dg, db);
  unpack565(s, sr, sg, sb);
  return pack565(dr + (((sr - dr) * a) >> 8), dg + (((sg - dg) * a) >> 8), db + (((sb - db) * a) >> 8));
}
uint16_t add565(uint16_t d, int r5, int g6, int b5) {
  int r, g, b;
  unpack565(d, r, g, b);
  r += r5; g += g6; b += b5;
  return pack565(r > 31 ? 31 : r, g > 63 ? 63 : g, b > 31 ? 31 : b);
}
uint16_t mul565(uint16_t c, int m) {
  int r, g, b;
  unpack565(c, r, g, b);
  return pack565((r * m) >> 8, (g * m) >> 8, (b * m) >> 8);
}

static inline bool rowRange(const Surface &s, int y, int h, int &ya, int &yb) {
  ya = y < s.y0 ? s.y0 : y;
  yb = (y + h) > (s.y0 + s.h) ? (s.y0 + s.h) : (y + h);
  return ya < yb;
}

// ============================================================
//  2D primitives
// ============================================================
namespace gfx {

void fill(Surface &s, int x, int y, int w, int h, uint16_t c) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) p[xx] = c;
  }
}

void fillA(Surface &s, int x, int y, int w, int h, uint16_t c, int a) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) p[xx] = blend565(p[xx], c, a);
  }
}

void dim(Surface &s, int x, int y, int w, int h, int m) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) p[xx] = mul565(p[xx], m);
  }
}

void vgrad(Surface &s, int x, int y, int w, int h, uint16_t top, uint16_t bot) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t c = blend565(top, bot, (yy - y) * 256 / (h > 1 ? h - 1 : 1));
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) p[xx] = c;
  }
}

static int rrCoverage(int x, int y, int w, int h, int r, float px, float py) {
  // signed-distance coverage of a rounded rectangle at pixel centre
  float cx = clampf(px, x + r, x + w - r), cy = clampf(py, y + r, y + h - r);
  float dx = px - cx, dy = py - cy;
  float d = sqrtf(dx * dx + dy * dy) - r;
  return (int)(clampf(0.5f - d, 0, 1) * 256);
}

void roundRect(Surface &s, int x, int y, int w, int h, int r, uint16_t c, int a) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    bool edgeRow = (yy < y + r) || (yy >= y + h - r);
    for (int xx = xa; xx < xb; xx++) {
      int cov = 256;
      if (edgeRow && (xx < x + r || xx >= x + w - r)) cov = rrCoverage(x, y, w, h, r, xx + 0.5f, yy + 0.5f);
      if (cov) p[xx] = blend565(p[xx], c, (cov * a) >> 8);
    }
  }
}

void roundRectLine(Surface &s, int x, int y, int w, int h, int r, uint16_t c, int a) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) {
      int o = rrCoverage(x, y, w, h, r, xx + 0.5f, yy + 0.5f);
      int in = rrCoverage(x + 1, y + 1, w - 2, h - 2, r > 1 ? r - 1 : 1, xx + 0.5f, yy + 0.5f);
      int cov = o - in;
      if (cov > 0) p[xx] = blend565(p[xx], c, (cov * a) >> 8);
    }
  }
}

void circle(Surface &s, float cx, float cy, float r, uint16_t c, int a) {
  int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
  int ya, yb;
  if (!rowRange(s, y0, y1 - y0, ya, yb)) return;
  int xa = clampi((int)floorf(cx - r - 1), 0, SCR_W), xb = clampi((int)ceilf(cx + r + 1), 0, SCR_W);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) {
      float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy;
      float d = sqrtf(dx * dx + dy * dy);
      int cov = (int)(clampf(r - d + 0.5f, 0, 1) * a);
      if (cov) p[xx] = blend565(p[xx], c, cov);
    }
  }
}

void glow(Surface &s, float cx, float cy, float rx, float ry, float r, float g, float b) {
  int y0 = (int)floorf(cy - ry), y1 = (int)ceilf(cy + ry);
  int ya, yb;
  if (!rowRange(s, y0, y1 - y0, ya, yb)) return;
  int xa = clampi((int)floorf(cx - rx), 0, SCR_W), xb = clampi((int)ceilf(cx + rx), 0, SCR_W);
  float irx = 1.0f / rx, iry = 1.0f / ry;
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    float dy = (yy + 0.5f - cy) * iry;
    for (int xx = xa; xx < xb; xx++) {
      float dx = (xx + 0.5f - cx) * irx;
      float q = 1.0f - (dx * dx + dy * dy);
      if (q <= 0) continue;
      q *= q;
      p[xx] = add565(p[xx], (int)(r * q * 31), (int)(g * q * 63), (int)(b * q * 31));
    }
  }
}

void blit(Surface &s, int x, int y, int w, int h, const uint16_t *src, int stride) {
  int ya, yb;
  if (!rowRange(s, y, h, ya, yb)) return;
  int xa = x < 0 ? 0 : x, xb = (x + w) > SCR_W ? SCR_W : (x + w);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    const uint16_t *q = src + (yy - y) * stride;
    for (int xx = xa; xx < xb; xx++) p[xx] = q[xx - x];
  }
}

int textWidth(const FontData &f, const char *t) {
  int w = 0;
  for (; *t; t++) {
    uint8_t c = (uint8_t)*t;
    if (c < f.first || c > f.last) c = '?';
    GlyphInfo g;
    memcpy(&g, &f.g[c - f.first], sizeof(g));
    w += g.adv;
  }
  return w;
}

void text(Surface &s, const FontData &f, int x, int y, const char *t, uint16_t col, int align, int a) {
  if (align == 1) x -= textWidth(f, t) / 2;
  else if (align == 2) x -= textWidth(f, t);
  if (y + f.lineH < s.y0 || y >= s.y0 + s.h) return;
  for (; *t; t++) {
    uint8_t c = (uint8_t)*t;
    if (c < f.first || c > f.last) c = '?';
    GlyphInfo g;
    memcpy(&g, &f.g[c - f.first], sizeof(g));
    int gx = x + g.xo, gy = y + g.yo;
    for (int r = 0; r < g.h; r++) {
      int yy = gy + r;
      if (yy < s.y0 || yy >= s.y0 + s.h) continue;
      uint16_t *p = s.px + (yy - s.y0) * SCR_W;
      for (int k = 0; k < g.w; k++) {
        int xx = gx + k;
        if (xx < 0 || xx >= SCR_W) continue;
        uint32_t idx = g.off * 2 + r * g.w + k;
        uint8_t byte = f.bits[idx >> 1];
        int v = (idx & 1) ? (byte & 15) : (byte >> 4);
        if (v) p[xx] = blend565(p[xx], col, (v * 17 * a) >> 8);
      }
    }
    x += g.adv;
  }
}

}  // namespace gfx

// ============================================================
//  deck + cabinet
// ============================================================
void DeckRenderer::prepare(const SceneLook &L) {
  wallH = L.wallH;
  for (int i = 0; i < 64; i++) {
    float z = (i + 0.5f) / 64.0f;  // 0 at deck, 1 at the top rail
    float shade = 0.35f + 0.65f * powf(z, 0.7f);
    float r = L.wallR * shade, g = L.wallG * shade, b = L.wallB * shade;
    // subtle vertical veneer banding
    float band = 0.92f + 0.08f * sinf(z * 40.0f);
    r *= band; g *= band; b *= band;
    if (z > 0.86f) { r = 0.72f + 0.28f * (z - 0.86f) / 0.14f; g = r; b = r * 1.04f; }       // chrome lockdown rail
    else if (z > 0.80f) { r = L.neonR; g = L.neonG; b = L.neonB; }                           // neon strip
    else if (z > 0.70f) { float k = (z - 0.70f) / 0.10f; k *= k;                              // neon spill
      r += L.neonR * 0.6f * k; g += L.neonG * 0.6f * k; b += L.neonB * 0.6f * k; }
    wallLut[i] = rgbf(r, g, b);
  }
  roomTop = rgbf(L.roomR * 0.6f, L.roomG * 0.6f, L.roomB * 0.6f);
  roomBot = rgbf(L.roomR * 2.2f, L.roomG * 2.2f, L.roomB * 2.2f);
}

uint16_t DeckRenderer::outside(const CameraRig &cam, V3 d) const {
  const V3 &C = cam.C;
  float best = 1e9f;
  uint16_t col = 0;
  // side walls
  if (d.x < -1e-5f || d.x > 1e-5f) {
    float t = ((d.x < 0 ? 0.0f : (float)W) - C.x) / d.x;
    if (t > 0) {
      float z = C.z + t * d.z, y = C.y + t * d.y;
      if (z >= 0 && z <= wallH && y > -wallH && y < H + 40) {
        best = t;
        int zi = clampi((int)(z / wallH * 63.0f), 0, 63);
        col = wallLut[zi];
        if (y < 0 || y > H) col = mul565(col, 150);
      }
    }
  }
  // back wall (y = 0)
  if (d.y < -1e-5f) {
    float t = -C.y / d.y;
    if (t > 0 && t < best) {
      float z = C.z + t * d.z, x = C.x + t * d.x;
      if (z >= 0 && z <= wallH * 2.2f && x >= 0 && x <= W) {
        best = t;
        int zi = clampi((int)(z / (wallH * 2.2f) * 63.0f), 0, 63);
        col = mul565(wallLut[zi], 170);
      }
    }
  }
  if (best < 1e8f) return col;
  // room beyond the cabinet
  float k = clampf(0.5f + d.z * 1.5f, 0, 1);
  return blend565(roomBot, roomTop, (int)(k * 256));
}

void DeckRenderer::render(Surface &s, const CameraRig &cam) const {
  if (!deck) { gfx::fill(s, 0, cam.vpTop, SCR_W, cam.vpBot - cam.vpTop, rgb565(10, 70, 48)); return; }
  int ya = s.y0 > cam.vpTop ? s.y0 : cam.vpTop;
  int yb = (s.y0 + s.h) < cam.vpBot ? (s.y0 + s.h) : cam.vpBot;
  const V3 C = cam.C;
  const V3 step = cam.right * (1.0f / cam.f);
  for (int y = ya; y < yb; y++) {
    uint16_t *row = s.px + (y - s.y0) * SCR_W;
    V3 d0 = cam.rayDir(0.5f, y + 0.5f);
    for (int x0 = 0; x0 < SCR_W; x0 += 16) {
      V3 da = d0 + step * (float)x0;
      V3 db = d0 + step * (float)(x0 + 16);
      if (da.z < -1e-4f && db.z < -1e-4f) {
        float ta = -C.z / da.z, tb = -C.z / db.z;
        float wxa = C.x + ta * da.x, wya = C.y + ta * da.y;
        float wxb = C.x + tb * db.x, wyb = C.y + tb * db.y;
        int32_t fx = (int32_t)(wxa * 65536.0f), fy = (int32_t)(wya * 65536.0f);
        int32_t sx = (int32_t)((wxb - wxa) * 4096.0f), sy = (int32_t)((wyb - wya) * 4096.0f);  // /16
        for (int x = x0; x < x0 + 16; x++) {
          int ix = fx >> 16, iy = fy >> 16;
          if ((unsigned)ix < (unsigned)W && (unsigned)iy < (unsigned)H) row[x] = deck[iy * W + ix];
          else row[x] = outside(cam, d0 + step * (float)x);
          fx += sx; fy += sy;
        }
      } else {
        for (int x = x0; x < x0 + 16; x++) row[x] = outside(cam, d0 + step * (float)x);
      }
    }
  }
}

// ============================================================
//  balls
// ============================================================
static const uint8_t DIGIT3x5[10][5] = {
  {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
  {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};

static const float POOL_COL[8][3] = {
  {0.95f, 0.75f, 0.05f},  // 1 yellow
  {0.05f, 0.18f, 0.75f},  // 2 blue
  {0.85f, 0.06f, 0.05f},  // 3 red
  {0.36f, 0.10f, 0.55f},  // 4 purple
  {0.98f, 0.40f, 0.04f},  // 5 orange
  {0.03f, 0.48f, 0.18f},  // 6 green
  {0.50f, 0.06f, 0.07f},  // 7 maroon
  {0.04f, 0.04f, 0.05f},  // 8 black
};

static bool glyphHit(int num, float a, float b) {
  // a,b in [-1,1] over the number disc
  int digits = num >= 10 ? 2 : 1;
  float gw = digits == 1 ? 0.55f : 1.15f;  // total glyph width in disc units
  float gx = (a + gw * 0.5f) / gw;          // 0..1
  float gy = (b + 0.45f) / 0.9f;
  if (gx < 0 || gx >= 1 || gy < 0 || gy >= 1) return false;
  int cols = digits == 1 ? 3 : 7;
  int cx = (int)(gx * cols), cy = (int)(gy * 5);
  int d = num;
  if (digits == 2) {
    if (cx == 3) return false;
    d = cx < 3 ? num / 10 : num % 10;
    if (cx > 3) cx -= 4;
  }
  return (DIGIT3x5[d][cy] >> (2 - cx)) & 1;
}

static void ballAlbedo(const BallDraw &b, float lx, float ly, float lz, float &r, float &g, float &bl, float &gloss) {
  gloss = 1.0f;
  if (b.style == BS_CUE) {
    r = 0.93f; g = 0.92f; bl = 0.86f;
    float ax = fabsf(lx), ay = fabsf(ly), az = fabsf(lz);
    float m = ax > ay ? (ax > az ? ax : az) : (ay > az ? ay : az);
    if (m > 0.955f) { r = 0.8f; g = 0.05f; bl = 0.06f; }
    return;
  }
  if (b.style == BS_POOL) {
    int n = b.num;
    int ci = (n >= 9 ? n - 8 : n) - 1;
    if (ci < 0) ci = 0;
    if (ci > 7) ci = 7;
    const float *c = POOL_COL[ci];
    bool white = false;
    if (n >= 9 && fabsf(lz) > 0.52f) white = true;
    float ax = fabsf(lx);
    if (ax > 0.80f) {
      white = true;
      float a = ly / 0.6f, bb = lz / 0.6f;
      if (lx < 0) a = -a;
      if (glyphHit(n, a, bb)) { r = 0.05f; g = 0.05f; bl = 0.06f; return; }
    }
    if (white) { r = 0.92f; g = 0.90f; bl = 0.84f; }
    else { r = c[0]; g = c[1]; bl = c[2]; }
    return;
  }
  // chrome handled by caller
  r = g = bl = 0.8f;
  gloss = 2.0f;
}

void drawBallShadow(Surface &s, const CameraRig &cam, const BallDraw &b, const SceneLook &L) {
  if (!b.shadow || b.fade < 40) return;
  // key light = nearest light in xy
  int li = 0;
  float bestD = 1e9f;
  for (int i = 0; i < L.nLights; i++) {
    float dd = sqr(L.lights[i].pos.x - b.x) + sqr(L.lights[i].pos.y - b.y);
    if (dd < bestD) { bestD = dd; li = i; }
  }
  V3 lp = L.nLights ? L.lights[li].pos : v3(b.x, b.y - 60, 200);
  float k = b.z / fmaxf(lp.z - b.z, 10.0f);
  float shx = b.x + (b.x - lp.x) * k, shy = b.y + (b.y - lp.y) * k;
  float sx, sy, sc, sx2, sy2, sc2;
  if (!cam.project(v3(shx, shy, 0), sx, sy, sc)) return;
  if (!cam.project(v3(shx, shy + 10, 0), sx2, sy2, sc2)) return;
  float fore = clampf((sy2 - sy) / (10 * sc), 0.3f, 1.0f);
  float rx = b.r * 1.25f * sc, ry = rx * fore;
  int strength = (int)(150 * b.fade / 255);
  int y0 = (int)floorf(sy - ry), y1 = (int)ceilf(sy + ry);
  int ya = y0 < s.y0 ? s.y0 : y0, yb = y1 > s.y0 + s.h ? s.y0 + s.h : y1;
  if (ya < cam.vpTop) ya = cam.vpTop;
  int xa = clampi((int)floorf(sx - rx), 0, SCR_W), xb = clampi((int)ceilf(sx + rx), 0, SCR_W);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    float dy = (yy + 0.5f - sy) / ry;
    for (int xx = xa; xx < xb; xx++) {
      float dx = (xx + 0.5f - sx) / rx;
      float q = 1 - (dx * dx + dy * dy);
      if (q <= 0) continue;
      int m = 256 - (int)(strength * q * (2 - q));
      p[xx] = mul565(p[xx], m);
    }
  }
}

void drawBall(Surface &s, const CameraRig &cam, const BallDraw &b, const SceneLook &L) {
  if (b.fade == 0) return;
  float sx, sy, sc;
  if (!cam.project(v3(b.x, b.y, b.z), sx, sy, sc)) return;
  float sr = b.r * sc * (b.shrink / 255.0f);
  if (sr < 0.6f) return;
  int y0 = (int)floorf(sy - sr - 1), y1 = (int)ceilf(sy + sr + 1);
  int ya = y0 < s.y0 ? s.y0 : y0, yb = y1 > s.y0 + s.h ? s.y0 + s.h : y1;
  if (ya < cam.vpTop) ya = cam.vpTop;
  if (ya >= yb) return;
  int xa = clampi((int)floorf(sx - sr - 1), 0, SCR_W), xb = clampi((int)ceilf(sx + sr + 1), 0, SCR_W);

  V3 P = v3(b.x, b.y, b.z);
  V3 Vd = norm(cam.C - P);
  V3 toCam = cam.fwd * -1.0f;
  // lights
  V3 Ld[3];
  float Li[3], Lr[3], Lg[3], Lb[3];
  int nl = L.nLights;
  for (int i = 0; i < nl; i++) {
    V3 dv = L.lights[i].pos - P;
    float dist = sqrtf(dot(dv, dv));
    Ld[i] = dv * (1.0f / dist);
    Li[i] = L.lights[i].power / (1.0f + sqr(dist / 240.0f));
    Lr[i] = L.lights[i].r; Lg[i] = L.lights[i].g; Lb[i] = L.lights[i].b;
  }
  float fade = b.fade / 255.0f;
  const float *R = b.rot;
  float isr = 1.0f / sr;
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    float v = (yy + 0.5f - sy) * isr;
    for (int xx = xa; xx < xb; xx++) {
      float u = (xx + 0.5f - sx) * isr;
      float d2 = u * u + v * v;
      if (d2 >= 1.0f + 2.0f * isr) continue;
      float dist = sqrtf(d2) * sr;
      float cov = clampf(sr - dist + 0.5f, 0, 1);
      if (cov <= 0) continue;
      float nz = d2 < 1 ? sqrtf(1 - d2) : 0;
      V3 n = cam.right * u + cam.up * (-v) + toCam * nz;
      float cr, cg, cb;
      float ndv = clampf(dot(n, Vd), 0, 1);
      float fres = 1 - ndv;
      fres = fres * fres * fres;
      if (b.style == BS_CHROME) {
        // mirror ball: reflect the room/deck
        V3 rf = n * (2 * dot(n, Vd)) - Vd;
        float sky = clampf(rf.z, 0, 1);
        float k = sky * sky;
        cr = lerpf(L.floorR * 1.6f, L.skyR, k) * 0.9f + 0.08f;
        cg = lerpf(L.floorG * 1.6f, L.skyG, k) * 0.9f + 0.08f;
        cb = lerpf(L.floorB * 1.6f, L.skyB, k) * 0.9f + 0.09f;
        for (int i = 0; i < nl; i++) {
          float h = clampf(dot(rf, Ld[i]), 0, 1);
          float h2 = h * h, h4 = h2 * h2, h8 = h4 * h4, h16 = h8 * h8, h32 = h16 * h16;
          float sp = h32 * h16 * 3.0f * Li[i];
          cr += sp * Lr[i]; cg += sp * Lg[i]; cb += sp * Lb[i];
        }
      } else {
        float lx = R[0] * n.x + R[3] * n.y + R[6] * n.z;
        float ly = R[1] * n.x + R[4] * n.y + R[7] * n.z;
        float lz = R[2] * n.x + R[5] * n.y + R[8] * n.z;
        float ar, ag, ab, gloss;
        ballAlbedo(b, lx, ly, lz, ar, ag, ab, gloss);
        float dr = L.ambient, dg = L.ambient, db = L.ambient;
        // bounce light from the deck below
        float down = clampf(-n.z, 0, 1) * 0.5f + 0.15f;
        dr += L.floorR * down; dg += L.floorG * down; db += L.floorB * down;
        float spr = 0, spg = 0, spb = 0;
        for (int i = 0; i < nl; i++) {
          float ndl = dot(n, Ld[i]);
          if (ndl > 0) {
            dr += ndl * Li[i] * Lr[i]; dg += ndl * Li[i] * Lg[i]; db += ndl * Li[i] * Lb[i];
            V3 hv = norm(Ld[i] + Vd);
            float h = clampf(dot(n, hv), 0, 1);
            float h2 = h * h, h4 = h2 * h2, h8 = h4 * h4, h16 = h8 * h8, h32 = h16 * h16;
            float sp = h32 * h16 * 1.6f * Li[i];
            spr += sp * Lr[i]; spg += sp * Lg[i]; spb += sp * Lb[i];
          }
        }
        cr = ar * dr + spr + fres * L.skyR * 0.25f;
        cg = ag * dg + spg + fres * L.skyG * 0.25f;
        cb = ab * db + spb + fres * L.skyB * 0.25f;
      }
      // soft tone map so highlights roll off instead of clipping flat
      cr = cr / (1 + cr * 0.35f) * 1.2f * fade;
      cg = cg / (1 + cg * 0.35f) * 1.2f * fade;
      cb = cb / (1 + cb * 0.35f) * 1.2f * fade;
      uint16_t c = rgbf(clampf(cr, 0, 1), clampf(cg, 0, 1), clampf(cb, 0, 1));
      int a = (int)(cov * 256);
      if (b.fade < 255) a = (int)(a * (0.35f + 0.65f * fade));
      p[xx] = blend565(p[xx], c, a);
    }
  }
}

// ============================================================
//  flippers: tapered 3D capsules (plastic top, rubber side band)
// ============================================================
struct Cap2 { float ax, ay, bx, by, ra, rb, dx, dy, il2; };
static inline void capSet(Cap2 &c, float ax, float ay, float bx, float by, float ra, float rb) {
  c.ax = ax; c.ay = ay; c.bx = bx; c.by = by; c.ra = ra; c.rb = rb;
  c.dx = bx - ax; c.dy = by - ay;
  float l2 = c.dx * c.dx + c.dy * c.dy;
  c.il2 = l2 > 1e-6f ? 1.0f / l2 : 0;
}
static inline float capDist(const Cap2 &c, float px, float py, float &t) {
  t = clampf(((px - c.ax) * c.dx + (py - c.ay) * c.dy) * c.il2, 0, 1);
  float qx = c.ax + c.dx * t - px, qy = c.ay + c.dy * t - py;
  return sqrtf(qx * qx + qy * qy) - (c.ra + (c.rb - c.ra) * t);
}

void drawFlipper(Surface &s, const CameraRig &cam, const FlipperDraw &f, const SceneLook &L) {
  const float H = 7.0f;
  float ca = cosf(f.ang), sa = sinf(f.ang);
  float tx = f.px + ca * f.len, ty = f.py + sa * f.len;
  float a0x, a0y, s0, b0x, b0y, s1, a1x, a1y, s2, b1x, b1y, s3, shx, shy, s4, shx2, shy2, s5;
  if (!cam.project(v3(f.px, f.py, H), a1x, a1y, s0)) return;
  if (!cam.project(v3(tx, ty, H), b1x, b1y, s1)) return;
  if (!cam.project(v3(f.px, f.py, 0.6f), a0x, a0y, s2)) return;
  if (!cam.project(v3(tx, ty, 0.6f), b0x, b0y, s3)) return;
  if (!cam.project(v3(f.px + 1.5f, f.py + 2.5f, 0), shx, shy, s4)) return;
  if (!cam.project(v3(tx + 1.5f, ty + 2.5f, 0), shx2, shy2, s5)) return;
  Cap2 top, bot, mid, sh;
  capSet(top, a1x, a1y, b1x, b1y, f.r0 * s0, f.r1 * s1);
  capSet(bot, a0x, a0y, b0x, b0y, f.r0 * s2, f.r1 * s3);
  capSet(mid, (a0x + a1x) * 0.5f, (a0y + a1y) * 0.5f, (b0x + b1x) * 0.5f, (b0y + b1y) * 0.5f,
         f.r0 * (s0 + s2) * 0.5f, f.r1 * (s1 + s3) * 0.5f);
  capSet(sh, shx, shy, shx2, shy2, f.r0 * s4 * 1.1f, f.r1 * s5 * 1.1f);
  float minx = fminf(fminf(a0x, b0x), fminf(a1x, b1x)) - f.r0 * s2 - 4;
  float maxx = fmaxf(fmaxf(a0x, b0x), fmaxf(a1x, b1x)) + f.r0 * s2 + 4;
  float miny = fminf(fminf(a0y, b0y), fminf(a1y, b1y)) - f.r0 * s2 - 4;
  float maxy = fmaxf(fmaxf(a0y, b0y), fmaxf(a1y, b1y)) + f.r0 * s2 + 5;
  int ya = clampi((int)floorf(miny), s.y0, s.y0 + s.h), yb = clampi((int)ceilf(maxy), s.y0, s.y0 + s.h);
  if (ya < cam.vpTop) ya = cam.vpTop;
  int xa = clampi((int)floorf(minx), 0, SCR_W), xb = clampi((int)ceilf(maxx), 0, SCR_W);
  int br, bg, bb, rr, rg, rb2;
  unpack565(L.flipBody, br, bg, bb);
  unpack565(L.flipRubber, rr, rg, rb2);
  // light direction across the flipper top (screen space): highlight on the far edge
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    for (int xx = xa; xx < xb; xx++) {
      float px = xx + 0.5f, py = yy + 0.5f, t;
      // soft shadow on the deck
      float ds = capDist(sh, px, py, t);
      if (ds < 2.5f) {
        float k = clampf((2.5f - ds) / 3.5f, 0, 1);
        p[xx] = mul565(p[xx], 256 - (int)(110 * k));
      }
      float dt = capDist(top, px, py, t);
      if (dt < 0.5f) {
        // plastic top face with bevel lighting
        float tt;
        float edge = clampf(-dt / (top.ra + (top.rb - top.ra) * t + 0.01f), 0, 1);  // 0 at rim, 1 at spine
        (void)tt;
        // which side of the spine: far side (smaller y) is lit
        float side = ((px - top.ax) * -top.dy + (py - top.ay) * top.dx) * sqrtf(top.il2);
        float ly = (side > 0) == (top.dx > 0) ? 1.0f : 0.0f;
        float shade = 0.80f + 0.20f * edge;
        if (edge < 0.30f) shade += (ly > 0.5f ? 0.28f : -0.25f) * (1 - edge / 0.30f);
        int r = clampi((int)(br * shade), 0, 31), g = clampi((int)(bg * shade), 0, 63), b = clampi((int)(bb * shade), 0, 31);
        // specular streak along the spine
        if (edge > 0.55f && edge < 0.8f) { r = clampi(r + 4, 0, 31); g = clampi(g + 8, 0, 63); b = clampi(b + 4, 0, 31); }
        uint16_t c = pack565(r, g, b);
        float cov = clampf(0.5f - dt, 0, 1);
        p[xx] = blend565(p[xx], c, (int)(cov * 256));
        continue;
      }
      float dm = fminf(capDist(mid, px, py, t), capDist(bot, px, py, t));
      if (dm < 0.5f) {
        // rubber band on the side, darker toward the deck
        float k = clampf((py - top.ay) / 6.0f, 0, 1);
        float shade = 1.0f - 0.35f * k;
        uint16_t c = pack565((int)(rr * shade), (int)(rg * shade), (int)(rb2 * shade));
        float cov = clampf(0.5f - dm, 0, 1);
        p[xx] = blend565(p[xx], c, (int)(cov * 256));
      }
    }
  }
  // pivot bolt
  gfx::circle(s, a1x, a1y, fmaxf(1.4f, 1.9f * s0), rgb565(230, 230, 236));
  gfx::circle(s, a1x - 0.3f, a1y - 0.4f, fmaxf(0.7f, 0.8f * s0), rgb565(120, 120, 128));
}

// ============================================================
//  lamps
// ============================================================
void drawLampGlow(Surface &s, const CameraRig &cam, float x, float y, float r,
                  float cr, float cg, float cb, float in) {
  if (in <= 0.01f) return;
  float sx, sy, sc, sx2, sy2, sc2;
  if (!cam.project(v3(x, y, 0.4f), sx, sy, sc)) return;
  if (!cam.project(v3(x, y + 4, 0.4f), sx2, sy2, sc2)) return;
  float fore = clampf((sy2 - sy) / (4 * sc), 0.3f, 1.0f);
  float rc = r * sc;
  // lit insert: saturated core with a hot centre
  gfx::glow(s, sx, sy, rc * 1.05f, rc * 1.05f * fore, cr * in * 1.4f, cg * in * 1.4f, cb * in * 1.4f);
  gfx::glow(s, sx, sy - rc * 0.15f, rc * 0.55f, rc * 0.55f * fore, 0.5f * in, 0.5f * in, 0.45f * in);
  // halo spilling onto the playfield
  gfx::glow(s, sx, sy, rc * 3.4f, rc * 3.4f * fore, cr * in * 0.38f, cg * in * 0.38f, cb * in * 0.38f);
}

void drawRingGlow(Surface &s, const CameraRig &cam, float x, float y, float r,
                  float cr, float cg, float cb, float in) {
  if (in <= 0.01f) return;
  float sx, sy, sc, sx2, sy2, sc2;
  if (!cam.project(v3(x, y, 0), sx, sy, sc)) return;
  if (!cam.project(v3(x, y + 4, 0), sx2, sy2, sc2)) return;
  float fore = clampf((sy2 - sy) / (4 * sc), 0.3f, 1.0f);
  float R = r * sc, W = 3.5f * sc;
  int y0 = (int)floorf(sy - (R + W) * fore), y1 = (int)ceilf(sy + (R + W) * fore);
  int ya = y0 < s.y0 ? s.y0 : y0, yb = y1 > s.y0 + s.h ? s.y0 + s.h : y1;
  if (ya < cam.vpTop) ya = cam.vpTop;
  int xa = clampi((int)floorf(sx - R - W), 0, SCR_W), xb = clampi((int)ceilf(sx + R + W), 0, SCR_W);
  for (int yy = ya; yy < yb; yy++) {
    uint16_t *p = s.px + (yy - s.y0) * SCR_W;
    float dy = (yy + 0.5f - sy) / fore;
    for (int xx = xa; xx < xb; xx++) {
      float dx = xx + 0.5f - sx;
      float d = sqrtf(dx * dx + dy * dy);
      float q = 1 - fabsf(d - R) / W;
      if (q <= 0) continue;
      q *= q * in;
      p[xx] = add565(p[xx], (int)(cr * q * 31), (int)(cg * q * 63), (int)(cb * q * 31));
    }
  }
}

// ============================================================
//  DMD
// ============================================================
static const uint8_t *dmdGlyph(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 32);
  if (c < 32 || c > 90) c = '?';
  return DMD_FONT[c - 32];
}

int Dmd::textW(const char *s, int scale) const {
  int w = 0;
  for (; *s; s++) {
    if (*s == ',' || *s == '.') w += 3 * scale;
    else w += 6 * scale;
  }
  return w > 0 ? w - scale : 0;
}

void Dmd::text(int x, int y, const char *s, uint8_t inten, int scale) {
  for (; *s; s++) {
    const uint8_t *g = dmdGlyph(*s);
    bool narrow = (*s == ',' || *s == '.');
    int xoff = narrow ? -2 : 0;
    for (int r = 0; r < 7; r++)
      for (int c = 0; c < 5; c++) {
        if (!((g[r] >> (4 - c)) & 1)) continue;
        for (int sy = 0; sy < scale; sy++)
          for (int sx = 0; sx < scale; sx++) {
            int X = x + (c + xoff) * scale + sx, Y = y + r * scale + sy;
            if ((unsigned)X < DMD_COLS && (unsigned)Y < DMD_ROWS) dot[Y][X] = inten;
          }
      }
    x += (narrow ? 3 : 6) * scale;
  }
}

void Dmd::rect(int x, int y, int w, int h, uint8_t inten) {
  for (int yy = y; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++)
      if ((unsigned)xx < DMD_COLS && (unsigned)yy < DMD_ROWS) dot[yy][xx] = inten;
}

void drawDmd(Surface &s, const Dmd &d, float r, float g, float b) {
  if (s.y0 >= DMD_H) return;
  uint16_t lut[16][3];
  for (int i = 0; i < 16; i++) {
    float k = i == 0 ? 0.075f : (0.18f + 0.82f * i / 15.0f);
    lut[i][0] = rgbf(r * k, g * k, b * k);
    lut[i][1] = rgbf(r * k * 0.45f, g * k * 0.45f, b * k * 0.45f);
    lut[i][2] = rgbf(r * k * 0.12f + 0.01f, g * k * 0.12f + 0.01f, b * k * 0.12f + 0.012f);
  }
  int yb = s.y0 + s.h < DMD_H ? s.y0 + s.h : DMD_H;
  for (int y = s.y0; y < yb; y++) {
    uint16_t *p = s.px + (y - s.y0) * SCR_W;
    int row = y >> 1, sub = y & 1;
    for (int x = 0; x < SCR_W; x++) {
      int v = d.dot[row][x >> 1];
      int k = (x & 1) + sub;  // 0 = dot centre, 1 = edge, 2 = gap corner
      p[x] = lut[v][k];
    }
  }
  // glass bezel line
  if (DMD_H - 1 >= s.y0 && DMD_H - 1 < s.y0 + s.h) {
    uint16_t *p = s.px + (DMD_H - 1 - s.y0) * SCR_W;
    for (int x = 0; x < SCR_W; x++) p[x] = rgb565(40, 36, 44);
  }
}
