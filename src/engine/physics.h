#pragma once
// PINMANTIS physics: fixed-step 2D table physics with a height channel.
// Units: world pixels (deck image pixels), seconds. +y runs down the table
// toward the player; gravity (table slope) pulls toward +y.
#include <stdint.h>
#include "mathx.h"
#include "table_data.h"

enum Mat : uint8_t {
  M_CUSHION = 0, M_RAIL, M_METAL, M_RUBBER, M_SLING, M_GATE, M_POST, M_COUNT
};
enum : uint8_t { F_ONEWAY = 1, F_DISABLED = 2 };

struct MatProps {
  float e;         // restitution
  float friction;  // tangential (Coulomb-ish)
  float kick;      // active kick speed (slings), px/s
};

struct Collider {
  float ax, ay, bx, by, rad;
  float dx, dy, invL2, nx, ny;  // nx,ny = one-way normal
  uint8_t mat, flags;
  uint8_t flash;                // render/lamp feedback
};

struct Ball {
  float x, y, z, vx, vy, r;
  float mass;        // relative mass (1 = object ball)
  float rot[9];      // orientation (local->world), for rendering spin
  bool alive;
  bool gravity;
  bool sleeping;
  uint8_t kind;      // table-defined visual kind
  uint8_t num;       // number (pool), etc.
  uint8_t lastFlipper;   // 0 none, else flipper index+1 (recent contact)
  int16_t tag;       // table-defined
};

struct Flipper {
  float px, py, len, r0, r1;
  float rest, up;    // radians
  float ang, omega;
  bool pressed;
  bool moving() const { return omega > 3.0f || omega < -3.0f; }
};

enum EvType : uint8_t { EV_WALL = 0, EV_BALLBALL, EV_FLIPPER, EV_KICK };
struct PhysEvent {
  uint8_t type, mat;
  int8_t a, b;       // ball indices (b = flipper index for EV_FLIPPER, collider for walls via idx)
  int16_t idx;
  float impulse;     // px/s of velocity change
  float x, y;
  bool flipperActive;
};

#define PHYS_MAX_BALLS 18
#define PHYS_MAX_COLL 256
#define PHYS_MAX_EVENTS 48
#define PHYS_CELL 16

class Physics {
 public:
  void reset(int worldW, int worldH);
  int addCollider(const ColliderDef &d);
  void loadColliders(const ColliderDef *defs, int n);
  void buildGrid();
  int addFlipper(const FlipperDef &d);
  int addBall(float x, float y, float r, bool gravity);

  void step(float dt);

  // tuning
  float gravity = 420.0f;            // px/s^2 along +y (rolling, ~6.5 deg)
  float rollDecel = 14.0f;           // rolling resistance, gravity balls
  float rollDecelFree = 52.0f;       // rolling resistance, no-gravity balls (felt)
  float ballBallE = 0.94f;
  float maxSpeed = 2700.0f;
  float nudgeVX = 0, nudgeVY = 0;    // pending nudge impulse (applied next step)

  MatProps mats[M_COUNT];

  Collider coll[PHYS_MAX_COLL];
  int nColl = 0;
  Ball balls[PHYS_MAX_BALLS];
  int nBalls = 0;
  Flipper flip[4];
  int nFlip = 0;

  PhysEvent events[PHYS_MAX_EVENTS];
  int nEvents = 0;

  int worldW = 240, worldH = 480;

 private:
  void stepOnce(float dt);
  void collideStatic(int bi);
  void collideFlipper(int bi, int fi);
  void collideBalls();
  void integrateSpin(Ball &b, float dt);
  void emit(uint8_t type, uint8_t mat, int a, int b, int idx, float imp, float x, float y, bool fa = false);

  // spatial grid (CSR)
  int gw = 0, gh = 0;
  uint16_t *cellStart = nullptr;  // gw*gh+1
  uint16_t *cellItems = nullptr;
  int cellItemsCap = 0;
  uint16_t stamp[PHYS_MAX_COLL];
  uint16_t stampId = 1;
};
