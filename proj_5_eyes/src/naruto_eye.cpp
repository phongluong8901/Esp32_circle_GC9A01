#include "naruto_eye.h"
#include "parallel_render.h"
#include <Arduino.h>
#include <math.h>
#include <string.h>

using namespace gfx;

namespace {
constexpr float kIrisR = 120.0f;
constexpr float kInvR = 1.0f / kIrisR;
constexpr float kInvPx = kIrisR;

inline float ringM(float r, float rr, float w) {
  return satf(0.5f - (fabsf(r - rr) - w) * kInvPx);
}

inline float diskM(float r, float rr) {
  return satf(0.5f - (r - rr) * kInvPx);
}

inline float tomoeM(float u, float v, float r, float th, int n, float ringR,
                    float headR, float rot) {
  float m = 0.0f;
  const float step = kTwoPi / (float)n;
  for (int k = 0; k < n; ++k) {
    float a = rot + step * (float)k;
    float hx = ringR * cosf(a);
    float hy = ringR * sinf(a);
    float du = u - hx, dv = v - hy;
    float dh = sqrtf(du * du + dv * dv) - headR;
    float phi = wrapPi(a - th);
    float dt = 1.0f;
    if (phi > 0.0f && phi < 0.95f) {
      float q = phi * (1.0f / 0.95f);
      float rc = ringR + headR * 1.05f * powf(q, 0.85f);
      float w = headR * powf(1.0f - q, 1.15f);
      dt = fabsf(r - rc) - w;
    }
    float d = fminf(dh, dt);
    float mk = satf(0.5f - d * kInvPx);
    if (mk > m) m = mk;
  }
  return m;
}

inline float bladesM(float r, float th, int nb, float curve, float r0, float r1,
                     float wmax, bool petal, float rot) {
  if (r < r0 - 0.025f || r > r1 + 0.025f) return 0.0f;
  float psi = th - rot + curve * r;
  float delta = fabsf(wrapPi((float)nb * psi)) / (float)nb;
  float q = satf((r - r0) / (r1 - r0));
  float hw;
  if (!petal) {
    hw = wmax * (kPi / (float)nb) * (1.0f - powf(q, 1.6f));
  } else {
    float s = fmaxf(0.0f, sinf(kPi * q));
    hw = wmax * (kPi / (float)nb) * powf(s, 0.7f);
  }
  float dAng = (delta - hw) * fmaxf(r, 0.05f);
  float dRad = fmaxf(r0 - r, r - r1);
  return satf(0.5f - fmaxf(dAng, dRad) * kInvPx);
}

inline bool shouldSpin(int var) {
  // Sharingan, Mangekyou, Rinne Sharingan, Tenseigan spin smoothly;
  // Sage Mode toad bar and Kurama vertical slit stay upright!
  return (var <= 8 || var == 10 || var == 12);
}
} // namespace

NarutoEye::NarutoEye(LGFX_Sprite &canvas) : canvas_(canvas), irisTex_() {}

void NarutoEye::begin() {
  irisTex_.setPsram(true);
  irisTex_.setColorDepth(16);
  texReady_ = irisTex_.createSprite(240, 240);
  if (!texReady_) {
    Serial.println("[ERR] NarutoEye PSRAM sprite alloc failed!");
  }
  bakedVar_ = -1;
  type_ = NarutoEyeType::SHARINGAN_3;
  autoMode_ = true;
  autoPause_ = 0.0f;
  eyeTimer_ = 0.0f;
  rotDeg_ = 0.0f;
  spinBoost_ = 160.0f;
  pulseTime_ = 0.0f;
  lx_ = ly_ = lxTgt_ = lyTgt_ = 0.0f;
  blinkTimer_ = 2.6f;
  blinkPhase_ = -1.0f;
}

void NarutoEye::setEye(NarutoEyeType t, bool fromUser) {
  type_ = (NarutoEyeType)((uint8_t)t % (uint8_t)NarutoEyeType::COUNT);
  eyeTimer_ = 0.0f;
  triggerSpinBurst();
  blinkPhase_ = 0.0f;
  if (fromUser) autoPause_ = 14.0f;
}

void NarutoEye::nextEye(bool fromUser) {
  setEye((NarutoEyeType)(((uint8_t)type_ + 1) % (uint8_t)NarutoEyeType::COUNT),
         fromUser);
}

void NarutoEye::prevEye(bool fromUser) {
  uint8_t cnt = (uint8_t)NarutoEyeType::COUNT;
  setEye((NarutoEyeType)(((uint8_t)type_ + cnt - 1) % cnt), fromUser);
}

void NarutoEye::triggerSpinBurst() { spinBoost_ = 360.0f; }

void NarutoEye::setLookTargetFromTouch(int tx, int ty) {
  touchLookActive_ = true;
  touchLookHold_ = 0.65f;
  lxTgt_ = clampf(((float)tx - 120.0f) * 0.14f, -14.0f, 14.0f);
  lyTgt_ = clampf(((float)ty - 120.0f) * 0.14f, -14.0f, 14.0f);
}

void NarutoEye::update(float dt) {
  pulseTime_ += dt;

  if (touchLookActive_) {
    touchLookHold_ -= dt;
    if (touchLookHold_ <= 0.0f) touchLookActive_ = false;
  }

  // Smooth fast rotation (deg/sec) + dramatic spin burst on switch/tap
  spinBoost_ *= powf(0.08f, dt);
  if (shouldSpin((int)type_)) {
    rotDeg_ += (38.0f + spinBoost_) * dt;
    if (rotDeg_ >= 360.0f) rotDeg_ -= 360.0f;
  } else {
    rotDeg_ = 0.0f;
  }

  if (autoMode_ && !touchLookActive_) {
    if (autoPause_ > 0.0f) {
      autoPause_ -= dt;
    } else {
      eyeTimer_ += dt;
      if (eyeTimer_ >= 5.5f) {
        eyeTimer_ = 0.0f;
        nextEye(false);
      }
    }
  }

  if (!touchLookActive_) {
    saccadeTimer_ -= dt;
    if (saccadeTimer_ <= 0.0f) {
      saccadeTimer_ = randRange(1.2f, 2.8f);
      if (random(0, 100) < 35) {
        lxTgt_ = 0.0f;
        lyTgt_ = 0.0f;
      } else {
        lxTgt_ = randRange(-12.0f, 12.0f);
        lyTgt_ = randRange(-12.0f, 12.0f);
      }
    }
  }

  float kg = clampf(dt * 12.0f, 0.0f, 1.0f);
  lx_ = lerpf(lx_, lxTgt_, kg);
  ly_ = lerpf(ly_, lyTgt_, kg);

  if (blinkPhase_ >= 0.0f) {
    blinkPhase_ += dt / 0.15f;
    if (blinkPhase_ >= 1.0f) {
      blinkPhase_ = -1.0f;
      if (doubleBlink_) {
        doubleBlink_ = false;
        blinkTimer_ = 0.09f;
      } else {
        blinkTimer_ = randRange(2.8f, 5.5f);
      }
    }
  } else {
    blinkTimer_ -= dt;
    if (blinkTimer_ <= 0.0f) {
      blinkPhase_ = 0.0f;
      doubleBlink_ = (random(0, 100) < 16);
    }
  }
}

void NarutoEye::bakeRows(int yStart, int yEnd, void *ctx) {
  const auto &P = *static_cast<const BakeParams *>(ctx);
  const int var = P.var;

  RGB ci = rgb255(242, 32, 38);
  RGB co = rgb255(120, 0, 10);
  RGB pcol = rgb255(10, 0, 2);
  RGB lcol = {1.0f, 1.0f, 1.0f};
  float pupilR = 0.14f;
  float limbalK = 0.85f;
  int pupilKind = 0;

  if (var == 9) { // Rinnegan
    ci = rgb255(222, 206, 248);
    co = rgb255(142, 114, 196);
    pupilR = 0.065f;
    pcol = rgb255(60, 36, 96);
    limbalK = 0.62f;
  } else if (var == 10) { // Rinne Sharingan
    pupilR = 0.075f;
  } else if (var == 11) { // Byakugan
    ci = rgb255(242, 240, 250);
    co = rgb255(192, 188, 220);
    pupilR = 0.0f;
    pcol = rgb255(142, 136, 172);
    limbalK = 0.42f;
  } else if (var == 12) { // Tenseigan
    ci = rgb255(142, 222, 255);
    co = rgb255(18, 76, 195);
    lcol = rgb255(222, 248, 255);
    pupilR = 0.055f;
    limbalK = 0.72f;
  } else if (var == 13) { // Sage Mode
    ci = rgb255(255, 220, 82);
    co = rgb255(195, 108, 16);
    pupilKind = 1;
  } else if (var == 14) { // Kurama
    ci = rgb255(255, 200, 62);
    co = rgb255(205, 42, 8);
    pupilKind = 2;
  }

  for (int y = yStart; y < yEnd; ++y) {
    uint16_t *row = P.buf + y * 240;
    const float v = ((y + 0.5f) - 120.0f) * kInvR;
    const float v2 = v * v;

    for (int x = 0; x < 240; ++x) {
      const float u = ((x + 0.5f) - 120.0f) * kInvR;
      const float r = sqrtf(u * u + v2);
      if (r >= 1.02f) {
        row[x] = 0;
        continue;
      }

      const float th = atan2f(v, u);
      RGB iris = mixRGB(ci, co, sstepf(0.0f, 0.96f, r));
      float fib = 1.0f + 0.09f * sinf(th * 43.0f + 3.0f * sinf(th * 7.0f)) *
                             satf((r - pupilR) * 5.0f);
      float limb = 1.0f - limbalK * sstepf(0.84f, 1.00f, r);
      iris = scaleRGB(iris, fib * limb);

      float pat = 0.0f;
      float light = 0.0f;

      if (var <= 2) {
        pat = fmaxf(ringM(r, 0.55f, 0.010f) * 0.85f,
                    tomoeM(u, v, r, th, var + 1, 0.55f, 0.125f, 0.0f));
      } else if (var == 3) {
        pat = fmaxf(diskM(r, 0.28f),
                    bladesM(r, th, 3, 2.4f, 0.20f, 0.88f, 0.62f, false, 0.0f));
      } else if (var == 4) {
        pat = fmaxf(bladesM(r, th, 3, 1.3f, 0.28f, 0.90f, 0.55f, true, 0.0f),
                    ringM(r, 0.29f, 0.032f));
      } else if (var == 5) {
        float p = bladesM(r, th, 3, 1.3f, 0.28f, 0.90f, 0.60f, true, 0.0f);
        float pin = bladesM(r, th, 3, 1.3f, 0.34f, 0.80f, 0.22f, true, 0.0f);
        float b2 = bladesM(r, th, 3, 2.6f, 0.28f, 0.85f, 0.30f, false,
                           kPi / 3.0f);
        pat = fmaxf(fmaxf(p * (1.0f - pin), b2), ringM(r, 0.29f, 0.032f));
      } else if (var == 6) {
        pat = fmaxf(bladesM(r, th, 3, 4.2f, 0.25f, 0.89f, 0.42f, false, 0.0f),
                    ringM(r, 0.26f, 0.032f));
      } else if (var == 7) {
        pat = fmaxf(diskM(r, 0.25f),
                    bladesM(r, th, 4, 2.2f, 0.20f, 0.88f, 0.55f, false, 0.0f));
      } else if (var == 8) {
        float m = 0.0f;
        float rCut = satf((r - 0.26f) * (1.0f / 0.03f));
        for (int k = 0; k < 3; ++k) {
          float x1 = u * P.madC[k] + v * P.madS[k];
          float y1 = -u * P.madS[k] + v * P.madC[k];
          float eo = sqrtf((x1 * (1.0f / 0.86f)) * (x1 * (1.0f / 0.86f)) +
                           (y1 * (1.0f / 0.22f)) * (y1 * (1.0f / 0.22f)));
          float ei = sqrtf((x1 * (1.0f / 0.72f)) * (x1 * (1.0f / 0.72f)) +
                           (y1 * (1.0f / 0.08f)) * (y1 * (1.0f / 0.08f)));
          float mo = satf(0.5f - (eo - 1.0f) * 0.22f * kInvPx);
          float mi = satf(0.5f - (ei - 1.0f) * 0.08f * kInvPx) * rCut;
          float mk = mo * (1.0f - mi);
          if (mk > m) m = mk;
        }
        pat = fmaxf(m, ringM(r, 0.24f, 0.038f));
      } else if (var == 9) {
        float m = 0.0f;
        for (int k = 0; k < 6; ++k) {
          float mk = ringM(r, 0.19f + k * 0.132f, 0.015f);
          if (mk > m) m = mk;
        }
        pat = m;
      } else if (var == 10) {
        static constexpr float kRR[3] = {0.28f, 0.50f, 0.72f};
        float m = ringM(r, 0.88f, 0.012f);
        for (int k = 0; k < 3; ++k) {
          m = fmaxf(m, ringM(r, kRR[k], 0.013f));
          m = fmaxf(m, tomoeM(u, v, r, th, 3, kRR[k], 0.055f, k * 0.6f));
        }
        pat = m;
      } else if (var == 11) {
        pat = ringM(r, 0.52f, 0.008f) * 0.35f;
      } else if (var == 12) {
        light = fmaxf(
            bladesM(r, th, 6, 0.0f, 0.09f, 0.82f, 0.38f, true, 0.0f),
            ringM(r, 0.84f, 0.012f));
      }

      if (pat > 0.005f) iris = mixRGB(iris, pcol, pat);
      if (light > 0.005f) iris = mixRGB(iris, lcol, light);

      float pm = 0.0f;
      if (pupilKind == 0) {
        if (pupilR > 0.0f) pm = diskM(r, pupilR);
      } else if (pupilKind == 1) {
        float dd = fmaxf(fabsf(u) - 0.38f, fabsf(v) - 0.085f);
        pm = satf(0.5f - dd * kInvPx);
      } else {
        float e = sqrtf((u * (1.0f / 0.11f)) * (u * (1.0f / 0.11f)) +
                        (v * (1.0f / 0.66f)) * (v * (1.0f / 0.66f)));
        pm = satf(0.5f - (e - 1.0f) * 0.11f * kInvPx);
      }
      if (pm > 0.005f) iris = mixRGB(iris, {0.02f, 0.0f, 0.0f}, pm);

      row[x] = packRGB565Swap(iris.r, iris.g, iris.b);
    }
  }
}

void NarutoEye::bakeCurrentTexture() {
  if (!texReady_) return;
  uint16_t *buf = static_cast<uint16_t *>(irisTex_.getBuffer());
  if (!buf) return;

  BakeParams P;
  P.buf = buf;
  P.var = (int)type_;
  for (int k = 0; k < 3; ++k) {
    float a = (float)k * (kPi / 3.0f);
    P.madC[k] = cosf(a);
    P.madS[k] = sinf(a);
  }

  ParallelRenderer::instance().run(0, 240, bakeRows, &P);
  bakedVar_ = (int)type_;
}

void NarutoEye::render() {
  if (!texReady_) return;
  if (bakedVar_ != (int)type_) {
    bakeCurrentTexture();
  }

  canvas_.fillScreen(TFT_BLACK);

  // Subtle living breathing zoom + spin-boost pulse (~4ms total via pushRotateZoom!)
  float scale = 1.08f + 0.02f * sinf(pulseTime_ * 2.2f) +
                clampf(spinBoost_ * 0.00018f, 0.0f, 0.06f);
  irisTex_.pushRotateZoom(&canvas_, 120.0f + lx_, 120.0f + ly_, rotDeg_, scale,
                          scale);

  // Fixed glossy cornea specular highlights (light source stays fixed while iris spins!)
  int hx1 = (int)roundf(82.0f + 0.25f * lx_);
  int hy1 = (int)roundf(76.0f + 0.25f * ly_);
  canvas_.fillSmoothCircle(hx1, hy1, 14, canvas_.color565(255, 220, 225));
  canvas_.fillSmoothCircle(hx1 - 2, hy1 - 2, 8, TFT_WHITE);

  int hx2 = (int)roundf(156.0f + 0.25f * lx_);
  int hy2 = (int)roundf(158.0f + 0.25f * ly_);
  canvas_.fillSmoothCircle(hx2, hy2, 5, canvas_.color565(245, 235, 240));

  // Clean black shutter blink
  if (blinkPhase_ >= 0.0f) {
    float blink = sinf(blinkPhase_ * kPi);
    int h = (int)roundf(122.0f * blink);
    if (h > 0) {
      canvas_.fillRect(0, 0, 240, h, TFT_BLACK);
      canvas_.fillRect(0, 240 - h, 240, h, TFT_BLACK);
    }
  }
}
