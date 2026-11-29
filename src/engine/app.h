#pragma once
// PINMANTIS application: scenes (menu / play / pause / game over), input,
// the table framework, and the frame renderer.
#include <stdint.h>
#include "audio.h"
#include "camera.h"
#include "haptics.h"
#include "physics.h"
#include "render.h"

enum Scene : uint8_t { SC_MENU = 0, SC_LOADING, SC_PLAY, SC_PAUSE, SC_OVER };

#define TABLE_COUNT 8
#define SNAP_GLOWS 16

struct RawTouch { int16_t x, y; bool down; };
struct RawInput {
  RawTouch t[2];
  uint8_t n = 0;
  bool btnA = false, btnB = false, btnC = false;
  bool accelValid = false;
  float ax = 0, ay = 0, az = 0;   // g, screen frame: +x right, +y toward the player
};

struct PlayIn {
  bool left = false, right = false;
  float plunger = 0;       // 0..1 pull
  bool fire = false;       // plunger released this tick
};

struct GlowDraw { float x, y, r; uint8_t cr, cg, cb, inten; bool ring; };

struct FrameSnap {
  uint8_t scene = SC_MENU;
  int8_t tableId = -1;
  uint32_t frameNo = 0;
  // play
  BallDraw balls[PHYS_MAX_BALLS + 4];
  uint8_t nBalls = 0;
  FlipperDraw flips[4];
  uint8_t nFlips = 0;
  uint8_t lamp[24];
  uint8_t nLamps = 0;
  GlowDraw glows[SNAP_GLOWS];
  uint8_t nGlows = 0;
  float camX = 120, camY = 400, camVY = 0;
  bool camHas = false;
  float plungerX = 0, plungerY = 0, plunger = 0;
  bool showPlunger = false;
  float shakeX = 0, shakeY = 0;
  uint32_t score = 0;
  uint8_t ball = 1, ballsTotal = 3;
  char msg1[24] = {0}, msg2[24] = {0};
  uint16_t msgT = 0;
  uint8_t msgStyle = 0;
  char info[26] = {0};
  char info2[26] = {0};
  uint8_t tiltWarn = 0;
  bool tilted = false;
  bool ballSave = false;
  // game over
  uint32_t best = 0;
  bool newBest = false;
  // menu
  float menuScroll = 0;
  int8_t menuPress = -1;
  uint8_t vol = 7, hap = 8;
  bool flip = false;
  uint32_t hi[TABLE_COUNT];
};

class App;

class Table {
 public:
  virtual ~Table() {}
  virtual const char *name() const = 0;
  virtual void load(App &app) = 0;            // geometry, deck image, look, camera limits
  virtual void newGame(App &app) = 0;
  virtual void tick(App &app, float dt, const PlayIn &in) = 0;
  virtual void fill(App &app, FrameSnap &s) = 0;
  virtual bool lampInfo(int i, LampDef &out) const { (void)i; (void)out; return false; }
  SceneLook look;
  DeckRenderer deck;
  CameraRig camCfg;
  float dmdR = 1.0f, dmdG = 0.42f, dmdB = 0.08f;
};

struct Settings {
  uint8_t vol = 7;     // 0..10
  uint8_t hap = 8;     // 0..10
  uint8_t flip = 0;
  uint8_t pad = 0;
};

class App {
 public:
  void init();
  void input(const RawInput &in);   // call whenever fresh input is available
  void step(float dt);              // fixed physics step (1/600 s)
  void snapshot(FrameSnap &s);      // copy visual state (call under the shared lock)

  // services for tables
  void sound(uint8_t id, float amp, uint16_t delayMs = 0) { synth.post(id, amp, 0, delayMs); }
  void rumble(float s, float len = 1.0f) { hap.impact(s, len); }
  void shake(float x, float y) { pendShakeX += x; pendShakeY += y; }
  void message(const char *a, const char *b, uint16_t ms, uint8_t style = 0);
  void addScore(uint32_t pts) { score += pts; }
  void ballLost();                  // called by the table when the drain eats a ball
  void handlePhysEvents(uint8_t rollSurface);
  bool tilted() const { return tiltOn; }
  uint32_t now() const { return nowMs; }

  Physics phys;
  Synth synth;
  Haptics hap;
  Table *table = nullptr;
  int tableId = -1;
  Scene scene = SC_MENU;

  uint32_t score = 0;
  uint8_t ball = 1, ballsTotal = 3, extraBalls = 0;
  Settings settings;
  uint32_t hi[TABLE_COUNT] = {0};

 private:
  void startTable(int id);
  void menuInput(const RawInput &in);
  void playInput(const RawInput &in);
  void overlayInput(const RawInput &in);
  void nudgeDetect(const RawInput &in);
  void saveAll();

  PlayIn pin;
  RawInput prev;
  uint32_t nowMs = 0;
  float simTime = 0;
  // touch tracking
  struct Track { bool active; int16_t x0, y0, x, y; uint8_t mode; };  // mode 0 flipper,1 plunger,2 ui
  Track tr[2] = {};
  bool prevL = false, prevR = false;
  // menu
  float menuScroll = 0, menuVel = 0;
  int8_t menuPress = -1;
  int16_t dragY0 = 0;
  float scroll0 = 0;
  bool dragging = false;
  // messages
  char msg1[24] = {0}, msg2[24] = {0};
  uint32_t msgUntil = 0;
  uint8_t msgStyle = 0;
  // nudge / tilt
  float lpx = 0, lpy = 0, lpz = 1;
  bool accelInit = false;
  uint32_t lastNudge = 0, nudgeTimes[4] = {0};
  uint8_t tiltWarn = 0;
  bool tiltOn = false;
  float pendShakeX = 0, pendShakeY = 0;
  uint32_t overAt = 0;
  bool newBest = false;
  int8_t overBtn = -1;
  uint8_t motorLast = 0;
  bool loadingPending = false;
  int pendingTable = -1;
};

struct TableInfo { const char *name; const char *tag; bool ready; uint16_t accent; };
extern const TableInfo TABLES[TABLE_COUNT];
Table *makeTable(int id);   // tables/registry.cpp

// ---------------- render side ----------------
class FrameRenderer {
 public:
  void begin(const FrameSnap &s, App &app, float dt);    // per frame: camera + DMD
  void strip(Surface &sf, const FrameSnap &s, App &app); // draw one strip
 private:
  void drawPlay(Surface &sf, const FrameSnap &s, Table &t);
  void drawMenu(Surface &sf, const FrameSnap &s, App &app);
  void composeDmd(const FrameSnap &s);
  CameraRig cam;
  int8_t camTable = -2;
  Dmd dmd;
  uint32_t t = 0;
  float lastShakeX = 0, lastShakeY = 0;
  uint16_t thumbs[TABLE_COUNT][40 * 40];
  bool thumbOk[TABLE_COUNT] = {false};
};
