#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "physics.h"
#include <stdlib.h>
#include <string.h>

static const float DEG = (float)M_PI / 180.0f;

void Physics::reset(int w, int h) {
  worldW = w; worldH = h;
  nColl = 0; nBalls = 0; nFlip = 0; nEvents = 0;
  nudgeVX = nudgeVY = 0;
  // default material table
  mats[M_CUSHION] = {0.78f, 0.10f, 0};
  mats[M_RAIL]    = {0.42f, 0.12f, 0};
  mats[M_METAL]   = {0.38f, 0.06f, 0};
  mats[M_RUBBER]  = {0.72f, 0.18f, 0};
  mats[M_SLING]   = {0.62f, 0.12f, 330.0f};
  mats[M_GATE]    = {0.15f, 0.05f, 0};
  mats[M_POST]    = {0.74f, 0.18f, 0};
  memset(stamp, 0, sizeof(stamp));
  stampId = 1;
}

int Physics::addCollider(const ColliderDef &d) {
  if (nColl >= PHYS_MAX_COLL) return -1;
  Collider &c = coll[nColl];
  c.ax = d.ax; c.ay = d.ay; c.bx = d.bx; c.by = d.by; c.rad = d.rad;
  c.dx = d.bx - d.ax; c.dy = d.by - d.ay;
  float l2 = c.dx * c.dx + c.dy * c.dy;
  c.invL2 = l2 > 1e-6f ? 1.0f / l2 : 0.0f;
  float l = sqrtf(l2);
  if (l > 1e-6f) { c.nx = c.dy / l; c.ny = -c.dx / l; } else { c.nx = 0; c.ny = -1; }
  c.mat = d.mat; c.flags = d.flags; c.flash = 0;
  return nColl++;
}

void Physics::loadColliders(const ColliderDef *defs, int n) {
  for (int i = 0; i < n; i++) {
    ColliderDef d;
    memcpy(&d, &defs[i], sizeof(d));
    addCollider(d);
  }
}

void Physics::buildGrid() {
  gw = (worldW + PHYS_CELL - 1) / PHYS_CELL + 1;
  gh = (worldH + PHYS_CELL - 1) / PHYS_CELL + 1;
  int cells = gw * gh;
  free(cellStart); free(cellItems);
  cellStart = (uint16_t *)calloc(cells + 1, sizeof(uint16_t));
  // count
  uint16_t *cnt = (uint16_t *)calloc(cells, sizeof(uint16_t));
  const float pad = 9.0f;  // max ball radius margin
  for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) {
      int acc = 0;
      for (int i = 0; i < cells; i++) { cellStart[i] = (uint16_t)acc; acc += cnt[i]; cnt[i] = 0; }
      cellStart[cells] = (uint16_t)acc;
      cellItemsCap = acc;
      cellItems = (uint16_t *)malloc((acc > 0 ? acc : 1) * sizeof(uint16_t));
    }
    for (int ci = 0; ci < nColl; ci++) {
      Collider &c = coll[ci];
      float x0 = fminf(c.ax, c.bx) - c.rad - pad, x1 = fmaxf(c.ax, c.bx) + c.rad + pad;
      float y0 = fminf(c.ay, c.by) - c.rad - pad, y1 = fmaxf(c.ay, c.by) + c.rad + pad;
      int cx0 = clampi((int)floorf(x0 / PHYS_CELL), 0, gw - 1), cx1 = clampi((int)floorf(x1 / PHYS_CELL), 0, gw - 1);
      int cy0 = clampi((int)floorf(y0 / PHYS_CELL), 0, gh - 1), cy1 = clampi((int)floorf(y1 / PHYS_CELL), 0, gh - 1);
      for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) {
          // precise reject: cell center distance to segment
          float ccx = (cx + 0.5f) * PHYS_CELL, ccy = (cy + 0.5f) * PHYS_CELL;
          float t = ((ccx - c.ax) * c.dx + (ccy - c.ay) * c.dy) * c.invL2;
          t = clampf(t, 0, 1);
          float qx = c.ax + c.dx * t - ccx, qy = c.ay + c.dy * t - ccy;
          float lim = c.rad + pad + PHYS_CELL * 0.7072f;
          if (qx * qx + qy * qy > lim * lim) continue;
          int cell = cy * gw + cx;
          if (pass == 0) cnt[cell]++;
          else cellItems[cellStart[cell] + cnt[cell]++] = (uint16_t)ci;
        }
    }
  }
  free(cnt);
}

int Physics::addFlipper(const FlipperDef &d) {
  if (nFlip >= 4) return -1;
  Flipper &f = flip[nFlip];
  f.px = d.px; f.py = d.py; f.len = d.len; f.r0 = d.r0; f.r1 = d.r1;
  f.rest = d.restDeg * DEG; f.up = d.upDeg * DEG;
  f.ang = f.rest; f.omega = 0; f.pressed = false;
  return nFlip++;
}

int Physics::addBall(float x, float y, float r, bool grav) {
  int idx = -1;
  for (int i = 0; i < nBalls; i++) if (!balls[i].alive) { idx = i; break; }
  if (idx < 0) {
    if (nBalls >= PHYS_MAX_BALLS) return -1;
    idx = nBalls++;
  }
  Ball &b = balls[idx];
  memset(&b, 0, sizeof(b));
  b.x = x; b.y = y; b.z = r; b.r = r;
  b.alive = true; b.gravity = grav; b.mass = 1.0f;
  b.rot[0] = b.rot[4] = b.rot[8] = 1.0f;
  return idx;
}

void Physics::emit(uint8_t type, uint8_t mat, int a, int b, int idx, float imp, float x, float y, bool fa) {
  if (nEvents >= PHYS_MAX_EVENTS) return;
  PhysEvent &e = events[nEvents++];
  e.type = type; e.mat = mat; e.a = (int8_t)a; e.b = (int8_t)b; e.idx = (int16_t)idx;
  e.impulse = imp; e.x = x; e.y = y; e.flipperActive = fa;
}

// ---------------- flipper kinematics ----------------
static void flipperUpdate(Flipper &f, float dt) {
  const float ACC_UP = 9500.0f, MAX_UP = 44.0f;
  const float ACC_DN = 3800.0f, MAX_DN = 24.0f;
  float dir = (f.up > f.rest) ? 1.0f : -1.0f;  // sign of motion toward "up"
  if (f.pressed) {
    if ((f.ang - f.up) * dir < 0) {
      f.omega += dir * ACC_UP * dt;
      if (f.omega * dir > MAX_UP) f.omega = dir * MAX_UP;
      f.ang += f.omega * dt;
      if ((f.ang - f.up) * dir >= 0) { f.ang = f.up; f.omega = 0; }
    } else { f.ang = f.up; f.omega = 0; }
  } else {
    if ((f.ang - f.rest) * dir > 0) {
      f.omega -= dir * ACC_DN * dt;
      if (-f.omega * dir > MAX_DN) f.omega = -dir * MAX_DN;
      f.ang += f.omega * dt;
      if ((f.ang - f.rest) * dir <= 0) { f.ang = f.rest; f.omega = 0; }
    } else { f.ang = f.rest; f.omega = 0; }
  }
}

void Physics::step(float dt) {
  nEvents = 0;
  float maxv = 0;
  for (int i = 0; i < nBalls; i++) {
    Ball &b = balls[i];
    if (!b.alive || b.sleeping) continue;
    float v2 = b.vx * b.vx + b.vy * b.vy;
    if (v2 > maxv) maxv = v2;
  }
  maxv = sqrtf(maxv);
  int sub = 1 + (int)(maxv * dt / 2.4f);
  if (sub > 4) sub = 4;
  float h = dt / sub;
  for (int s = 0; s < sub; s++) stepOnce(h);
  for (int i = 0; i < nColl; i++) if (coll[i].flash) coll[i].flash--;
}

void Physics::stepOnce(float dt) {
  for (int i = 0; i < nFlip; i++) flipperUpdate(flip[i], dt);

  for (int i = 0; i < nBalls; i++) {
    Ball &b = balls[i];
    if (!b.alive) continue;
    if (nudgeVX != 0 || nudgeVY != 0) {
      b.vx += nudgeVX; b.vy += nudgeVY; b.sleeping = false;
    }
    if (b.sleeping) continue;
    if (b.gravity) b.vy += gravity * dt;
    float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
    float dec = (b.gravity ? rollDecel : rollDecelFree) * dt;
    if (sp > 1e-4f) {
      float ns = sp - dec;
      if (ns < 0) ns = 0;
      if (ns > maxSpeed) ns = maxSpeed;
      float k = ns / sp;
      b.vx *= k; b.vy *= k;
      sp = ns;
    }
    if (!b.gravity && sp < 2.5f) { b.vx = b.vy = 0; b.sleeping = true; }
    b.x += b.vx * dt;
    b.y += b.vy * dt;
    collideStatic(i);
    for (int f = 0; f < nFlip; f++) collideFlipper(i, f);
    integrateSpin(b, dt);
  }
  // sleeping balls still get swept by flippers
  for (int i = 0; i < nBalls; i++) {
    Ball &b = balls[i];
    if (!b.alive || !b.sleeping) continue;
    for (int f = 0; f < nFlip; f++) if (flip[f].moving()) collideFlipper(i, f);
  }
  nudgeVX = nudgeVY = 0;
  collideBalls();
}

void Physics::integrateSpin(Ball &b, float dt) {
  // rolling without slipping: w = (z x v) / r  => axis (-vy, vx, 0)
  float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
  if (sp < 0.5f) return;
  float ang = sp * dt / b.r;
  float ax = -b.vy / sp, ay = b.vx / sp;  // unit axis in xy plane (z = 0)
  // Rodrigues rotation matrix for axis (ax, ay, 0)
  float c = cosf(ang), s = sinf(ang), t = 1 - c;
  float R[9] = {t * ax * ax + c, t * ax * ay, s * ay,
                t * ax * ay, t * ay * ay + c, -s * ax,
                -s * ay, s * ax, c};
  float o[9];
  for (int r = 0; r < 3; r++)
    for (int k = 0; k < 3; k++)
      o[r * 3 + k] = R[r * 3 + 0] * b.rot[0 * 3 + k] + R[r * 3 + 1] * b.rot[1 * 3 + k] + R[r * 3 + 2] * b.rot[2 * 3 + k];
  memcpy(b.rot, o, sizeof(o));
  // cheap re-orthonormalisation of columns 0 and 1
  static uint8_t cnt = 0;
  if (++cnt == 0) {
    V3 c0 = norm(v3(b.rot[0], b.rot[3], b.rot[6]));
    V3 c1 = v3(b.rot[1], b.rot[4], b.rot[7]);
    c1 = norm(c1 - c0 * dot(c0, c1));
    V3 c2 = cross(c0, c1);
    b.rot[0] = c0.x; b.rot[3] = c0.y; b.rot[6] = c0.z;
    b.rot[1] = c1.x; b.rot[4] = c1.y; b.rot[7] = c1.z;
    b.rot[2] = c2.x; b.rot[5] = c2.y; b.rot[8] = c2.z;
  }
}

void Physics::collideStatic(int bi) {
  Ball &b = balls[bi];
  if (!cellStart) return;
  int cx0 = clampi((int)floorf((b.x - b.r) / PHYS_CELL), 0, gw - 1);
  int cx1 = clampi((int)floorf((b.x + b.r) / PHYS_CELL), 0, gw - 1);
  int cy0 = clampi((int)floorf((b.y - b.r) / PHYS_CELL), 0, gh - 1);
  int cy1 = clampi((int)floorf((b.y + b.r) / PHYS_CELL), 0, gh - 1);
  if (++stampId == 0) { memset(stamp, 0, sizeof(stamp)); stampId = 1; }
  for (int cy = cy0; cy <= cy1; cy++)
    for (int cx = cx0; cx <= cx1; cx++) {
      int cell = cy * gw + cx;
      for (int k = cellStart[cell]; k < cellStart[cell + 1]; k++) {
        int ci = cellItems[k];
        if (stamp[ci] == stampId) continue;
        stamp[ci] = stampId;
        Collider &c = coll[ci];
        if (c.flags & F_DISABLED) continue;
        float t = ((b.x - c.ax) * c.dx + (b.y - c.ay) * c.dy) * c.invL2;
        t = clampf(t, 0, 1);
        float qx = c.ax + c.dx * t, qy = c.ay + c.dy * t;
        float nx = b.x - qx, ny = b.y - qy;
        float d2 = nx * nx + ny * ny;
        float rr = b.r + c.rad;
        if (d2 >= rr * rr) continue;
        if (c.flags & F_ONEWAY) {
          float side = (b.x - c.ax) * c.nx + (b.y - c.ay) * c.ny;
          if (side < 0) continue;
        }
        float d = sqrtf(d2);
        if (d < 1e-4f) { nx = c.nx; ny = c.ny; d = 1; } else { nx /= d; ny /= d; }
        b.x += nx * (rr - d);
        b.y += ny * (rr - d);
        float vn = b.vx * nx + b.vy * ny;
        if (vn < 0) {
          const MatProps &m = mats[c.mat];
          float e = m.e;
          if (-vn < 35.0f) e = 0;                // settle resting contacts
          else if (-vn > 900.0f) e *= 0.85f;     // rubber gets deader when hit hard
          float jn = -(1 + e) * vn;
          b.vx += jn * nx; b.vy += jn * ny;
          // tangential friction on real impacts only: a rolling ball in
          // resting contact must keep rolling along the wall
          if (-vn > 80.0f) {
            float tx = -ny, ty = nx;
            float vt = b.vx * tx + b.vy * ty;
            float maxF = m.friction * jn;
            float dv = clampf(-vt, -maxF, maxF) * 0.5f;
            b.vx += tx * dv; b.vy += ty * dv;
          }
          if (m.kick > 0 && -vn > 55.0f) {
            b.vx += nx * m.kick; b.vy += ny * m.kick;
            c.flash = 10;
            emit(EV_KICK, c.mat, bi, -1, ci, m.kick + jn, qx, qy);
          } else {
            emit(EV_WALL, c.mat, bi, -1, ci, jn, qx, qy);
          }
          b.sleeping = false;
        }
      }
    }
}

void Physics::collideFlipper(int bi, int fi) {
  Ball &b = balls[bi];
  Flipper &f = flip[fi];
  float ca = cosf(f.ang), sa = sinf(f.ang);
  float t = (b.x - f.px) * ca + (b.y - f.py) * sa;
  t = clampf(t, 0, f.len);
  float ax = f.px + ca * t, ay = f.py + sa * t;
  float rad = f.r0 + (f.r1 - f.r0) * (t / f.len);
  float nx = b.x - ax, ny = b.y - ay;
  float d2 = nx * nx + ny * ny;
  float rr = rad + b.r;
  if (d2 >= rr * rr) return;
  float d = sqrtf(d2);
  if (d < 1e-4f) { nx = -sa; ny = ca; d = 1; } else { nx /= d; ny /= d; }
  b.x += nx * (rr - d);
  b.y += ny * (rr - d);
  // surface point velocity (rotation about pivot)
  float cx = ax + nx * rad - f.px, cy = ay + ny * rad - f.py;
  float svx = -f.omega * cy, svy = f.omega * cx;
  float rvx = b.vx - svx, rvy = b.vy - svy;
  float vn = rvx * nx + rvy * ny;
  if (vn < 0) {
    float e = 0.58f - 0.22f * clampf(-vn / 1800.0f, 0, 1);
    if (-vn < 40.0f && !f.moving()) e = 0;  // cradle: no micro bounce
    float jn = -(1 + e) * vn;
    rvx += jn * nx; rvy += jn * ny;
    if (-vn > 80.0f) {
      float tx = -ny, ty = nx;
      float vt = rvx * tx + rvy * ty;
      float maxF = 0.16f * jn;
      float dv = clampf(-vt, -maxF, maxF) * 0.5f;
      rvx += tx * dv; rvy += ty * dv;
    }
    b.vx = rvx + svx; b.vy = rvy + svy;
    b.sleeping = false;
    b.lastFlipper = (uint8_t)(fi + 1);
    emit(EV_FLIPPER, 0, bi, fi, -1, jn, b.x - nx * b.r, b.y - ny * b.r, f.moving());
  }
}

void Physics::collideBalls() {
  for (int i = 0; i < nBalls; i++) {
    Ball &a = balls[i];
    if (!a.alive || a.z < 0) continue;
    for (int j = i + 1; j < nBalls; j++) {
      Ball &c = balls[j];
      if (!c.alive || c.z < 0) continue;
      if (a.sleeping && c.sleeping) continue;
      float dx = c.x - a.x, dy = c.y - a.y;
      float rr = a.r + c.r;
      float d2 = dx * dx + dy * dy;
      if (d2 >= rr * rr || d2 < 1e-8f) continue;
      float d = sqrtf(d2);
      float nx = dx / d, ny = dy / d;
      // masses: the steel pinball cue ball outweighs the object balls,
      // so it drives through a rack instead of bouncing off it
      float ia = 1.0f / a.mass, ic = 1.0f / c.mass, isum = ia + ic;
      float pen = (rr - d) + 0.02f;
      a.x -= nx * pen * ia / isum; a.y -= ny * pen * ia / isum;
      c.x += nx * pen * ic / isum; c.y += ny * pen * ic / isum;
      float vrel = (c.vx - a.vx) * nx + (c.vy - a.vy) * ny;
      if (vrel < 0) {
        float J = -(1 + ballBallE) * vrel / isum;
        a.vx -= J * ia * nx; a.vy -= J * ia * ny;
        c.vx += J * ic * nx; c.vy += J * ic * ny;
        a.sleeping = false; c.sleeping = false;
        emit(EV_BALLBALL, 0, i, j, -1, J * isum, a.x + nx * a.r, a.y + ny * a.r);
      }
    }
  }
}
