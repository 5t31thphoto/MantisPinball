#pragma once
// Services the engine needs from the platform (M5 Core2 or the PC harness).
#include <stddef.h>
#include <stdint.h>

namespace plat {
uint32_t ms();
void motor(uint8_t level);                 // vibration motor 0..255
void *bigAlloc(size_t bytes);              // PSRAM on device
// decode an embedded JPEG into native RGB565 (host: loads tools/host/assets/<name>.rgb565)
bool loadImage(const char *name, const uint8_t *jpg, uint32_t len, uint16_t *dst, int w, int h);
bool loadBlob(const char *key, void *buf, size_t len);
void saveBlob(const char *key, const void *buf, size_t len);
void setVolume(uint8_t v);
void setScreenFlip(bool flip);
}  // namespace plat
