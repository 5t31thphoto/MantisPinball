#pragma once
// Perspective "player's head" camera. Looks down the tilted table from the
// player end, eases toward the ball with a little lag, leans and yaws a few
// degrees toward it, and takes small shakes from impacts and nudges.
#include "mathx.h"

struct CameraRig {
  // lens / placement
  float f = 262.0f;          // focal length in screen px
  float elev = 0.92f;        // radians above the deck plane
  float dist = 300.0f;       // eye distance to focus point
  float cx = 160.0f;         // principal point (screen)
  float cy = 150.0f;
  int vpTop = 32, vpBot = 240;
  // follow limits (focus y range) and behaviour
  float minFy = 150, maxFy = 330;
  float lookAhead = -26.0f;  // look slightly up-table of the ball
  float leanX = 0.22f;       // lateral follow fraction
  float yawK = -0.0011f;     // rad per px of ball offset from centre
  float rollK = 0.0007f;
  float worldW = 240;

  // state
  float fx = 120, fy = 300, vfx = 0, vfy = 0, lead = 0;
  float yaw = 0, roll = 0, elevOff = 0;
  float shakeX = 0, shakeY = 0, shakeVX = 0, shakeVY = 0;

  // derived basis
  V3 C, right, up, fwd;

  void snapTo(float bx, float by);
  void update(float dt, float bx, float by, bool hasBall, float bvy = 0);
  void kick(float sx, float sy) { shakeVX += sx; shakeVY += sy; }
  void build();
  // project world point; returns false if behind camera
  bool project(V3 p, float &sx, float &sy, float &scale) const;
  V3 rayDir(float sx, float sy) const {
    return fwd + right * ((sx - cx) / f) - up * ((sy - cy) / f);
  }
};
