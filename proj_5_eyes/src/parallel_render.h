#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <math.h>
#include <stdint.h>

namespace gfx {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float satf(float x) {
  return (x < 0.0f) ? 0.0f : ((x > 1.0f) ? 1.0f : x);
}

inline float clampf(float x, float lo, float hi) {
  return (x < lo) ? lo : ((x > hi) ? hi : x);
}

inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

inline float sstepf(float e0, float e1, float x) {
  float t = satf((x - e0) / (e1 - e0));
  return t * t * (3.0f - 2.0f * t);
}

inline float wrapPi(float a) {
  a = fmodf(a + kPi, kTwoPi);
  if (a < 0.0f) a += kTwoPi;
  return a - kPi;
}

inline float randRange(float lo, float hi) {
  return lo + (hi - lo) * ((float)random(0, 10001) / 10000.0f);
}

// Pack 0..1 RGB into byte-swapped RGB565 matching LovyanGFX 16-bit sprite buffer
inline uint16_t packRGB565Swap(float r, float g, float b) {
  int R = (int)(satf(r) * 31.0f + 0.5f);
  int G = (int)(satf(g) * 63.0f + 0.5f);
  int B = (int)(satf(b) * 31.0f + 0.5f);
  uint16_t o = (uint16_t)((R << 11) | (G << 5) | B);
  return (uint16_t)((o >> 8) | (o << 8));
}

struct RGB {
  float r, g, b;
};

inline RGB rgb255(int r, int g, int b) {
  return {r * (1.0f / 255.0f), g * (1.0f / 255.0f), b * (1.0f / 255.0f)};
}

inline RGB mixRGB(RGB a, RGB b, float t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

inline RGB scaleRGB(RGB a, float s) { return {a.r * s, a.g * s, a.b * s}; }

inline RGB addRGB(RGB a, float s) { return {a.r + s, a.g + s, a.b + s}; }

// Precomputed horizontal chord bounds for 240x240 round display (r = 120)
class RoundChordLUT {
public:
  int16_t x0[240];
  int16_t x1[240];

  RoundChordLUT() {
    for (int y = 0; y < 240; ++y) {
      float dy = (y + 0.5f) - 120.0f;
      float rem = 120.0f * 120.0f - dy * dy;
      if (rem <= 0.0f) {
        x0[y] = 120;
        x1[y] = 119;
      } else {
        float dx = sqrtf(rem);
        int a = (int)floorf(120.0f - dx);
        int b = (int)ceilf(120.0f + dx);
        if (a < 0) a = 0;
        if (b > 239) b = 239;
        x0[y] = (int16_t)a;
        x1[y] = (int16_t)b;
      }
    }
  }
};

inline const RoundChordLUT &roundLUT() {
  static RoundChordLUT lut;
  return lut;
}

// Dual-core row-range dispatcher: Core 0 renders first half, Core 1 renders second half.
using RowRangeFn = void (*)(int yStart, int yEnd, void *ctx);

class ParallelRenderer {
public:
  static ParallelRenderer &instance() {
    static ParallelRenderer inst;
    return inst;
  }

  void begin() {
    if (initialized_) return;
    startSem_ = xSemaphoreCreateBinary();
    doneSem_ = xSemaphoreCreateBinary();
    xTaskCreatePinnedToCore(workerEntry, "eye_c0", 6144, this, 2, &task_, 0);
    initialized_ = true;
  }

  void run(int yStart, int yEnd, RowRangeFn fn, void *ctx) {
    if (yStart >= yEnd) return;
    if (!initialized_ || (yEnd - yStart) < 16) {
      fn(yStart, yEnd, ctx);
      return;
    }
    int yMid = (yStart + yEnd) >> 1;
    jobFn_ = fn;
    jobCtx_ = ctx;
    jobY0_ = yStart;
    jobY1_ = yMid;
    xSemaphoreGive(startSem_);

    // Core 1 runs the second half concurrently
    fn(yMid, yEnd, ctx);

    // Wait for Core 0 to finish first half
    xSemaphoreTake(doneSem_, portMAX_DELAY);
  }

private:
  bool initialized_ = false;
  SemaphoreHandle_t startSem_ = nullptr;
  SemaphoreHandle_t doneSem_ = nullptr;
  TaskHandle_t task_ = nullptr;

  volatile RowRangeFn jobFn_ = nullptr;
  void *volatile jobCtx_ = nullptr;
  volatile int jobY0_ = 0;
  volatile int jobY1_ = 0;

  static void workerEntry(void *arg) {
    auto *self = static_cast<ParallelRenderer *>(arg);
    for (;;) {
      xSemaphoreTake(self->startSem_, portMAX_DELAY);
      if (self->jobFn_) {
        self->jobFn_(self->jobY0_, self->jobY1_, self->jobCtx_);
      }
      xSemaphoreGive(self->doneSem_);
    }
  }
};

} // namespace gfx
