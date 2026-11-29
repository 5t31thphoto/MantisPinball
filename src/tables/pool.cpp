// ============================================================
//  BREAK SHOT — pool, played through a pinball machine.
//  * The pinball is the cue ball: it's the only ball the table slope pulls on.
//  * Object balls stay on the deck (felt friction only, no slope).
//  * Cue ball in a pocket = scratch: relaunch, no ball lost.
//  * Object ball knocked down the drain = counts as pocketed.
//  * Cue ball down the drain between the flippers = ball lost (3 per game).
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/app.h"
#include "../engine/plat.h"
#include "../gen/pool_table.h"

extern bool g_plungerReady;

namespace {

const float BR = 6.3f;
const float LANE_REST_Y = POOL_PLUNGER_Y - BR - 0.5f;

struct Sinker {
  bool active;
  float x, y, tx, ty, t;
  uint8_t style, num;
  float rot[9];
};

class PoolTable : public Table {
 public:
  const char *name() const override { return "BREAK SHOT"; }

  void load(App &app) override {
    static uint16_t *deckPx = nullptr;
    if (!deckPx) {
      deckPx = (uint16_t *)plat::bigAlloc(POOL_W * POOL_H * 2);
      plat::loadImage("pool", POOL_DECK_JPG, POOL_DECK_JPG_LEN, deckPx, POOL_W, POOL_H);
    }
    deck.deck = deckPx;
    deck.W = POOL_W; deck.H = POOL_H;

    look.nLights = 3;
    look.lights[0] = {v3(110, 112, 150), 1.0f, 0.86f, 0.66f, 1.05f};
    look.lights[1] = {v3(110, 262, 150), 1.0f, 0.86f, 0.66f, 1.05f};
    look.lights[2] = {v3(110, 430, 140), 0.6f, 0.75f, 1.0f, 0.55f};
    look.ambient = 0.16f;
    look.floorR = 0.03f; look.floorG = 0.26f; look.floorB = 0.16f;
    look.skyR = 1.0f; look.skyG = 0.86f; look.skyB = 0.68f;
    look.wallH = 30.0f;
    look.wallR = 0.30f; look.wallG = 0.11f; look.wallB = 0.06f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;   // Mantis Strike trim
    look.roomR = 0.04f; look.roomG = 0.025f; look.roomB = 0.06f;
    look.flipBody = rgb565(238, 226, 196);
    look.flipRubber = rgb565(30, 26, 26);
    deck.prepare(look);

    camCfg.vpTop = DMD_H;
    camCfg.vpBot = SCR_H;
    camCfg.worldW = POOL_W;
    // landscape: a low eye tilts the table's length into the 208px-tall
    // view, so nearly the whole table is in frame and the camera only drifts
    camCfg.f = 266.0f;
    camCfg.dist = 314.0f;
    camCfg.elev = 0.62f;
    camCfg.cx = 160.0f;
    camCfg.cy = 114.0f;
    camCfg.minFy = 160.0f;
    camCfg.maxFy = 324.0f;
    camCfg.lookAhead = -12.0f;

    dmdR = 1.0f; dmdG = 0.45f; dmdB = 0.10f;

    Physics &p = app.phys;
    p.reset(POOL_W, POOL_H);
    p.loadColliders(POOL_COLL, sizeof(POOL_COLL) / sizeof(POOL_COLL[0]));
    p.buildGrid();
    for (unsigned i = 0; i < sizeof(POOL_FLIPPERS) / sizeof(POOL_FLIPPERS[0]); i++) {
      FlipperDef fd;
      memcpy(&fd, &POOL_FLIPPERS[i], sizeof(fd));
      p.addFlipper(fd);
    }
    p.gravity = 430.0f;
    p.rollDecel = 16.0f;
    p.rollDecelFree = 36.0f;
    p.ballBallE = 0.97f;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    memset(sink, 0, sizeof(sink));
    memset(objState, 0, sizeof(objState));
    rackNo = 1; racksCleared = 0; combo = 0;
    litPocket = 0; litChangeAt = 0;
    serveAt = 0; rerackPending = false;
    bankFlash = 0;
    memset(pocketFlash, 0, sizeof(pocketFlash));
    cueIdx = p.addBall(POOL_LANE_X, LANE_REST_Y, BR, true);
    setupCue(p.balls[cueIdx]);
    rack(app);
    inLane = true; leftLane = false; saveUntil = 0;
    app.message("BREAK SHOT", "HOLD B OR\nDRAG DOWN", 2600, 0);
  }

  void tick(App &app, float dt, const PlayIn &in) override {
    Physics &p = app.phys;
    uint32_t now = app.now();
    p.flip[0].pressed = in.left;
    p.flip[1].pressed = in.right;

    // ---- serve / shooter lane ----
    if (serveAt && now >= serveAt) { serveAt = 0; serveCue(app); }
    Ball *cue = cueIdx >= 0 && p.balls[cueIdx].alive ? &p.balls[cueIdx] : nullptr;
    inLane = cue && cue->x > POOL_LANE_IN && cue->y > 96;
    bool ready = inLane && cue->y > LANE_REST_Y - 3 && fabsf(cue->vy) < 40;
    g_plungerReady = ready;
    if (inLane) {
      if (cue->y > LANE_REST_Y) {
        cue->y = LANE_REST_Y;
        if (cue->vy > 60) { app.sound(S_WOOD, clampf(cue->vy / 900, 0, 0.6f)); cue->vy = -cue->vy * 0.2f; }
        else cue->vy = 0;
      }
      cue->vx = 0;
      cue->x = POOL_LANE_X;
    }
    if (ready && in.plunger > 0.05f && pull < 0.05f) app.sound(S_PLUNGER_PULL, 0.7f);
    if (ready) pull = in.plunger; else pull *= 0.7f;
    if (in.fire && ready) {
      float pw = fmaxf(pull, 0.12f);
      cue->vy = -(620.0f + 1320.0f * powf(pw, 1.1f));
      app.sound(S_LAUNCH, 0.5f + 0.5f * pw);
      app.rumble(0.5f + 0.5f * pw, 1.3f);
      app.shake(0, -1.2f * pw);
      pull = 0;
    }
    if (cue && !leftLane && cue->x < 200) {
      leftLane = true;
      saveUntil = now + 7000;
      app.sound(S_GATE, 0.6f);
    }

    // ---- physics ----
    p.step(dt);
    app.handlePhysEvents(inLane ? 1 : 0);
    for (int i = 0; i < p.nEvents; i++) {
      const PhysEvent &e = p.events[i];
      if (e.type == EV_BALLBALL) {
        int other = e.a == cueIdx ? e.b : (e.b == cueIdx ? e.a : -1);
        if (other >= 0 && other < 18) objState[other] = 1;   // struck by the cue, not banked yet
      } else if (e.type == EV_WALL && e.mat == M_CUSHION && e.a != cueIdx && e.a >= 0) {
        if (objState[e.a] & 1) objState[e.a] |= 2;           // went off a cushion: bank
      } else if (e.type == EV_FLIPPER && e.a == cueIdx && e.flipperActive) {
        combo = 0;                                            // a new shot
      }
    }

    // ---- pockets + drain ----
    for (int i = 0; i < p.nBalls; i++) {
      Ball &b = p.balls[i];
      if (!b.alive) continue;
      if (b.y > POOL_DRAIN_Y) { drained(app, i); continue; }
      for (unsigned k = 0; k < sizeof(POOL_POCKETS) / sizeof(POOL_POCKETS[0]); k++) {
        float dx = b.x - POOL_POCKETS[k].x, dy = b.y - POOL_POCKETS[k].y;
        float rr = POOL_POCKETS[k].r - 0.6f;
        if (dx * dx + dy * dy < rr * rr) { pocketed(app, i, (int)k); break; }
      }
    }
    for (int i = 0; i < 16; i++)
      if (sink[i].active) { sink[i].t += dt; if (sink[i].t > 0.42f) sink[i].active = false; }
    for (int i = 0; i < 6; i++) if (pocketFlash[i]) pocketFlash[i]--;
    if (bankFlash) bankFlash--;

    // ---- lit pocket rotates ----
    if (now >= litChangeAt) {
      litPocket = (uint8_t)((litPocket + 1 + (now / 7) % 5) % 6);
      litChangeAt = now + 7000;
    }
    // ---- re-rack when the table is clear and the cue ball is out of the way ----
    if (rerackPending) {
      bool clear = true;
      for (int i = 0; i < 16; i++) if (sink[i].active) clear = false;
      Ball *c = cueIdx >= 0 && p.balls[cueIdx].alive ? &p.balls[cueIdx] : nullptr;
      if (c && c->y > POOL_RACK_Y - 60 && c->y < POOL_RACK_Y + 16 && fabsf(c->x - POOL_RACK_X) < 50) clear = false;
      if (clear) {
        rerackPending = false;
        rackNo++;
        rack(app);
        app.sound(S_CUSHION, 0.6f);
        app.sound(S_CLACK, 0.5f, 60);
        app.sound(S_CLACK, 0.4f, 110);
      }
    }
  }

  void fill(App &app, FrameSnap &s) override {
    Physics &p = app.phys;
    uint32_t now = app.now();
    s.nBalls = 0;
    for (int i = 0; i < p.nBalls; i++) {
      const Ball &b = p.balls[i];
      if (!b.alive) continue;
      BallDraw &d = s.balls[s.nBalls++];
      d.x = b.x; d.y = b.y; d.z = b.r; d.r = b.r;
      memcpy(d.rot, b.rot, sizeof(d.rot));
      d.style = b.kind; d.num = b.num;
      d.fade = 255; d.shrink = 255; d.shadow = true;
    }
    for (int i = 0; i < 16; i++) {
      if (!sink[i].active) continue;
      const Sinker &k = sink[i];
      float u = clampf(k.t / 0.42f, 0, 1);
      float m = smooth01(u * 2.2f);
      BallDraw &d = s.balls[s.nBalls++];
      d.x = lerpf(k.x, k.tx, m); d.y = lerpf(k.y, k.ty, m);
      d.r = BR; d.z = BR - u * BR * 1.6f;
      memcpy(d.rot, k.rot, sizeof(d.rot));
      d.style = k.style; d.num = k.num;
      d.fade = (uint8_t)(255 * (1 - smooth01((u - 0.25f) / 0.75f)));
      d.shrink = (uint8_t)(255 * (1 - 0.35f * u));
      d.shadow = u < 0.4f;
    }
    s.nFlips = (uint8_t)p.nFlip;
    for (int i = 0; i < p.nFlip; i++) {
      const Flipper &f = p.flip[i];
      s.flips[i] = {f.px, f.py, f.len, f.r0, f.r1, f.ang};
    }
    // lamps
    s.nLamps = 11;
    memset(s.lamp, 0, sizeof(s.lamp));
    s.lamp[POOL_L_SHOOT_AGAIN] = app.extraBalls ? (((now / 250) & 1) ? 255 : 90) : 0;
    for (int k = 0; k < 4; k++) s.lamp[POOL_L_X2 + k] = combo >= k + 2 ? 255 : (combo == k + 1 ? (((now / 150) & 1) ? 200 : 40) : 0);
    s.lamp[POOL_L_BANK] = bankFlash ? (((bankFlash / 6) & 1) ? 255 : 60) : 0;
    for (int k = 0; k < 5; k++) s.lamp[POOL_L_RACK1 + k] = (racksCleared % 6) > k ? 230 : 0;
    // pocket rings
    s.nGlows = 0;
    for (int k = 0; k < 6; k++) {
      GlowDraw &g = s.glows[s.nGlows];
      g.x = POOL_POCKETS[k].x; g.y = POOL_POCKETS[k].y; g.r = POOL_POCKETS[k].r + 1.5f; g.ring = true;
      if (pocketFlash[k]) {
        g.cr = 255; g.cg = 240; g.cb = 200; g.inten = (uint8_t)clampi(pocketFlash[k] * 6, 0, 255);
        s.nGlows++;
      } else if (k == litPocket) {
        float ph = 0.55f + 0.45f * sinf(now * 0.008f);
        g.cr = 255; g.cg = 170; g.cb = 40; g.inten = (uint8_t)(200 * ph);
        s.nGlows++;
      }
    }
    // camera follows the cue ball
    const Ball *cue = cueIdx >= 0 && p.balls[cueIdx].alive ? &p.balls[cueIdx] : nullptr;
    s.camHas = cue != nullptr;
    s.camX = cue ? cue->x : 120; s.camY = cue ? cue->y : 400; s.camVY = cue ? cue->vy : 0;
    s.showPlunger = true;
    s.plungerX = POOL_LANE_X; s.plungerY = POOL_PLUNGER_Y; s.plunger = pull;
    s.ballSave = leftLane && now < saveUntil && cue && !inLane;
    int left = 0;
    for (int i = 0; i < p.nBalls; i++) if (p.balls[i].alive && i != cueIdx) left++;
    snprintf(s.info, sizeof(s.info), "BALL %d  RACK %d", s.ball, rackNo);
    if (combo >= 2) snprintf(s.info2, sizeof(s.info2), "COMBO x%d", combo > 5 ? 5 : combo);
    else snprintf(s.info2, sizeof(s.info2), "%d LEFT", left);
  }

  bool lampInfo(int i, LampDef &out) const override {
    if (i < 0 || i >= (int)(sizeof(POOL_LAMPS) / sizeof(POOL_LAMPS[0]))) return false;
    memcpy(&out, &POOL_LAMPS[i], sizeof(out));
    return true;
  }

 private:
  int cueIdx = -1;
  bool inLane = true, leftLane = false;
  float pull = 0;
  uint32_t saveUntil = 0, serveAt = 0, litChangeAt = 0;
  int rackNo = 1, racksCleared = 0, combo = 0;
  uint8_t litPocket = 0;
  bool rerackPending = false;
  uint8_t objState[18];
  Sinker sink[16];
  uint8_t pocketFlash[6];
  uint16_t bankFlash = 0;
  Rng rng;

  // the cue ball is the steel pinball: ~1.7x an object ball, so breaks scatter
  static void setupCue(Ball &b) { b.kind = BS_CUE; b.num = 0; b.mass = 1.7f; }

  void serveCue(App &app) {
    Physics &p = app.phys;
    if (cueIdx >= 0 && p.balls[cueIdx].alive) return;
    cueIdx = p.addBall(POOL_LANE_X, LANE_REST_Y, BR, true);
    if (cueIdx < 0) return;
    setupCue(p.balls[cueIdx]);
    leftLane = false;
    combo = 0;
    app.sound(S_WOOD, 0.35f);
  }

  void rack(App &app) {
    Physics &p = app.phys;
    rng.s ^= app.now() * 2654435761u + 0x51ED27u;
    // standard 8-ball rack: 1 at the apex, 8 in the middle, mixed back corners
    uint8_t order[15];
    uint8_t others[13];
    int n = 0;
    for (int v = 2; v <= 15; v++) if (v != 8) others[n++] = (uint8_t)v;
    for (int i = n - 1; i > 0; i--) { int j = (int)(rng.next() % (uint32_t)(i + 1)); uint8_t t = others[i]; others[i] = others[j]; others[j] = t; }
    int oi = 0;
    for (int k = 0; k < 15; k++) order[k] = 0;
    order[0] = 1;
    order[4] = 8;  // row 2 middle (slots: row0:0, row1:1-2, row2:3-5, row3:6-9, row4:10-14)
    for (int k = 1; k < 15; k++) if (!order[k]) order[k] = others[oi++];
    // back corners: one solid, one stripe
    bool s10 = order[10] >= 9, s14 = order[14] >= 9;
    if (s10 == s14) {
      for (int k = 6; k < 14; k++) {
        if (k == 4) continue;
        if ((order[k] >= 9) != s10 && order[k] != 8) { uint8_t t = order[k]; order[k] = order[14]; order[14] = t; break; }
      }
    }
    const float d = BR * 2 + 0.25f, dy = d * 0.8660254f;
    int slot = 0;
    for (int row = 0; row < 5; row++)
      for (int j = 0; j <= row; j++) {
        float x = POOL_RACK_X + (j - row * 0.5f) * d;
        float y = POOL_RACK_Y - row * dy;
        int bi = p.addBall(x, y, BR, false);
        if (bi < 0) continue;
        Ball &b = p.balls[bi];
        b.kind = BS_POOL; b.num = order[slot++];
        b.sleeping = true;
        // random spin orientation so the numbers face every which way
        float a = rng.range(0, 6.28f), c = cosf(a), s = sinf(a);
        float rot[9] = {c, -s, 0, s, c, 0, 0, 0, 1};
        float a2 = rng.range(-1.2f, 1.2f), c2 = cosf(a2), s2 = sinf(a2);
        float rx[9] = {1, 0, 0, 0, c2, -s2, 0, s2, c2};
        for (int r = 0; r < 3; r++)
          for (int k = 0; k < 3; k++)
            b.rot[r * 3 + k] = rot[r * 3 + 0] * rx[0 * 3 + k] + rot[r * 3 + 1] * rx[1 * 3 + k] + rot[r * 3 + 2] * rx[2 * 3 + k];
        objState[bi] = 0;
      }
  }

  Sinker *newSinker() {
    for (int i = 0; i < 16; i++) if (!sink[i].active) return &sink[i];
    return &sink[0];
  }

  void pocketed(App &app, int bi, int pk) {
    Physics &p = app.phys;
    Ball &b = p.balls[bi];
    Sinker *s = newSinker();
    s->active = true; s->x = b.x; s->y = b.y;
    s->tx = POOL_POCKETS[pk].x; s->ty = POOL_POCKETS[pk].y; s->t = 0;
    s->style = b.kind; s->num = b.num;
    memcpy(s->rot, b.rot, sizeof(s->rot));
    float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
    b.alive = false;
    pocketFlash[pk] = 40;
    app.sound(S_POCKET, clampf(0.45f + sp / 1600.0f, 0.4f, 1.0f));
    app.rumble(0.45f, 1.0f);
    if (bi == cueIdx) {
      cueIdx = -1;
      combo = 0;
      app.message("SCRATCH", "RELAUNCH", 1400, 1);
      serveAt = app.now() + 900;
      return;
    }
    award(app, b, pk, false);
  }

  void drained(App &app, int bi) {
    Physics &p = app.phys;
    Ball &b = p.balls[bi];
    b.alive = false;
    if (bi == cueIdx) {
      cueIdx = -1;
      if (app.now() < saveUntil) {
        app.message("BALL SAVED", "", 1400, 1);
        app.sound(S_JINGLE_SHORT, 0.8f);
        serveAt = app.now() + 700;
        return;
      }
      app.sound(S_DRAIN, 1.0f);
      app.rumble(1.0f, 2.0f);
      app.shake(0, 1.5f);
      combo = 0;
      app.ballLost();
      if (app.scene == SC_PLAY) serveAt = app.now() + 1300;
      return;
    }
    app.sound(S_DRAIN, 0.55f);
    award(app, b, -1, true);
  }

  void award(App &app, const Ball &b, int pk, bool viaDrain) {
    Physics &p = app.phys;
    int bi = (int)(&b - p.balls);
    combo++;
    int mult = combo > 5 ? 5 : combo;
    uint32_t base = 1000 + b.num * 100;
    const char *title = "POCKETED";
    if (viaDrain) title = "DOWN THE DRAIN";
    if (pk == litPocket) { base *= 3; title = "CALLED POCKET"; }
    if (bi >= 0 && bi < 18 && (objState[bi] & 2)) { base += 5000; title = "BANK SHOT"; bankFlash = 90; }
    int left = 0;
    for (int i = 0; i < p.nBalls; i++) if (p.balls[i].alive && i != cueIdx) left++;
    if (b.num == 8 && left == 0) { base += 50000; title = "8 BALL LAST"; }
    uint32_t pts = base * (uint32_t)mult;
    app.addScore(pts);
    char l1[24], l2[24];
    if (mult >= 2) snprintf(l1, sizeof(l1), "%s x%d", mult >= 3 ? "COMBO" : title, mult);
    else snprintf(l1, sizeof(l1), "%s", title);
    snprintf(l2, sizeof(l2), "%d BALL\n+%lu", b.num, (unsigned long)pts);
    app.message(l1, l2, 1500, mult >= 3 ? 2 : 0);
    app.sound(mult >= 3 ? S_JINGLE_AWARD : S_JINGLE_SHORT, 0.7f, 80);
    if (left == 0) {
      racksCleared++;
      uint32_t bonus = 25000u * (uint32_t)rackNo;
      app.addScore(bonus);
      char m2[24];
      snprintf(m2, sizeof(m2), "BONUS %lu", (unsigned long)bonus);
      app.message("RACK CLEARED", m2, 2600, 2);
      app.sound(S_JINGLE_BIG, 0.9f, 200);
      app.sound(S_KNOCKER, 1.0f, 150);
      app.rumble(1.0f, 2.5f);
      if (racksCleared % 3 == 0) {
        app.extraBalls++;
        app.message("EXTRA BALL", "", 2400, 2);
        app.sound(S_KNOCKER, 1.0f, 900);
      }
      rerackPending = true;
    }
  }
};

}  // namespace

Table *makePoolTable() { return new PoolTable(); }
