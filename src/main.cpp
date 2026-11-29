// ============================================================
//  PINMANTIS — M5Stack Core2 · Basalt Softworks
//  Device layer: landscape 320x240 (A/B/C below the screen), physics+input on core 0 at
//  600 Hz, rendering on core 1 in 40-row strips with DMA,
//  synthesized audio streamed to the speaker, haptics on the
//  vibration motor, IMU shake = nudge.
// ============================================================
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include "engine/app.h"
#include "engine/plat.h"

// IMU axis mapping into screen space (portrait). Flip a sign here if a
// nudge on your unit pushes the ball the wrong way.
#define IMU_SCREEN_X(ax, ay) (ax)
#define IMU_SCREEN_Y(ax, ay) (-(ay))

static App app;
static FrameRenderer renderer;
static FrameSnap snap;
static SemaphoreHandle_t simLock;
static uint16_t *stripBuf[2];
static const int STRIP_H = 40;
static volatile int8_t pendingRotation = -1;
static Preferences prefs;

namespace plat {
uint32_t ms() { return millis(); }
void motor(uint8_t level) { M5.Power.setVibration(level); }
void *bigAlloc(size_t b) {
  void *p = heap_caps_malloc(b, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = malloc(b);
  if (p) memset(p, 0, b);
  return p;
}
bool loadImage(const char *name, const uint8_t *jpg, uint32_t len, uint16_t *dst, int w, int h) {
  (void)name;
  if (!dst) return false;
  M5Canvas c;
  c.setPsram(true);
  c.setColorDepth(16);
  if (!c.createSprite(w, h)) return false;
  c.drawJpg(jpg, len, 0, 0);
  // 16-bit sprites hold byte-swapped RGB565; the engine works in native order
  const uint16_t *src = (const uint16_t *)c.getBuffer();
  for (int i = 0; i < w * h; i++) dst[i] = __builtin_bswap16(src[i]);
  c.deleteSprite();
  return true;
}
bool loadBlob(const char *key, void *buf, size_t len) {
  prefs.begin("pinmantis", true);
  size_t n = prefs.getBytesLength(key) == len ? prefs.getBytes(key, buf, len) : 0;
  prefs.end();
  return n == len;
}
void saveBlob(const char *key, const void *buf, size_t len) {
  prefs.begin("pinmantis", false);
  prefs.putBytes(key, buf, len);
  prefs.end();
}
void setVolume(uint8_t v) { M5.Speaker.setVolume(v); }
void setScreenFlip(bool f) { pendingRotation = f ? 3 : 1; }
}  // namespace plat

// ---------------- physics + input (core 0) ----------------
static void readInput(RawInput &in) {
  M5.update();
  in = RawInput();
  int n = M5.Touch.getCount();
  for (int i = 0; i < n && in.n < 2; i++) {
    auto d = M5.Touch.getDetail(i);
    if (!d.isPressed()) continue;
    if (d.x < 0 || d.x >= SCR_W || d.y < 0 || d.y >= SCR_H) continue;  // virtual button strip
    in.t[in.n].x = (int16_t)d.x;
    in.t[in.n].y = (int16_t)d.y;
    in.t[in.n].down = true;
    in.n++;
  }
  in.btnA = M5.BtnA.isPressed();
  in.btnB = M5.BtnB.isPressed();
  in.btnC = M5.BtnC.isPressed();
  float ax, ay, az;
  if (M5.Imu.getAccel(&ax, &ay, &az)) {
    in.accelValid = true;
    in.ax = IMU_SCREEN_X(ax, ay);
    in.ay = IMU_SCREEN_Y(ax, ay);
    in.az = az;
  }
}

static void simTask(void *) {
  const float DT = 1.0f / 600.0f;
  uint32_t last = micros(), lastIn = 0;
  float acc = 0;
  RawInput in;
  for (;;) {
    uint32_t now = micros();
    if (now - lastIn >= 4000) {
      readInput(in);
      lastIn = now;
      xSemaphoreTake(simLock, portMAX_DELAY);
      app.input(in);
      xSemaphoreGive(simLock);
    }
    acc += (now - last) * 1e-6f;
    last = now;
    if (acc > 0.05f) acc = 0.05f;   // never spiral after a stall
    if (acc >= DT) {
      xSemaphoreTake(simLock, portMAX_DELAY);
      while (acc >= DT) { app.step(DT); acc -= DT; }
      xSemaphoreGive(simLock);
    }
    vTaskDelay(1);
  }
}

// ---------------- audio (core 0, lower priority) ----------------
static void audioTask(void *) {
  static int16_t buf[3][240];
  int k = 0;
  for (;;) {
    while (M5.Speaker.isPlaying(0) > 1) vTaskDelay(1);
    app.synth.render(buf[k], 240);
    M5.Speaker.playRaw(buf[k], 240, 24000, false, 1, 0, false);
    k = (k + 1) % 3;
  }
}

void setup() {
  auto cfg = M5.config();
  cfg.internal_imu = true;
  cfg.internal_mic = false;
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  M5.Display.fillScreen(TFT_BLACK);
  M5.Speaker.begin();
  M5.Speaker.setVolume(180);

  stripBuf[0] = (uint16_t *)heap_caps_malloc(SCR_W * STRIP_H * 2, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  stripBuf[1] = (uint16_t *)heap_caps_malloc(SCR_W * STRIP_H * 2, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);

  simLock = xSemaphoreCreateMutex();
  app.init();
  if (pendingRotation >= 0) { M5.Display.setRotation(pendingRotation); pendingRotation = -1; }

  xTaskCreatePinnedToCore(simTask, "sim", 10240, nullptr, 5, nullptr, 0);
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 4, nullptr, 0);
}

void loop() {
  static uint32_t lastUs = micros();
  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) * 1e-6f;
  lastUs = nowUs;
  if (pendingRotation >= 0) { M5.Display.setRotation(pendingRotation); pendingRotation = -1; }

  xSemaphoreTake(simLock, portMAX_DELAY);
  app.snapshot(snap);
  xSemaphoreGive(simLock);

  renderer.begin(snap, app, dt);
  M5.Display.startWrite();
  for (int i = 0; i < SCR_H / STRIP_H; i++) {
    uint16_t *b = stripBuf[i & 1];
    Surface sf = {b, i * STRIP_H, STRIP_H};
    renderer.strip(sf, snap, app);
    for (int k = 0; k < SCR_W * STRIP_H; k++) b[k] = __builtin_bswap16(b[k]);
    M5.Display.waitDMA();
    M5.Display.pushImageDMA(0, i * STRIP_H, SCR_W, STRIP_H, (const lgfx::swap565_t *)b);
  }
  M5.Display.waitDMA();
  M5.Display.endWrite();
}
