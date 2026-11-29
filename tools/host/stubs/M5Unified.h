// Minimal compile-only stub of the M5Unified/M5GFX API used by src/main.cpp.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef void *SemaphoreHandle_t;
#define portMAX_DELAY 0xffffffff
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return nullptr; }
inline int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return 1; }
inline int xSemaphoreGive(SemaphoreHandle_t) { return 1; }
inline void vTaskDelay(uint32_t) {}
inline int xTaskCreatePinnedToCore(void (*)(void *), const char *, uint32_t, void *, int, void *, int) { return 1; }
inline uint32_t millis() { return 0; }
inline uint32_t micros() { return 0; }
#define TFT_BLACK 0
namespace lgfx { struct swap565_t { uint8_t a, b; }; }
struct M5Canvas {
  M5Canvas() {}
  void setPsram(bool) {}
  void setColorDepth(int) {}
  void *createSprite(int, int) { return this; }
  bool drawJpg(const uint8_t *, uint32_t, int, int) { return true; }
  void *getBuffer() { return nullptr; }
  void deleteSprite() {}
};
struct Display_ {
  void setRotation(int) {}
  void fillScreen(int) {}
  void startWrite() {}
  void endWrite() {}
  void waitDMA() {}
  template <typename T> void pushImageDMA(int32_t, int32_t, int32_t, int32_t, const T *) {}
};
struct TouchDetail { int x, y; bool isPressed() const { return true; } };
struct Touch_ { int getCount() { return 0; } TouchDetail getDetail(int) { return {0, 0}; } };
struct Btn_ { bool isPressed() { return false; } };
struct Imu_ { bool getAccel(float *, float *, float *) { return false; } };
struct Speaker_ {
  void begin() {}
  void setVolume(uint8_t) {}
  size_t isPlaying(uint8_t) { return 0; }
  bool playRaw(const int16_t *, size_t, uint32_t, bool, uint32_t, int, bool) { return true; }
};
struct Power_ { void setVibration(uint8_t) {} };
struct Cfg { bool internal_imu, internal_mic, internal_spk; };
struct M5_ {
  Cfg config() { return Cfg(); }
  void begin(Cfg) {}
  void update() {}
  Display_ Display; Touch_ Touch; Btn_ BtnA, BtnB, BtnC; Imu_ Imu; Speaker_ Speaker; Power_ Power;
};
extern M5_ M5;
