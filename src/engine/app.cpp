#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "app.h"
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "../gen/mascot.h"

bool g_plungerReady = false;  // set by the active table each tick

// BasaltSoftworks "Mantis" palette
static const uint16_t B_VOID = 0x1082;    // #121212 Basalt Void
static const uint16_t B_STONE = 0x2104;   // #232323 Basalt Stone
static const uint16_t B_STONE2 = 0x3186;  // pressed surface
static const uint16_t B_ICE = 0xF7FF;     // #F0FFFF Glacier Ice
static const uint16_t B_DIM = 0x9535;     // Glacier Ice at ~60% on Void
static const uint16_t B_STRIKE = 0x07E0;  // #00FF00 Mantis Strike
static const uint16_t B_LAGOON = 0x038E;  // #007373 Deep Lagoon
static const uint16_t B_PLUM = 0x580B;    // #5D005D Obsidian Plum

const TableInfo TABLES[TABLE_COUNT] = {
  {"PIXEL PREY", "arcade classics, reborn", false, 0x038E},
  {"BREAK SHOT", "pool on a pinball table", true, 0x038E},
  {"BACK NINE", "endless minigolf", false, 0x038E},
  {"STRIKE LANE", "ten-frame bowling", false, 0x038E},
  {"ROYAL DRAW", "video poker", false, 0x038E},
  {"TWENTY-ONE", "blackjack + roulette ramp", false, 0x038E},
  {"LEGEND OF THE MANTIS", "lost cities of the jungle", false, 0x038E},
  {"THE TOWER", "climb the wizard's tower", false, 0x038E},
};

static void fmtScore(char *buf, size_t n, uint32_t v) {
  char tmp[16];
  snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)v);
  int len = (int)strlen(tmp), o = 0;
  for (int i = 0; i < len && o < (int)n - 1; i++) {
    buf[o++] = tmp[i];
    int rem = len - 1 - i;
    if (rem > 0 && rem % 3 == 0 && o < (int)n - 1) buf[o++] = ',';
  }
  buf[o] = 0;
}

// ============================================================
//  App
// ============================================================
void App::init() {
  synth.init(24000);
  Settings st;
  if (plat::loadBlob("settings", &st, sizeof(st)) && st.vol <= 10 && st.hap <= 10) settings = st;
  uint32_t h[TABLE_COUNT];
  if (plat::loadBlob("hiscores", h, sizeof(h))) memcpy(hi, h, sizeof(hi));
  plat::setVolume((uint8_t)(settings.vol * 25));
  plat::setScreenFlip(settings.flip != 0);
  hap.strength = settings.hap / 10.0f;
  synth.master = 0.85f;
  scene = SC_MENU;
}

void App::saveAll() {
  plat::saveBlob("settings", &settings, sizeof(settings));
  plat::saveBlob("hiscores", hi, sizeof(hi));
}

void App::message(const char *a, const char *b, uint16_t ms, uint8_t style) {
  strncpy(msg1, a ? a : "", sizeof(msg1) - 1);
  strncpy(msg2, b ? b : "", sizeof(msg2) - 1);
  msg1[sizeof(msg1) - 1] = msg2[sizeof(msg2) - 1] = 0;
  msgUntil = nowMs + ms;
  msgStyle = style;
}

void App::startTable(int id) {
  // tables are created once and kept: the render core may still be drawing
  // the previous frame of a table while this (physics) core switches scenes
  static Table *cache[TABLE_COUNT] = {nullptr};
  if (id < 0 || id >= TABLE_COUNT) { scene = SC_MENU; return; }
  if (!cache[id]) cache[id] = makeTable(id);
  if (!cache[id]) { scene = SC_MENU; return; }
  table = cache[id];
  tableId = id;
  table->load(*this);
  score = 0; ball = 1; ballsTotal = 3; extraBalls = 0;
  tiltOn = false; tiltWarn = 0;
  msgUntil = 0;
  table->newGame(*this);
  pin = PlayIn();
  scene = SC_PLAY;
  sound(S_JINGLE_START, 0.9f);
}

void App::ballLost() {
  tiltOn = false;
  tiltWarn = 0;
  if (extraBalls > 0) {
    extraBalls--;
    message("SHOOT AGAIN", "", 1800, 1);
    sound(S_JINGLE_SHORT, 0.8f);
    return;
  }
  if (ball >= ballsTotal) {
    scene = SC_OVER;
    overAt = nowMs;
    newBest = false;
    if (tableId >= 0 && score > hi[tableId]) { hi[tableId] = score; newBest = true; }
    saveAll();
    sound(S_JINGLE_OVER, 0.9f);
    overBtn = -1;
    return;
  }
  ball++;
  char b[24];
  snprintf(b, sizeof(b), "BALL %d", ball);
  message(b, "", 1500, 0);
}

void App::handlePhysEvents(uint8_t rollSurface) {
  float cueSp = 0, other = 0;
  for (int i = 0; i < phys.nBalls; i++) {
    Ball &b = phys.balls[i];
    if (!b.alive || b.sleeping) continue;
    float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
    if (b.gravity) cueSp = fmaxf(cueSp, sp); else other += sp;
  }
  synth.setRoll(cueSp, other, rollSurface);
  int posted = 0;
  for (int i = 0; i < phys.nEvents && posted < 6; i++) {
    const PhysEvent &e = phys.events[i];
    bool cue = (e.a >= 0 && phys.balls[e.a].gravity) || (e.type == EV_BALLBALL && e.b >= 0 && phys.balls[e.b].gravity);
    switch (e.type) {
      case EV_BALLBALL: {
        float a = clampf(e.impulse / 1300.0f, 0, 1);
        if (a < 0.02f) break;
        sound(S_CLACK, a); posted++;
        if (cue) { rumble(a * 0.8f, 0.7f); shake(0, a * 0.6f); }
        break;
      }
      case EV_WALL: {
        float a = clampf(e.impulse / 1000.0f, 0, 1);
        if (a < 0.03f) break;
        uint8_t id = S_WOOD;
        switch (e.mat) {
          case M_CUSHION: id = S_CUSHION; break;
          case M_METAL: id = S_METAL; a *= 0.8f; break;
          case M_GATE: id = S_GATE; break;
          case M_RUBBER: case M_POST: id = S_RUBBER; break;
          default: break;
        }
        sound(id, a); posted++;
        if (cue) rumble(a * 0.6f, 0.6f);
        if (a > 0.5f) shake((e.x > 120 ? 1 : -1) * a * 0.8f, 0);
        break;
      }
      case EV_KICK:
        sound(S_SLING, 0.9f); posted++;
        rumble(0.85f, 1.2f);
        shake(0, 1.0f);
        break;
      case EV_FLIPPER: {
        float a = clampf(e.impulse / 1500.0f, 0, 1);
        if (a < 0.03f) break;
        sound(S_FLIP_HIT, a); posted++;
        if (e.flipperActive) rumble(0.3f + a * 0.6f, 0.8f);
        break;
      }
    }
  }
}

// ---------------- input ----------------
void App::input(const RawInput &in) {
  nudgeDetect(in);
  if (scene == SC_MENU) menuInput(in);
  else if (scene == SC_PLAY) playInput(in);
  else if (scene == SC_PAUSE || scene == SC_OVER) overlayInput(in);
  prev = in;
}

void App::nudgeDetect(const RawInput &in) {
  if (!in.accelValid) return;
  if (!accelInit) { lpx = in.ax; lpy = in.ay; lpz = in.az; accelInit = true; return; }
  float hx = in.ax - lpx, hy = in.ay - lpy, hz = in.az - lpz;
  lpx += hx * 0.08f; lpy += hy * 0.08f; lpz += hz * 0.08f;
  float mag = sqrtf(hx * hx + hy * hy + hz * hz * 0.5f);
  if (scene != SC_PLAY || tiltOn) return;
  if (mag > 0.75f && nowMs - lastNudge > 350) {
    lastNudge = nowMs;
    float k = clampf(mag, 0.75f, 2.0f) * 85.0f;
    float l = sqrtf(hx * hx + hy * hy) + 1e-3f;
    // cabinet shoved one way: the ball keeps going -> relative kick the other way
    phys.nudgeVX = -hx / l * k * 0.8f;
    phys.nudgeVY = -fabsf(hy / l) * k * 0.6f - k * 0.25f;
    sound(S_NUDGE, clampf(mag / 1.5f, 0.3f, 1.0f));
    rumble(0.9f, 1.4f);
    shake(-hx * 5.0f, -hy * 5.0f);
    // tilt bob
    for (int i = 3; i > 0; i--) nudgeTimes[i] = nudgeTimes[i - 1];
    nudgeTimes[0] = nowMs;
    int recent = 0;
    for (int i = 0; i < 4; i++) if (nudgeTimes[i] && nowMs - nudgeTimes[i] < 4500) recent++;
    if (recent >= 4) {
      tiltOn = true;
      message("TILT", "", 3000, 1);
      sound(S_TILT, 1.0f);
      phys.flip[0].pressed = phys.flip[1].pressed = false;
    } else if (recent >= 3) {
      tiltWarn = 90;
      message("DANGER", "", 1200, 1);
      sound(S_TILT, 0.35f);
    }
  }
}

void App::playInput(const RawInput &in) {
  bool used[2] = {false, false};
  // continue tracks
  for (int k = 0; k < 2; k++) {
    Track &t = tr[k];
    if (!t.active) continue;
    int best = -1, bd = 60 * 60;
    for (int i = 0; i < in.n; i++) {
      if (used[i] || !in.t[i].down) continue;
      int dx = in.t[i].x - t.x, dy = in.t[i].y - t.y, d = dx * dx + dy * dy;
      if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) {
      used[best] = true;
      t.x = in.t[best].x; t.y = in.t[best].y;
      if (t.mode == 0 && phys.nBalls > 0 && pin.plunger >= 0) {
        // drag down while the ball sits in the shooter lane = plunger
        if (g_plungerReady && t.y - t.y0 > 10) t.mode = 1;
      }
    } else {
      if (t.mode == 1) pin.fire = true;
      t.active = false;
    }
  }
  // new touches
  for (int i = 0; i < in.n; i++) {
    if (used[i] || !in.t[i].down) continue;
    for (int k = 0; k < 2; k++) {
      if (tr[k].active) continue;
      Track &t = tr[k];
      t.active = true; t.x0 = t.x = in.t[i].x; t.y0 = t.y = in.t[i].y;
      t.mode = 0;
      if (t.y < DMD_H) {
        t.mode = 2;
        scene = SC_PAUSE;
        sound(S_UI_MOVE, 0.8f);
        phys.flip[0].pressed = phys.flip[1].pressed = false;
      }
      break;
    }
  }
  bool L = in.btnA, R = in.btnC;
  float pl = 0;
  for (int k = 0; k < 2; k++) {
    Track &t = tr[k];
    if (!t.active) continue;
    if (t.mode == 0) { if (t.x < SCR_W / 2) L = true; else R = true; }
    if (t.mode == 1) pl = fmaxf(pl, clampf((t.y - t.y0 - 8) / 70.0f, 0, 1));
  }
  static float btnPull = 0;
  if (in.btnB && g_plungerReady) { btnPull = fminf(1.0f, btnPull + 0.04f); pl = fmaxf(pl, btnPull); }
  if (!in.btnB && prev.btnB && btnPull > 0) { pin.fire = true; pl = btnPull; btnPull = 0; }
  if (tiltOn) { L = R = false; }
  pin.left = L; pin.right = R;
  if (!pin.fire) pin.plunger = pl;
}

void App::overlayInput(const RawInput &in) {
  bool down = in.n > 0 && in.t[0].down;
  bool wasDown = prev.n > 0 && prev.t[0].down;
  if (down && !wasDown) {
    int y = in.t[0].y;
    if (scene == SC_PAUSE) {
      if (y >= 82 && y < 126) { scene = SC_PLAY; sound(S_UI_OK, 0.8f); }
      else if (y >= 130 && y < 174) { sound(S_UI_OK, 0.8f); pendingTable = tableId; scene = SC_LOADING; }
      else if (y >= 178 && y < 222) { sound(S_UI_MOVE, 0.8f); scene = SC_MENU; synth.setRoll(0, 0, 0); }
    } else if (scene == SC_OVER && nowMs - overAt > 900) {
      if (y >= 136 && y < 180) { sound(S_UI_OK, 0.8f); pendingTable = tableId; scene = SC_LOADING; }
      else if (y >= 184 && y < 228) { sound(S_UI_MOVE, 0.8f); scene = SC_MENU; }
    }
    for (int k = 0; k < 2; k++) tr[k].active = false;
  }
}

static const int MENU_TOP = 76, CARD_H = 50, CARD_GAP = 6;
static const int SET_TOP = MENU_TOP + TABLE_COUNT * (CARD_H + CARD_GAP) + 22;
static const int MENU_CONTENT = SET_TOP + 3 * 40 + 16;

static int menuItemAt(int y, float scroll) {
  int cy = (int)(y + scroll);
  for (int i = 0; i < TABLE_COUNT; i++) {
    int top = MENU_TOP + i * (CARD_H + CARD_GAP);
    if (cy >= top && cy < top + CARD_H) return i;
  }
  for (int i = 0; i < 3; i++) {
    int top = SET_TOP + i * 40;
    if (cy >= top && cy < top + 34) return TABLE_COUNT + i;
  }
  return -1;
}

void App::menuInput(const RawInput &in) {
  bool down = in.n > 0 && in.t[0].down;
  bool wasDown = prev.n > 0 && prev.t[0].down;
  float maxScroll = (float)(MENU_CONTENT - SCR_H);
  if (down && !wasDown) {
    dragY0 = in.t[0].y; scroll0 = menuScroll; dragging = false; menuVel = 0;
    menuPress = (int8_t)menuItemAt(in.t[0].y, menuScroll);
  } else if (down && wasDown) {
    int dy = in.t[0].y - dragY0;
    if (!dragging && (dy > 7 || dy < -7)) { dragging = true; menuPress = -1; }
    if (dragging) {
      float ns = clampf(scroll0 - dy, -40, maxScroll + 40);
      menuVel = (ns - menuScroll) * 60.0f;
      menuScroll = ns;
    }
  } else if (!down && wasDown) {
    if (!dragging && menuPress >= 0) {
      int it = menuPress;
      int x = prev.t[0].x;
      if (it < TABLE_COUNT) {
        if (TABLES[it].ready) { sound(S_UI_OK, 1.0f); pendingTable = it; scene = SC_LOADING; }
        else { sound(S_UI_MOVE, 0.6f); rumble(0.3f); }
      } else {
        int s = it - TABLE_COUNT;
        int dir = x < SCR_W / 2 ? -1 : 1;
        if (s == 0) { settings.vol = (uint8_t)clampi(settings.vol + dir, 0, 10); plat::setVolume((uint8_t)(settings.vol * 25)); }
        if (s == 1) { settings.hap = (uint8_t)clampi(settings.hap + dir, 0, 10); hap.strength = settings.hap / 10.0f; rumble(0.8f); }
        if (s == 2) { settings.flip ^= 1; plat::setScreenFlip(settings.flip != 0); }
        sound(S_UI_MOVE, 1.0f);
        saveAll();
      }
    }
    menuPress = -1;
    dragging = false;
  }
}

// ---------------- simulation ----------------

void App::step(float dt) {
  simTime += dt;
  nowMs = (uint32_t)(simTime * 1000.0f);
  if (scene == SC_LOADING) {
    int id = pendingTable >= 0 ? pendingTable : tableId;
    pendingTable = -1;
    startTable(id);
  }
  if (scene == SC_MENU) {
    float maxScroll = (float)(MENU_CONTENT - SCR_H);
    if (!(prev.n > 0 && prev.t[0].down)) {
      menuScroll += menuVel * dt;
      menuVel *= (1.0f - 3.5f * dt);
      if (menuScroll < 0) { menuScroll += (0 - menuScroll) * 12 * dt; menuVel *= 0.8f; }
      if (menuScroll > maxScroll) { menuScroll += (maxScroll - menuScroll) * 12 * dt; menuVel *= 0.8f; }
    }
  }
  if (scene == SC_PLAY && table) {
    // flipper buttons feel: coil thunk + haptic on press, softer on release
    if (pin.left != prevL) { sound(pin.left ? S_FLIP_UP : S_FLIP_DN, 0.9f); if (pin.left) rumble(0.55f, 1.1f); prevL = pin.left; }
    if (pin.right != prevR) { sound(pin.right ? S_FLIP_UP : S_FLIP_DN, 0.9f); if (pin.right) rumble(0.55f, 1.1f); prevR = pin.right; }
    table->tick(*this, dt, pin);
    pin.fire = false;
    if (tiltWarn) tiltWarn--;
  } else {
    synth.setRoll(0, 0, 0);
  }
  uint8_t lvl = hap.update(nowMs);
  if (lvl != motorLast) { plat::motor(lvl); motorLast = lvl; }
}

void App::snapshot(FrameSnap &s) {
  s.scene = scene;
  s.tableId = (int8_t)tableId;
  s.frameNo++;
  s.score = score;
  s.ball = ball;
  s.ballsTotal = ballsTotal;
  s.shakeX = pendShakeX; s.shakeY = pendShakeY;
  pendShakeX = pendShakeY = 0;
  s.msgT = nowMs < msgUntil ? (uint16_t)clampi((int)(msgUntil - nowMs), 0, 65535) : 0;
  memcpy(s.msg1, msg1, sizeof(s.msg1));
  memcpy(s.msg2, msg2, sizeof(s.msg2));
  s.msgStyle = msgStyle;
  s.tiltWarn = tiltWarn;
  s.tilted = tiltOn;
  s.menuScroll = menuScroll;
  s.menuPress = menuPress;
  s.vol = settings.vol; s.hap = settings.hap; s.flip = settings.flip != 0;
  memcpy(s.hi, hi, sizeof(s.hi));
  s.best = tableId >= 0 ? hi[tableId] : 0;
  s.newBest = newBest;
  s.info[0] = 0;
  s.info2[0] = 0;
  if ((scene == SC_PLAY || scene == SC_PAUSE || scene == SC_OVER) && table) table->fill(*this, s);
}

// ============================================================
//  FrameRenderer
// ============================================================
// right-aligned two small lines (split on '\n') in the space right of column x0
static bool dmdSide(Dmd &d, int x0, const char *txt, uint8_t in) {
  char l1[26] = {0}, l2[26] = {0};
  const char *nl = strchr(txt, '\n');
  if (nl) {
    size_t n = (size_t)(nl - txt);
    if (n > sizeof(l1) - 1) n = sizeof(l1) - 1;
    memcpy(l1, txt, n);
    strncpy(l2, nl + 1, sizeof(l2) - 1);
  } else {
    strncpy(l1, txt, sizeof(l1) - 1);
  }
  int w1 = d.textW(l1, 1), w2 = d.textW(l2, 1);
  if (x0 + (w1 > w2 ? w1 : w2) > DMD_COLS - 1) return false;
  if (l2[0]) { d.text(DMD_COLS - 1 - w1, 0, l1, in, 1); d.text(DMD_COLS - 1 - w2, 9, l2, in, 1); }
  else d.text(DMD_COLS - 1 - w1, 4, l1, in, 1);
  return true;
}

void FrameRenderer::composeDmd(const FrameSnap &s) {
  dmd.clear();
  char buf[24];
  if (s.scene == SC_PAUSE) {
    dmd.center(1, "PAUSED", 15, 2);
    return;
  }
  if (s.scene == SC_OVER) {
    dmd.text(1, 1, "GAME OVER", (t / 20) & 1 ? 15 : 10, 2);
    fmtScore(buf, sizeof(buf), s.score);
    dmdSide(dmd, 112, buf, 12);
    return;
  }
  if (s.msgT > 0) {
    uint8_t in = 15;
    if (s.msgStyle == 1) in = ((t / 6) & 1) ? 15 : 6;
    int bw = dmd.textW(s.msg1, 2);
    bool done = false;
    if (bw <= DMD_COLS - 2) {
      if (!s.msg2[0]) { dmd.center(1, s.msg1, in, 2); done = true; }
      else {
        // big headline on the left, detail stacked on the right
        Dmd probe = dmd;
        if (dmdSide(probe, bw + 6, s.msg2, 11)) { dmd = probe; dmd.text(1, 1, s.msg1, in, 2); done = true; }
      }
    }
    if (!done) {
      char flat[26];
      strncpy(flat, s.msg2, sizeof(flat) - 1);
      flat[sizeof(flat) - 1] = 0;
      for (char *c = flat; *c; c++) if (*c == '\n') *c = ' ';
      dmd.center(0, s.msg1, in, 1);
      dmd.center(9, flat, 11, 1);
    }
    if (s.msgStyle == 2) {
      for (int i = 0; i < 18; i++) {
        int k = (int)((t * 3 + i * 37) % (2 * (DMD_COLS + DMD_ROWS)));
        int x, y;
        if (k < DMD_COLS) { x = k; y = 0; }
        else if (k < DMD_COLS + DMD_ROWS) { x = DMD_COLS - 1; y = k - DMD_COLS; }
        else if (k < 2 * DMD_COLS + DMD_ROWS) { x = 2 * DMD_COLS + DMD_ROWS - 1 - k; y = DMD_ROWS - 1; }
        else { x = 0; y = 2 * (DMD_COLS + DMD_ROWS) - 1 - k; }
        dmd.dot[y][x] = 15;
      }
    }
    return;
  }
  // idle: big score left, ball/rack status stacked on the right
  fmtScore(buf, sizeof(buf), s.score);
  int sw = dmd.textW(buf, 2);
  char side[54];
  if (s.tilted) snprintf(side, sizeof(side), "TILT");
  else if (s.ballSave && ((t / 12) & 1)) snprintf(side, sizeof(side), "BALL SAVE");
  else snprintf(side, sizeof(side), "%s\n%s", s.info, s.info2);
  Dmd probe = dmd;
  if (sw <= 100 && dmdSide(probe, sw + 6, side, 9)) { dmd = probe; dmd.text(1, 1, buf, 15, 2); }
  else { dmd.center(0, buf, 15, 1); dmd.center(9, s.info, 9, 1); }
}

void FrameRenderer::begin(const FrameSnap &s, App &app, float dt) {
  t++;
  Table *tb = app.table;
  bool play = (s.scene == SC_PLAY || s.scene == SC_PAUSE || s.scene == SC_OVER) && tb;
  if (play) {
    if (camTable != s.tableId) {
      cam = tb->camCfg;
      cam.snapTo(s.camX, s.camY);
      camTable = s.tableId;
    }
    if (s.shakeX != 0 || s.shakeY != 0) cam.kick(s.shakeX * 30.0f, s.shakeY * 30.0f);
    if (s.scene == SC_PLAY) cam.update(dt, s.camX, s.camY, s.camHas, s.camVY);
    else cam.build();
    // thumbnail for the menu from the real deck
    int id = s.tableId;
    if (id >= 0 && id < TABLE_COUNT && !thumbOk[id] && tb->deck.deck) {
      const int TW = 40;
      int sx0 = 10, sy0 = (int)(tb->deck.H * 0.08f), span = tb->deck.W - 20;
      for (int y = 0; y < TW; y++)
        for (int x = 0; x < TW; x++) {
          int dx = sx0 + x * span / TW, dy = sy0 + y * (tb->deck.H * 70 / 100) / TW;
          thumbs[id][y * TW + x] = tb->deck.deck[dy * tb->deck.W + dx];
        }
      thumbOk[id] = true;
    }
  } else {
    camTable = -2;
  }
  composeDmd(s);
}

static void drawPlungerRod(Surface &sf, const CameraRig &cam, const FrameSnap &s) {
  if (!s.showPlunger) return;
  float pull = s.plunger * 16.0f;
  for (int k = 0; k <= 14; k++) {
    float y = s.plungerY + pull + k * 1.6f;
    float sx, sy, sc;
    if (!cam.project(v3(s.plungerX, y, 4.0f), sx, sy, sc)) continue;
    uint16_t c = k == 0 ? rgb565(250, 250, 255) : rgb565(170 + k * 4, 172 + k * 4, 182 + k * 4);
    gfx::circle(sf, sx, sy, 2.4f * sc, c);
  }
  float sx, sy, sc;
  if (cam.project(v3(s.plungerX, s.plungerY + pull + 26.0f, 5.0f), sx, sy, sc))
    gfx::circle(sf, sx, sy, 4.2f * sc, rgb565(200, 30, 40));
}

void FrameRenderer::drawPlay(Surface &sf, const FrameSnap &s, Table &tb) {
  tb.deck.render(sf, cam);
  // lamps
  for (int i = 0; i < s.nLamps; i++) {
    if (!s.lamp[i]) continue;
    LampDef ld;
    if (!tb.lampInfo(i, ld)) continue;
    drawLampGlow(sf, cam, ld.x, ld.y, ld.r, ld.cr / 255.0f, ld.cg / 255.0f, ld.cb / 255.0f, s.lamp[i] / 255.0f);
  }
  for (int i = 0; i < s.nGlows; i++) {
    const GlowDraw &g = s.glows[i];
    if (g.ring) drawRingGlow(sf, cam, g.x, g.y, g.r, g.cr / 255.0f, g.cg / 255.0f, g.cb / 255.0f, g.inten / 255.0f);
    else drawLampGlow(sf, cam, g.x, g.y, g.r, g.cr / 255.0f, g.cg / 255.0f, g.cb / 255.0f, g.inten / 255.0f);
  }
  for (int i = 0; i < s.nBalls; i++) drawBallShadow(sf, cam, s.balls[i], tb.look);
  for (int i = 0; i < s.nFlips; i++) drawFlipper(sf, cam, s.flips[i], tb.look);
  drawPlungerRod(sf, cam, s);
  // balls far-to-near
  uint8_t order[PHYS_MAX_BALLS + 4];
  int n = s.nBalls;
  for (int i = 0; i < n; i++) order[i] = (uint8_t)i;
  for (int i = 1; i < n; i++) {
    uint8_t k = order[i];
    int j = i - 1;
    while (j >= 0 && s.balls[order[j]].y > s.balls[k].y) { order[j + 1] = order[j]; j--; }
    order[j + 1] = k;
  }
  for (int i = 0; i < n; i++) drawBall(sf, cam, s.balls[order[i]], tb.look);
}

static void drawButton(Surface &sf, int y, const char *label, bool primary) {
  if (primary) {
    gfx::roundRect(sf, 80, y, 160, 40, 8, B_STRIKE);
    gfx::text(sf, F_UI, SCR_W / 2, y + 11, label, B_VOID, 1);
  } else {
    gfx::roundRect(sf, 80, y, 160, 40, 8, B_STONE, 240);
    gfx::roundRectLine(sf, 80, y, 160, 40, 8, B_LAGOON);
    gfx::text(sf, F_UI, SCR_W / 2, y + 11, label, B_ICE, 1);
  }
}

static void drawMascot(Surface &sf, int ox, int oy, int scale) {
  for (int y = 0; y < MASCOT_H * scale; y++) {
    int yy = oy + y;
    if (yy < sf.y0 || yy >= sf.y0 + sf.h) continue;
    const uint16_t *row = MASCOT + (y / scale) * MASCOT_W;
    uint16_t *p = sf.px + (yy - sf.y0) * SCR_W;
    for (int x = 0; x < MASCOT_W * scale; x++) {
      uint16_t c = row[x / scale];
      int xx = ox + x;
      if (c != MASCOT_KEY && xx >= 0 && xx < SCR_W) p[xx] = c;
    }
  }
}

void FrameRenderer::drawMenu(Surface &sf, const FrameSnap &s, App &app) {
  (void)app;
  gfx::fill(sf, 0, 0, SCR_W, SCR_H, B_VOID);
  int off = -(int)s.menuScroll;
  // header: mascot on a low plum glow, wordmark in Mantis Strike
  gfx::glow(sf, 30, 38 + off, 44, 38, 0.36f, 0.0f, 0.36f);
  drawMascot(sf, 12, 6 + off, 1);
  gfx::text(sf, F_TITLE, 56, 14 + off, "PINMANTIS", B_STRIKE);
  gfx::text(sf, F_SMALL, 57, 42 + off, "Choose a table", B_DIM);
  for (int i = 0; i < TABLE_COUNT; i++) {
    int y = MENU_TOP + i * (CARD_H + CARD_GAP) + off;
    if (y > sf.y0 + sf.h || y + CARD_H < sf.y0) continue;
    const TableInfo &ti = TABLES[i];
    bool pressed = s.menuPress == i;
    gfx::roundRect(sf, 8, y, SCR_W - 16, CARD_H, 8, pressed ? B_STONE2 : B_STONE);
    if (ti.ready || pressed) gfx::roundRectLine(sf, 8, y, SCR_W - 16, CARD_H, 8, pressed && ti.ready ? B_STRIKE : B_LAGOON);
    if (thumbOk[i]) gfx::blit(sf, 13, y + 5, 40, 40, thumbs[i], 40);
    else {
      gfx::vgrad(sf, 13, y + 5, 40, 40, B_PLUM, B_VOID);
      char ini[2] = {ti.name[0], 0};
      gfx::text(sf, F_TITLE, 33, y + 11, ini, ti.ready ? B_ICE : B_DIM, 1);
    }
    gfx::text(sf, F_UI, 62, y + 6, ti.name, ti.ready ? B_ICE : B_DIM);
    gfx::text(sf, F_SMALL, 62, y + 27, ti.tag, B_DIM);
    if (ti.ready) {
      gfx::roundRect(sf, SCR_W - 62, y + 15, 44, 20, 5, B_STRIKE);
      gfx::text(sf, F_SMALL, SCR_W - 40, y + 18, "Play", B_VOID, 1);
    } else {
      gfx::text(sf, F_SMALL, SCR_W - 20, y + 18, "Soon", B_DIM, 2);
    }
  }
  const char *names[3] = {"Volume", "Haptics", "Screen"};
  for (int i = 0; i < 3; i++) {
    int y = SET_TOP + i * 40 + off;
    if (y > sf.y0 + sf.h || y + 34 < sf.y0) continue;
    gfx::roundRect(sf, 8, y, SCR_W - 16, 34, 8, B_STONE);
    gfx::text(sf, F_SMALL, 20, y + 10, names[i], B_DIM);
    if (i < 2) {
      int v = i == 0 ? s.vol : s.hap;
      gfx::text(sf, F_UI, 150, y + 8, "-", B_ICE, 1);
      for (int k = 0; k < 10; k++) gfx::roundRect(sf, 164 + k * 11, y + 12, 9, 10, 2, k < v ? B_LAGOON : B_STONE2);
      gfx::text(sf, F_UI, 290, y + 8, "+", B_ICE, 1);
    } else {
      gfx::text(sf, F_SMALL, SCR_W - 20, y + 10, s.flip ? "Upside down" : "Normal", B_ICE, 2);
    }
  }
  int y = SET_TOP + 3 * 40 + off;
  gfx::text(sf, F_SMALL, SCR_W / 2, y - 2, "BasaltSoftworks", B_LAGOON, 1);
}

void FrameRenderer::strip(Surface &sf, const FrameSnap &s, App &app) {
  if (s.scene == SC_MENU) { drawMenu(sf, s, app); return; }
  if (s.scene == SC_LOADING || !app.table) {
    gfx::fill(sf, 0, 0, SCR_W, SCR_H, B_VOID);
    gfx::glow(sf, SCR_W / 2, 100, 90, 90, 0.36f, 0.0f, 0.36f);
    drawMascot(sf, (SCR_W - MASCOT_W * 2) / 2, 36, 2);
    gfx::text(sf, F_SMALL, SCR_W / 2, 196, "Loading table", B_DIM, 1);
    return;
  }
  Table &tb = *app.table;
  drawDmd(sf, dmd, tb.dmdR, tb.dmdG, tb.dmdB);
  if (sf.y0 + sf.h > DMD_H) drawPlay(sf, s, tb);
  if (s.scene == SC_PAUSE) {
    gfx::dim(sf, 0, DMD_H, SCR_W, SCR_H - DMD_H, 90);
    gfx::text(sf, F_TITLE, SCR_W / 2, 44, "Paused", B_ICE, 1);
    drawButton(sf, 84, "Resume", true);
    drawButton(sf, 132, "Restart", false);
    drawButton(sf, 180, "Menu", false);
  } else if (s.scene == SC_OVER) {
    gfx::dim(sf, 0, DMD_H, SCR_W, SCR_H - DMD_H, 80);
    char buf[24];
    gfx::text(sf, F_TITLE, SCR_W / 2, 36, "Game over", B_ICE, 1);
    fmtScore(buf, sizeof(buf), s.score);
    gfx::text(sf, F_BIG, SCR_W / 2, 58, buf, B_ICE, 1);
    if (s.newBest) gfx::text(sf, F_UI, SCR_W / 2, 110, "New high score", B_STRIKE, 1);
    else {
      char b2[32];
      fmtScore(buf, sizeof(buf), s.best);
      snprintf(b2, sizeof(b2), "Best %s", buf);
      gfx::text(sf, F_SMALL, SCR_W / 2, 112, b2, B_DIM, 1);
    }
    drawButton(sf, 138, "Play again", true);
    drawButton(sf, 186, "Menu", false);
  }
}
