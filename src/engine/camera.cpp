#include "camera.h"

static void spring(float &x, float &v, float target, float omega, float dt) {
  // critically damped spring
  float f = 1.0f + 2.0f * dt * omega;
  float oo = omega * omega;
  float hoo = dt * oo;
  float hhoo = dt * hoo;
  float detInv = 1.0f / (f + hhoo);
  float detX = f * x + dt * v + hhoo * target;
  float detV = v + hoo * (target - x);
  x = detX * detInv;
  v = detV * detInv;
}

void CameraRig::snapTo(float bx, float by) {
  fx = worldW * 0.5f + (bx - worldW * 0.5f) * leanX;
  fy = clampf(by + lookAhead, minFy, maxFy);
  vfx = vfy = 0;
  yaw = roll = 0;
  build();
}

void CameraRig::update(float dt, float bx, float by, bool hasBall, float bvy) {
  if (dt > 0.1f) dt = 0.1f;
  float off = bx - worldW * 0.5f;
  float tx = worldW * 0.5f + off * leanX;
  // look where the ball is going: a falling ball pulls the view toward the flippers early
  float tl = clampf(bvy * 0.11f, -45.0f, 70.0f);
  lead += (tl - lead) * clampf(dt * 4.0f, 0, 1);
  float ty = clampf(by + lookAhead + lead, minFy, maxFy);
  if (!hasBall) { tx = worldW * 0.5f; ty = maxFy; off = 0; }
  spring(fx, vfx, tx, 4.2f, dt);
  spring(fy, vfy, ty, 6.5f, dt);
  // head lean: yaw/roll toward the ball, eased
  float ty2 = off * yawK, tr = off * rollK;
  yaw += (ty2 - yaw) * clampf(dt * 3.0f, 0, 1);
  roll += (tr - roll) * clampf(dt * 3.0f, 0, 1);
  // when looking far up the table the player lifts their head a little
  float up01 = 1.0f - clampf((fy - minFy) / (maxFy - minFy + 1e-3f), 0, 1);
  elevOff += (up01 * 0.07f - elevOff) * clampf(dt * 2.5f, 0, 1);
  // shake: damped oscillator
  const float k = 900.0f, c = 22.0f;
  shakeVX += (-k * shakeX - c * shakeVX) * dt;
  shakeVY += (-k * shakeY - c * shakeVY) * dt;
  shakeX += shakeVX * dt;
  shakeY += shakeVY * dt;
  build();
}

void CameraRig::build() {
  float el = elev + elevOff;
  float ce = cosf(el), se = sinf(el);
  float cyw = cosf(yaw), syw = sinf(yaw);
  // eye offset from focus: toward the player (+y) and up (+z), rotated by yaw about z
  V3 off = v3(syw * ce * dist, cyw * ce * dist, se * dist);
  V3 F = v3(fx + shakeX, fy + shakeY, 0);
  C = F + off;
  fwd = norm(F - C);
  // deck coords are x right, y toward the player, z up (left-handed),
  // so the cross products run the other way round
  V3 r0 = norm(cross(v3(0, 0, 1), fwd));   // screen right (+x)
  V3 u0 = cross(fwd, r0);                    // screen up (far end / sky)
  float cr = cosf(roll), sr = sinf(roll);
  right = r0 * cr + u0 * sr;
  up = u0 * cr - r0 * sr;
}

bool CameraRig::project(V3 p, float &sx, float &sy, float &scale) const {
  V3 d = p - C;
  float zc = dot(d, fwd);
  if (zc < 1.0f) return false;
  float inv = f / zc;
  sx = cx + dot(d, right) * inv;
  sy = cy - dot(d, up) * inv;
  scale = inv;
  return true;
}
