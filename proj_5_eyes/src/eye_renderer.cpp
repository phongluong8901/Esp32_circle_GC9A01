#include "eye_renderer.h"
#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace {
constexpr float kScreenCx = 120.0f;
constexpr float kScreenCy = 120.0f;
constexpr float kLeftBaseX = 75.0f;
constexpr float kRightBaseX = 165.0f;
constexpr float kBaseY = 120.0f;

constexpr EyeMood kShowcaseOrder[] = {
    EyeMood::EYE_ROLL,   EyeMood::FLY_CHASE,  EyeMood::HAPPY_CURVE,
    EyeMood::CHEERS,     EyeMood::DRUNK,      EyeMood::VOMIT,
    EyeMood::LOVE,       EyeMood::ANGRY,      EyeMood::SAD,
    EyeMood::CRYING,     EyeMood::SUSPICIOUS, EyeMood::CONFUSED,
    EyeMood::SCARED,     EyeMood::FRUSTRATED, EyeMood::WINK,
    EyeMood::SHY,        EyeMood::LAUGH,      EyeMood::COLD,
    EyeMood::THINKING,   EyeMood::SLEEPY,     EyeMood::SURPRISED,
    EyeMood::SCAN_GLITCH, EyeMood::DEAD_KO,
    EyeMood::COOL_SHADES, EyeMood::STARRY,
    EyeMood::MUSIC_EQ,    EyeMood::LOW_BATT,
};
constexpr int kShowcaseCount =
    sizeof(kShowcaseOrder) / sizeof(kShowcaseOrder[0]);

inline float clampf(float v, float lo, float hi) {
  return (v < lo) ? lo : ((v > hi) ? hi : v);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float easeOutCubic(float t) {
  t = clampf(t, 0.0f, 1.0f);
  float u = 1.0f - t;
  return 1.0f - u * u * u;
}
inline float easeInOutSine(float t) {
  t = clampf(t, 0.0f, 1.0f);
  return 0.5f * (1.0f - cosf(t * PI));
}
inline float randRange(float lo, float hi) {
  return lo + (hi - lo) * ((float)random(0, 10001) / 10000.0f);
}
inline int imax(int a, int b) { return a > b ? a : b; }
inline int imin(int a, int b) { return a < b ? a : b; }

// Compact EyeShape builder
inline EyeShape E(float ox, float oy, float w, float h, float r,
                  float upY = 0, float upS = 0, float upB = 0,
                  float loY = 0, float loS = 0, float loB = 0) {
  EyeShape e;
  e.ox = ox; e.oy = oy; e.w = w; e.h = h; e.r = r;
  e.upY = upY; e.upSlope = upS; e.upBend = upB;
  e.loY = loY; e.loSlope = loS; e.loBend = loB;
  return e;
}

const EyeShape kNeutral = E(0, 0, 62, 72, 20);
} // namespace

RobotEyes::RobotEyes(LGFX_Sprite &canvas) : canvas_(canvas) {}

void RobotEyes::begin() {
  memset(&vel_, 0, sizeof(vel_));
  cur_.eye[0] = cur_.eye[1] = kNeutral;
  cur_.gx = cur_.gy = 0.0f;
  tgt_ = cur_;
  const ThemeColor &th = theme();
  colR_ = colTR_ = th.r;
  colG_ = colTG_ = th.g;
  colB_ = colTB_ = th.b;
  clearParticles();
  autoMode_ = true;
  showcaseIdx_ = 0;
  setMood(EyeMood::IDLE, false);
  moodDuration_ = 2.4f;
  blinkTimer_ = 0.65f;
}

uint16_t RobotEyes::scaleColor(uint8_t r, uint8_t g, uint8_t b,
                               float factor) const {
  factor = clampf(factor, 0.0f, 1.0f);
  return canvas_.color565((uint8_t)(r * factor), (uint8_t)(g * factor),
                          (uint8_t)(b * factor));
}

// =======================================================
// PROCEDURAL EYE RASTERIZER
// Per-pixel signed-distance rendering straight into the sprite buffer:
// rounded rect  ∩  upper lid curve  ∩  lower lid curve, with sub-pixel
// anti-aliasing, OLED glow halo, soft vertical gradient and optional
// Vector-style scanlines. Additive blend so glows never punch holes.
// =======================================================
void RobotEyes::rasterEye(float cx, float cy, float w, float h, float r,
                          const EyeShape &lid, float innerDir,
                          uint8_t cr, uint8_t cg, uint8_t cb) {
  uint16_t *buf = static_cast<uint16_t *>(canvas_.getBuffer());
  if (!buf) return;
  const int SW = canvas_.width();
  const int SH = canvas_.height();

  w = fmaxf(w, 3.0f);
  h = fmaxf(h, 2.0f);
  const float hw = w * 0.5f;
  const float hh = h * 0.5f;
  r = clampf(r, 0.0f, fminf(hw, hh));

  const float G = vectorStyle_ ? 4.5f : 7.0f;       // glow radius
  const float glowAmp = vectorStyle_ ? 0.16f : 0.30f;

  int x0 = imax(0, (int)floorf(cx - hw - G));
  int x1 = imin(SW - 1, (int)ceilf(cx + hw + G));
  int y0 = imax(0, (int)floorf(cy - hh - G));
  int y1 = imin(SH - 1, (int)ceilf(cy + hh + G));
  if (x0 > x1 || y0 > y1) return;
  if (x1 - x0 + 1 > 256) x1 = x0 + 255;
  const int ncol = x1 - x0 + 1;

  const float top = cy - hh;
  const float bottom = cy + hh;
  const float invHw = 1.0f / hw;

  // Lid curves depend only on x -> precompute per column (value + 1/|grad|)
  static float upF[256], upN[256], loF[256], loN[256];
  for (int i = 0; i < ncol; ++i) {
    float dx = (x0 + i + 0.5f) - cx;
    float u = clampf(dx * invHw, -1.3f, 1.3f);
    float ix = innerDir * dx;
    float bend = 1.0f - u * u;
    float dBend = -2.0f * u * invHw;

    float f = top - 1.0f + h * (lid.upY + lid.upBend * bend) + lid.upSlope * ix;
    float df = h * lid.upBend * dBend + lid.upSlope * innerDir;
    upF[i] = f;
    upN[i] = 1.0f / sqrtf(1.0f + df * df);

    float g = bottom + 1.0f - h * (lid.loY + lid.loBend * bend) -
              lid.loSlope * ix;
    float dg = -h * lid.loBend * dBend - lid.loSlope * innerDir;
    loF[i] = g;
    loN[i] = 1.0f / sqrtf(1.0f + dg * dg);
  }

  const float kr = cr * (31.0f / 255.0f);
  const float kg = cg * (63.0f / 255.0f);
  const float kb = cb * (31.0f / 255.0f);
  const float innerHx = hw - r;
  const float innerHy = hh - r;
  const float invG = 1.0f / G;

  for (int y = y0; y <= y1; ++y) {
    const float py = y + 0.5f;
    const float qy = fabsf(py - cy) - innerHy;
    const float grad = 1.0f - 0.16f * clampf((py - top) / h, 0.0f, 1.0f);
    const float scan = (vectorStyle_ && (y % 3 == 2)) ? 0.42f : 1.0f;
    const float core = grad * scan;
    uint16_t *row = buf + y * SW;

    for (int x = x0; x <= x1; ++x) {
      const int ci = x - x0;
      const float px = x + 0.5f;
      const float qx = fabsf(px - cx) - innerHx;

      float dS;
      if (qx > 0.0f && qy > 0.0f) {
        dS = sqrtf(qx * qx + qy * qy) - r;
      } else {
        dS = fmaxf(qx, qy) - r;
      }
      const float dU = (upF[ci] - py) * upN[ci];
      const float dL = (py - loF[ci]) * loN[ci];
      const float field = fmaxf(dS, fmaxf(dU, dL));
      if (field >= G) continue;

      const float cov = clampf(0.5f - field, 0.0f, 1.0f);
      float gl = 0.0f;
      if (field > -0.5f) {
        float tt = 1.0f - fmaxf(field, 0.0f) * invG;
        gl = glowAmp * tt * tt;
      }
      const float inten = cov * core + (1.0f - cov) * gl;
      if (inten <= 0.004f) continue;

      uint16_t s = row[x];
      uint16_t c = (uint16_t)((s >> 8) | (s << 8));
      int R = ((c >> 11) & 31) + (int)(kr * inten + 0.5f);
      int Gc = ((c >> 5) & 63) + (int)(kg * inten + 0.5f);
      int B = (c & 31) + (int)(kb * inten + 0.5f);
      if (R > 31) R = 31;
      if (Gc > 63) Gc = 63;
      if (B > 31) B = 31;
      uint16_t o = (uint16_t)((R << 11) | (Gc << 5) | B);
      row[x] = (uint16_t)((o >> 8) | (o << 8));
    }
  }
}

float RobotEyes::eyeX(int i) const {
  return (i == 0 ? kLeftBaseX : kRightBaseX) + cur_.eye[i].ox + cur_.gx +
         bounceX_ + shakeX_;
}

float RobotEyes::eyeY(int i) const {
  return kBaseY + cur_.eye[i].oy + cur_.gy + bounceY_ + shakeY_;
}

void RobotEyes::drawProceduralFace(uint8_t cr, uint8_t cg, uint8_t cb,
                                   float offX, float offY) {
  float blink = (blinkPhase_ >= 0.0f) ? sinf(blinkPhase_ * PI) : 0.0f;
  float gazeBias = clampf(cur_.gx / 18.0f, -1.0f, 1.0f);

  for (int i = 0; i < 2; ++i) {
    const EyeShape &e = cur_.eye[i];
    // Vector perspective: the eye on the gaze side grows, the other shrinks
    float persp = 1.0f + (i == 0 ? -1.0f : 1.0f) * gazeBias * 0.07f;
    float w = e.w * persp * (1.0f + 0.08f * blink);
    float h = fmaxf(3.0f, e.h * persp * (1.0f - 0.9f * blink));
    float r = e.r * persp;
    rasterEye(eyeX(i) + offX, eyeY(i) + offY, w, h, r, e,
              (i == 0) ? 1.0f : -1.0f, cr, cg, cb);
  }
}

void RobotEyes::stepSpring(float dt) {
  float *c = reinterpret_cast<float *>(&cur_);
  float *v = reinterpret_cast<float *>(&vel_);
  const float *t = reinterpret_cast<const float *>(&tgt_);
  const float k = 260.0f;                         // stiffness
  const float damp = 2.0f * 0.70f * sqrtf(k);     // slight overshoot = alive
  const int steps = (dt > 0.017f) ? 3 : 1;
  const float h = dt / steps;
  for (int s = 0; s < steps; ++s) {
    for (int i = 0; i < kFaceFloats; ++i) {
      float a = k * (t[i] - c[i]) - damp * v[i];
      v[i] += a * h;
      c[i] += v[i] * h;
    }
  }
}

void RobotEyes::flyPos(float t, float &fx, float &fy) {
  if (t < 1.5f) {
    float u = t / 1.5f;
    fx = lerpf(14.0f, 190.0f, easeInOutSine(u));
    fy = 62.0f - sinf(u * PI) * 24.0f;
  } else if (t < 2.5f) {
    float u = easeInOutSine((t - 1.5f) / 1.0f);
    fx = lerpf(190.0f, 120.0f, u);
    fy = lerpf(62.0f, 128.0f, u) + sinf(u * PI) * 12.0f;
  } else if (t < 4.2f) {
    float u = t - 2.5f;
    fx = 120.0f + sinf(u * 13.0f) * 5.0f;
    fy = 128.0f + cosf(u * 17.0f) * 4.0f;
  } else {
    float u = (t - 4.2f) / 2.4f;
    fx = lerpf(120.0f, 232.0f, u);
    fy = 128.0f - sinf(u * 2.5f * PI) * 34.0f - u * 40.0f;
  }
}

// =======================================================
// EXPRESSION MAP - mood -> target eye shapes (no mouth!)
// =======================================================
void RobotEyes::buildTarget() {
  const ThemeColor &th = theme();
  float cr = th.r, cg = th.g, cb = th.b;

  FaceShape f;
  f.eye[0] = f.eye[1] = kNeutral;
  f.gx = 0.0f;
  f.gy = 0.0f;
  bounceX_ = 0.0f;
  bounceY_ = 0.0f;

  const float t = moodTimer_;
  const float gt = globalTime_;

  switch (mood_) {
  case EyeMood::IDLE: {
    f.gx = lookX_;
    f.gy = lookY_;
    break;
  }
  case EyeMood::EYE_ROLL: {
    float cyc = fmodf(t, 5.4f);
    float a;
    float lid = 0.16f;
    if (cyc < 2.2f) {
      a = -PI * 0.5f + (cyc / 2.2f) * 4.0f * PI;
    } else if (cyc < 3.0f) {
      a = -PI * 0.5f;
      lid = 0.42f; // "unimpressed" flat stare
    } else {
      a = -PI * 0.5f - ((cyc - 3.0f) / 2.4f) * 4.0f * PI;
    }
    bounceX_ = cosf(a) * 17.0f;
    bounceY_ = sinf(a) * 13.0f;
    float topF = clampf(-sinf(a), 0.0f, 1.0f);
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 0, 58, 64, 22, lid + topF * 0.10f, 0, 0, 0.06f, 0, 0);
    }
    break;
  }
  case EyeMood::FLY_CHASE: {
    float fx, fy;
    flyPos(fmodf(t, 6.6f), fx, fy);
    f.gx = clampf((fx - kScreenCx) * 0.17f, -18.0f, 18.0f);
    f.gy = clampf((fy - kScreenCy) * 0.16f, -14.0f, 14.0f);
    float d = sqrtf((fx - 120.0f) * (fx - 120.0f) + (fy - 128.0f) * (fy - 128.0f));
    float cb2 = clampf(1.0f - d / 45.0f, 0.0f, 1.0f); // cross-eye blend
    f.eye[0] = E(14.0f * cb2, 4.0f * cb2, 62 - 14 * cb2, 72 - 12 * cb2, 20,
                 0.10f * cb2, 0.18f * cb2, 0, 0, 0, 0);
    f.eye[1] = E(-14.0f * cb2, 4.0f * cb2, 62 - 14 * cb2, 72 - 12 * cb2, 20,
                 0.10f * cb2, 0.18f * cb2, 0, 0, 0, 0);
    break;
  }
  case EyeMood::HAPPY_CURVE: {
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, -4, 64, 66, 30, 0, 0, 0, 0.30f, 0, 0.42f);
    }
    float wc = fmodf(t, 2.6f);
    if (wc > 2.0f && wc < 2.35f) f.eye[1].loY = 0.50f; // cute squeeze
    bounceY_ = sinf(gt * 7.5f) * 3.5f;
    break;
  }
  case EyeMood::CHEERS: {
    float cyc = fmodf(t, 2.5f);
    float clink = (cyc >= 0.72f && cyc < 1.05f) ? 1.0f : 0.0f;
    for (int i = 0; i < 2; ++i) {
      if (clink > 0.5f) {
        f.eye[i] = E(0, -30, 52, 58, 24);
      } else {
        f.eye[i] = E(0, -28, 50, 50, 24, 0, 0, 0, 0.30f, 0, 0.42f);
      }
    }
    f.eye[0].ox = 4.0f;
    f.eye[1].ox = -4.0f;
    break;
  }
  case EyeMood::DRUNK: {
    bounceX_ = sinf(gt * 2.1f) * 9.0f;
    bounceY_ = cosf(gt * 4.2f) * 3.5f;
    float tilt = sinf(gt * 2.5f) * 5.0f;
    float mix = 0.5f + 0.5f * sinf(gt * 2.4f);
    f.eye[0] = E(0, tilt, 60, 64, 20, lerpf(0.30f, 0.55f, mix), -0.30f, 0,
                 0.10f, 0, 0);
    f.eye[1] = E(0, -tilt, 60, 64, 20, lerpf(0.55f, 0.30f, mix), -0.30f, 0,
                 0.10f, 0, 0);
    break;
  }
  case EyeMood::VOMIT: {
    if (t < 1.3f) {
      float u = t / 1.3f;
      bounceX_ = sinf(gt * 28.0f) * (1.0f + 2.0f * u);
      for (int i = 0; i < 2; ++i) {
        f.eye[i] = E(0, 0, 60, lerpf(72, 36, u), 18, 0.10f * u, -0.25f * u, 0,
                     0.10f * u, 0, 0);
      }
      cr = lerpf(cr, 115, u);
      cg = lerpf(cg, 240, u);
      cb = lerpf(cb, 110, u);
    } else if (t < 4.7f) {
      for (int i = 0; i < 2; ++i) f.eye[i] = E(0, -10, 50, 30, 12);
      cr = 115; cg = 240; cb = 110;
    } else {
      for (int i = 0; i < 2; ++i) f.eye[i] = E(0, 4, 56, 10, 5);
    }
    break;
  }
  case EyeMood::LOVE: {
    f.gy = -4.0f;
    break;
  }
  case EyeMood::ANGRY: {
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 4, 64, 64, 18, 0.30f, 0.42f, 0, 0.12f, 0, 0);
    }
    cr = lerpf(cr, 255, 0.35f);
    cg = lerpf(cg, 90, 0.35f);
    cb = lerpf(cb, 70, 0.35f);
    break;
  }
  case EyeMood::SLEEPY: {
    bounceY_ = sinf(gt * 1.4f) * 2.5f;
    if (t < 1.6f) {
      float u = easeInOutSine(t / 1.6f);
      for (int i = 0; i < 2; ++i) {
        f.eye[i] = E(0, 6, 62, 66, 20, lerpf(0.25f, 0.72f, u), -0.15f, 0,
                     0.12f, 0, 0);
      }
    } else {
      for (int i = 0; i < 2; ++i) f.eye[i] = E(0, 14, 58, 8, 4);
    }
    break;
  }
  case EyeMood::SURPRISED: {
    for (int i = 0; i < 2; ++i) f.eye[i] = E(0, -6, 66, 86, 30);
    break;
  }
  case EyeMood::SCAN_GLITCH: {
    for (int i = 0; i < 2; ++i) f.eye[i] = E(0, 0, 68, 36, 10);
    break;
  }
  case EyeMood::SAD: {
    f.gx = sinf(gt * 0.8f) * 4.0f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 10, 60, 62, 20, 0.26f, -0.38f, 0, 0.06f, 0, 0);
    }
    break;
  }
  case EyeMood::CRYING: {
    bounceY_ = fabsf(sinf(gt * 9.0f)) * 2.5f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 8, 60, 58, 20, 0.34f, -0.42f, 0, 0.18f, 0, -0.12f);
    }
    break;
  }
  case EyeMood::SUSPICIOUS: {
    float cyc = fmodf(t, 4.6f);
    if (cyc < 1.2f) {
      f.gx = lerpf(0, -15, easeInOutSine(cyc / 1.2f));
    } else if (cyc < 2.2f) {
      f.gx = -15;
    } else if (cyc < 3.4f) {
      f.gx = lerpf(-15, 15, easeInOutSine((cyc - 2.2f) / 1.2f));
    } else {
      f.gx = 15;
    }
    f.eye[0] = E(0, 0, 62, 72, 20, 0.40f, 0.06f, 0, 0.30f, 0, 0);
    f.eye[1] = E(0, 0, 62, 72, 20, 0.48f, 0.10f, 0, 0.28f, 0, 0);
    break;
  }
  case EyeMood::CONFUSED: {
    bool flip = fmodf(t, 4.6f) > 2.3f;
    float tilt = sinf(gt * 3.0f) * 3.0f;
    EyeShape big = E(0, -4, 60, 80, 22);
    EyeShape small = E(0, 6, 60, 72, 20, 0.44f, 0.25f, 0, 0.12f, 0, 0);
    f.eye[0] = flip ? small : big;
    f.eye[1] = flip ? big : small;
    f.eye[0].oy += tilt;
    f.eye[1].oy -= tilt;
    break;
  }
  case EyeMood::SCARED: {
    f.gy = 6.0f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 0, 46, 54, 20, 0.05f, -0.25f, 0, 0, 0, 0);
    }
    f.eye[0].ox = 6.0f;
    f.eye[1].ox = -6.0f;
    break;
  }
  case EyeMood::FRUSTRATED: {
    bool twitch = (((int)(gt * 7.0f)) % 4) == 0;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 2, 62, 60, 18, 0.30f, 0.32f, 0, 0.28f, 0, -0.10f);
    }
    if (twitch) f.eye[1].upY += 0.12f;
    break;
  }
  case EyeMood::WINK: {
    bool winkNow = fmodf(t, 2.1f) < 1.35f;
    f.eye[0] = kNeutral;
    f.eye[1] = winkNow ? E(0, 4, 62, 44, 22, 0, 0, 0, 0.44f, 0, 0.40f)
                       : kNeutral;
    f.gx = 3.0f;
    break;
  }
  case EyeMood::SHY: {
    f.gx = -12.0f + sinf(gt * 1.6f) * 5.0f;
    f.gy = 8.0f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 0, 58, 62, 24, 0, 0, 0, 0.18f, 0, 0.22f);
    }
    break;
  }
  case EyeMood::LAUGH: {
    bounceY_ = sinf(gt * 22.0f) * 5.0f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, -4, 64, 62, 30, 0, 0, 0, 0.32f, 0, 0.42f);
    }
    break;
  }
  case EyeMood::COLD: {
    bounceX_ = sinf(gt * 55.0f) * 2.5f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, 2, 62, 40, 14, 0.12f, 0, 0, 0.12f, 0, 0);
    }
    cr = lerpf(cr, 175, 0.5f);
    cg = lerpf(cg, 240, 0.5f);
    cb = lerpf(cb, 255, 0.5f);
    break;
  }
  case EyeMood::THINKING: {
    f.gx = 14.0f;
    f.gy = -12.0f;
    f.eye[0] = E(0, 0, 60, 70, 20);
    f.eye[1] = E(0, 0, 60, 70, 20, 0.34f, -0.10f, 0, 0, 0, 0);
    break;
  }
  case EyeMood::COOL_SHADES: {
    for (int i = 0; i < 2; ++i) f.eye[i] = E(0, 0, 62, 54, 16, 0.22f, 0, 0, 0, 0, 0);
    break;
  }
  case EyeMood::STARRY: {
    bounceY_ = sinf(gt * 6.0f) * 3.0f;
    break;
  }
  case EyeMood::MUSIC_EQ: {
    float beat = fabsf(sinf(gt * 8.5f));
    bounceY_ = -beat * 7.0f;
    bounceX_ = sinf(gt * 4.25f) * 6.0f;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, -18, 60, 56, 26, 0, 0, 0, 0.28f, 0, 0.42f);
    }
    break;
  }
  case EyeMood::LOW_BATT: {
    bool dim = (((int)(gt * 4.0f)) % 3) == 0;
    for (int i = 0; i < 2; ++i) {
      f.eye[i] = E(0, -12, 58, 54, 18, 0.56f, -0.18f, 0, 0.14f, 0, 0);
    }
    cr = dim ? 255 : 220;
    cg = dim ? 65 : 155;
    cb = 45;
    break;
  }
  case EyeMood::DEAD_KO:
  default:
    break;
  }

  tgt_ = f;
  colTR_ = cr;
  colTG_ = cg;
  colTB_ = cb;
}

// =======================================================
// PARTICLES
// =======================================================
void RobotEyes::clearParticles() {
  for (int i = 0; i < kMaxParticles; ++i) particles_[i].active = false;
}

void RobotEyes::spawnParticle(float x, float y, float vx, float vy, float size,
                              float maxLife, ParticleType type,
                              uint16_t color) {
  for (int i = 0; i < kMaxParticles; ++i) {
    if (!particles_[i].active) {
      Particle &p = particles_[i];
      p.active = true;
      p.x = x; p.y = y; p.vx = vx; p.vy = vy;
      p.size = size; p.life = maxLife; p.maxLife = maxLife;
      p.type = type; p.color = color;
      return;
    }
  }
}

void RobotEyes::updateParticles(float dt) {
  for (int i = 0; i < kMaxParticles; ++i) {
    Particle &p = particles_[i];
    if (!p.active) continue;
    p.life -= dt;
    if (p.life <= 0.0f) {
      p.active = false;
      continue;
    }
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    if (p.type == ParticleType::VOMIT_DROP ||
        p.type == ParticleType::FOAM_DROP || p.type == ParticleType::TEAR) {
      p.vy += 220.0f * dt;
    } else if (p.type == ParticleType::BUBBLE ||
               p.type == ParticleType::HEART || p.type == ParticleType::ZZZ ||
               p.type == ParticleType::SNOWFLAKE) {
      p.x += sinf(globalTime_ * 4.5f + i * 1.7f) * 14.0f * dt;
    }
  }
}

void RobotEyes::renderParticles() {
  for (int i = 0; i < kMaxParticles; ++i) {
    const Particle &p = particles_[i];
    if (!p.active) continue;
    float alpha = clampf(p.life / p.maxLife, 0.0f, 1.0f);
    int px = (int)roundf(p.x + shakeX_);
    int py = (int)roundf(p.y + shakeY_);
    if (px < -10 || px > 250 || py < -10 || py > 250) continue;

    switch (p.type) {
    case ParticleType::HEART:
      drawHeart(px, py, p.size * (0.65f + 0.35f * alpha), p.color);
      break;
    case ParticleType::SPARKLE: {
      float s = p.size * sinf(alpha * PI);
      if (s >= 1.5f) drawSparkle4(px, py, s, p.color);
      break;
    }
    case ParticleType::BUBBLE: {
      int rad = imax(2, (int)roundf(p.size * (0.6f + 0.4f * alpha)));
      canvas_.drawCircle(px, py, rad, p.color);
      break;
    }
    case ParticleType::FOAM_DROP:
    case ParticleType::VOMIT_DROP:
    case ParticleType::SHOCK_DOT: {
      int rad = imax(1, (int)roundf(p.size * alpha));
      canvas_.fillCircle(px, py, rad, p.color);
      break;
    }
    case ParticleType::TEAR: {
      int r = imax(2, (int)roundf(p.size));
      canvas_.fillSmoothCircle(px, py + 2, r, p.color);
      canvas_.fillTriangle(px - r, py + 2, px + r, py + 2, px, py - r - 2,
                           p.color);
      break;
    }
    case ParticleType::SNOWFLAKE: {
      int r = imax(2, (int)roundf(p.size));
      canvas_.drawLine(px - r, py, px + r, py, p.color);
      canvas_.drawLine(px, py - r, px, py + r, p.color);
      canvas_.drawLine(px - r + 1, py - r + 1, px + r - 1, py + r - 1, p.color);
      canvas_.drawLine(px - r + 1, py + r - 1, px + r - 1, py - r + 1, p.color);
      break;
    }
    case ParticleType::ZZZ:
      canvas_.setTextDatum(middle_center);
      canvas_.setTextFont(p.size > 8.0f ? 4 : 2);
      canvas_.setTextSize(1);
      canvas_.setTextColor(p.color);
      canvas_.drawString("Z", px, py);
      break;
    case ParticleType::STAR:
      drawSparkle4(px, py, p.size, p.color);
      break;
    }
  }
}

// =======================================================
// PROP PRIMITIVES
// =======================================================
void RobotEyes::drawOledBlushTicks(float cx, float cy, uint16_t col) {
  int ix = (int)roundf(cx);
  int iy = (int)roundf(cy);
  for (int i = -1; i <= 1; ++i) {
    int ox = ix + i * 6;
    canvas_.drawWideLine(ox - 2, iy + 3, ox + 2, iy - 3, 1.2f, col);
  }
}

void RobotEyes::drawHeart(float cx, float cy, float size, uint16_t col) {
  int r = imax(2, (int)roundf(size * 0.48f));
  int dx = imax(1, (int)roundf(size * 0.44f));
  int dy = (int)roundf(size * 0.18f);
  int ix = (int)roundf(cx);
  int iy = (int)roundf(cy);
  canvas_.fillSmoothCircle(ix - dx, iy - dy, r, col);
  canvas_.fillSmoothCircle(ix + dx, iy - dy, r, col);
  canvas_.fillTriangle(ix - dx - r + 1, iy - dy + 1, ix + dx + r - 1,
                       iy - dy + 1, ix, iy + (int)roundf(size * 0.95f), col);
}

void RobotEyes::drawSparkle4(float cx, float cy, float size, uint16_t col) {
  int ix = (int)roundf(cx);
  int iy = (int)roundf(cy);
  int arm = imax(3, (int)roundf(size));
  int mid = imax(1, (int)roundf(size * 0.25f));
  canvas_.fillTriangle(ix, iy - arm, ix - mid, iy, ix + mid, iy, col);
  canvas_.fillTriangle(ix, iy + arm, ix - mid, iy, ix + mid, iy, col);
  canvas_.fillTriangle(ix - arm, iy, ix, iy - mid, ix, iy + mid, col);
  canvas_.fillTriangle(ix + arm, iy, ix, iy - mid, ix, iy + mid, col);
}

void RobotEyes::drawTiltedQuad(float x0, float y0, float x1, float y1,
                               float x2, float y2, float x3, float y3,
                               uint16_t col) {
  canvas_.fillTriangle((int)roundf(x0), (int)roundf(y0), (int)roundf(x1),
                       (int)roundf(y1), (int)roundf(x2), (int)roundf(y2), col);
  canvas_.fillTriangle((int)roundf(x0), (int)roundf(y0), (int)roundf(x2),
                       (int)roundf(y2), (int)roundf(x3), (int)roundf(y3), col);
}

void RobotEyes::drawBeerMug(float cx, float cy, float angleRad, float scale,
                            bool handleOnLeft, uint16_t outlineCol) {
  float cs = cosf(angleRad);
  float sn = sinf(angleRad);
  auto xform = [&](float lx, float ly, float &ox, float &oy) {
    lx *= scale;
    ly *= scale;
    ox = cx + lx * cs - ly * sn;
    oy = cy + lx * sn + ly * cs;
  };

  const float hw = 14.0f;
  const float hh = 19.0f;
  float x0, y0, x1, y1, x2, y2, x3, y3;

  float hSide = handleOnLeft ? -1.0f : 1.0f;
  float h1x, h1y, h2x, h2y, h3x, h3y, h4x, h4y;
  xform(hSide * hw, -9.0f, h1x, h1y);
  xform(hSide * (hw + 8.0f), -6.0f, h2x, h2y);
  xform(hSide * (hw + 8.0f), 8.0f, h3x, h3y);
  xform(hSide * hw, 11.0f, h4x, h4y);
  canvas_.drawWideLine((int)h1x, (int)h1y, (int)h2x, (int)h2y, 2.0f * scale,
                       outlineCol);
  canvas_.drawWideLine((int)h2x, (int)h2y, (int)h3x, (int)h3y, 2.0f * scale,
                       outlineCol);
  canvas_.drawWideLine((int)h3x, (int)h3y, (int)h4x, (int)h4y, 2.0f * scale,
                       outlineCol);

  xform(-hw - 1.5f, -hh - 1.5f, x0, y0);
  xform(hw + 1.5f, -hh - 1.5f, x1, y1);
  xform(hw + 1.5f, hh + 1.5f, x2, y2);
  xform(-hw - 1.5f, hh + 1.5f, x3, y3);
  drawTiltedQuad(x0, y0, x1, y1, x2, y2, x3, y3, outlineCol);

  xform(-hw + 1.0f, -hh + 1.0f, x0, y0);
  xform(hw - 1.0f, -hh + 1.0f, x1, y1);
  xform(hw - 1.0f, hh - 1.0f, x2, y2);
  xform(-hw + 1.0f, hh - 1.0f, x3, y3);
  drawTiltedQuad(x0, y0, x1, y1, x2, y2, x3, y3, TFT_BLACK);

  xform(-hw + 2.0f, -hh + 6.0f, x0, y0);
  xform(hw - 2.0f, -hh + 6.0f, x1, y1);
  xform(hw - 2.0f, hh - 2.0f, x2, y2);
  xform(-hw + 2.0f, hh - 2.0f, x3, y3);
  drawTiltedQuad(x0, y0, x1, y1, x2, y2, x3, y3,
                 canvas_.color565(250, 185, 35));

  static constexpr float kFoamX[4] = {-10.0f, -3.0f, 4.0f, 10.5f};
  static constexpr float kFoamR[4] = {6.0f, 7.5f, 7.0f, 5.5f};
  for (int i = 0; i < 4; ++i) {
    float fx, fy;
    xform(kFoamX[i], -hh + 1.0f, fx, fy);
    canvas_.fillSmoothCircle((int)roundf(fx), (int)roundf(fy),
                             imax(3, (int)roundf(kFoamR[i] * scale)),
                             canvas_.color565(240, 250, 255));
  }
}

void RobotEyes::drawSpiralEye(float cx, float cy, float maxR, float spinOffset,
                              bool reverseDir, uint16_t col) {
  const int steps = 40;
  const float turns = 2.65f;
  float dir = reverseDir ? -1.0f : 1.0f;
  float prevX = cx;
  float prevY = cy;
  for (int i = 1; i <= steps; ++i) {
    float u = (float)i / (float)steps;
    float r = 2.0f + (maxR - 2.0f) * u;
    float theta = dir * (u * turns * 2.0f * PI + spinOffset);
    float nx = cx + cosf(theta) * r;
    float ny = cy + sinf(theta) * r;
    canvas_.drawWideLine((int)roundf(prevX), (int)roundf(prevY),
                         (int)roundf(nx), (int)roundf(ny), 2.2f, col);
    prevX = nx;
    prevY = ny;
  }
}

void RobotEyes::drawChevronEye(float cx, float cy, float w, float h,
                               bool pointRight, uint16_t col) {
  float hw = w * 0.5f;
  float hh = h * 0.5f;
  float tipX = pointRight ? (cx + hw) : (cx - hw);
  float backX = pointRight ? (cx - hw) : (cx + hw);
  canvas_.drawWideLine((int)backX, (int)(cy - hh), (int)tipX, (int)cy, 3.4f,
                       col);
  canvas_.drawWideLine((int)tipX, (int)cy, (int)backX, (int)(cy + hh), 3.4f,
                       col);
}

void RobotEyes::drawCrossXEye(float cx, float cy, float size, uint16_t col) {
  int hs = (int)roundf(size * 0.5f);
  int ix = (int)roundf(cx);
  int iy = (int)roundf(cy);
  canvas_.drawWideLine(ix - hs, iy - hs, ix + hs, iy + hs, 3.6f, col);
  canvas_.drawWideLine(ix + hs, iy - hs, ix - hs, iy + hs, 3.6f, col);
}

void RobotEyes::drawAngerVein(float cx, float cy, float scale, uint16_t col) {
  float s = 8.5f * scale;
  float g = 3.0f * scale;
  int ix = (int)roundf(cx);
  int iy = (int)roundf(cy);
  int is = (int)s, ig = (int)g;
  canvas_.drawWideLine(ix - is, iy - ig, ix - ig, iy - ig, 1.4f, col);
  canvas_.drawWideLine(ix - ig, iy - ig, ix - ig, iy - is, 1.4f, col);
  canvas_.drawWideLine(ix + ig, iy - is, ix + ig, iy - ig, 1.4f, col);
  canvas_.drawWideLine(ix + ig, iy - ig, ix + is, iy - ig, 1.4f, col);
  canvas_.drawWideLine(ix - is, iy + ig, ix - ig, iy + ig, 1.4f, col);
  canvas_.drawWideLine(ix - ig, iy + ig, ix - ig, iy + is, 1.4f, col);
  canvas_.drawWideLine(ix + ig, iy + is, ix + ig, iy + ig, 1.4f, col);
  canvas_.drawWideLine(ix + ig, iy + ig, ix + is, iy + ig, 1.4f, col);
}

void RobotEyes::drawSweatDrop(int sx, int sy, uint16_t col) {
  canvas_.fillSmoothCircle(sx, sy + 5, 5, col);
  canvas_.fillTriangle(sx - 5, sy + 4, sx + 5, sy + 4, sx, sy - 7, col);
}

// =======================================================
// MOOD / SCHEDULER
// =======================================================
float RobotEyes::defaultDurationFor(EyeMood m) const {
  switch (m) {
  case EyeMood::IDLE:        return 2.4f;
  case EyeMood::EYE_ROLL:    return 5.4f;
  case EyeMood::FLY_CHASE:   return 6.6f;
  case EyeMood::HAPPY_CURVE: return 5.0f;
  case EyeMood::CHEERS:      return 5.4f;
  case EyeMood::DRUNK:       return 6.5f;
  case EyeMood::VOMIT:       return 6.0f;
  case EyeMood::SURPRISED:   return 3.8f;
  case EyeMood::CRYING:      return 5.0f;
  case EyeMood::SLEEPY:      return 5.0f;
  default:                   return 4.5f;
  }
}

void RobotEyes::onEnterMood(EyeMood m) {
  moodTimer_ = 0.0f;
  moodDuration_ = defaultDurationFor(m);
  clearParticles();
  particleEmitAcc_ = 0.0f;
  clinkBurstDone_ = false;
  shakeX_ = 0.0f;
  shakeY_ = 0.0f;
  // Vector/Eilik blink through every expression change
  blinkPhase_ = 0.0f;
  doubleBlinkPending_ = false;

  if (m == EyeMood::FLY_CHASE) {
    for (int i = 0; i < kFlyTrailLen; ++i) {
      flyTrailX_[i] = 14.0f;
      flyTrailY_[i] = 62.0f;
    }
    flyTrailHead_ = 0;
    flyTrailTimer_ = 0.0f;
  }
}

void RobotEyes::setMood(EyeMood mood, bool fromUser) {
  uint8_t idx = (uint8_t)mood % (uint8_t)EyeMood::COUNT;
  mood_ = (EyeMood)idx;
  onEnterMood(mood_);
  if (fromUser) autoPauseTimer_ = 12.0f;
}

void RobotEyes::nextMood(bool fromUser) {
  setMood((EyeMood)(((uint8_t)mood_ + 1) % (uint8_t)EyeMood::COUNT), fromUser);
}

void RobotEyes::prevMood(bool fromUser) {
  uint8_t cnt = (uint8_t)EyeMood::COUNT;
  setMood((EyeMood)(((uint8_t)mood_ + cnt - 1) % cnt), fromUser);
}

void RobotEyes::setAutoMode(bool enabled) {
  autoMode_ = enabled;
  autoPauseTimer_ = 0.0f;
}

void RobotEyes::nextTheme() { themeIdx_ = (themeIdx_ + 1) % kThemeCount; }

void RobotEyes::nextStyle() {
  vectorStyle_ = !vectorStyle_;
  themeIdx_ = vectorStyle_ ? 1 : 0; // Vector Teal / Eilik Ice
}

void RobotEyes::setLookTargetFromTouch(int tx, int ty) {
  touchLookActive_ = true;
  touchLookHold_ = 0.6f;
  lookTargetX_ = clampf(((float)tx - kScreenCx) / 80.0f * 18.0f, -18.0f, 18.0f);
  lookTargetY_ = clampf(((float)ty - kScreenCy) / 80.0f * 14.0f, -14.0f, 14.0f);
}

void RobotEyes::clearTouchLook() { touchLookActive_ = false; }

void RobotEyes::updateScheduler(float dt) {
  if (!autoMode_) return;
  if (autoPauseTimer_ > 0.0f) {
    autoPauseTimer_ -= dt;
    return;
  }
  if (touchLookActive_) return;
  if (moodTimer_ >= moodDuration_) {
    if (mood_ == EyeMood::IDLE) {
      EyeMood nextShow = kShowcaseOrder[showcaseIdx_];
      showcaseIdx_ = (showcaseIdx_ + 1) % kShowcaseCount;
      setMood(nextShow, false);
    } else {
      setMood(EyeMood::IDLE, false);
      moodDuration_ = randRange(1.8f, 2.5f);
    }
  }
}

void RobotEyes::updateBlinkAndSaccade(float dt) {
  if (touchLookActive_) {
    touchLookHold_ -= dt;
    if (touchLookHold_ <= 0.0f) touchLookActive_ = false;
  }

  if (!touchLookActive_) {
    saccadeTimer_ -= dt;
    if (saccadeTimer_ <= 0.0f) {
      saccadeTimer_ = randRange(1.0f, 2.6f);
      if (random(0, 100) < 30) {
        lookTargetX_ = 0.0f;
        lookTargetY_ = 0.0f;
      } else {
        lookTargetX_ = randRange(-16.0f, 16.0f);
        lookTargetY_ = randRange(-10.0f, 10.0f);
      }
    }
  }
  // Saccades snap fast; the spring adds the organic settle
  lookX_ = lookTargetX_;
  lookY_ = lookTargetY_;

  if (blinkPhase_ >= 0.0f) {
    blinkPhase_ += dt / 0.14f;
    if (blinkPhase_ >= 1.0f) {
      blinkPhase_ = -1.0f;
      if (doubleBlinkPending_) {
        doubleBlinkPending_ = false;
        blinkTimer_ = 0.08f;
      } else {
        blinkTimer_ = randRange(2.3f, 4.8f);
      }
    }
  } else {
    blinkTimer_ -= dt;
    if (blinkTimer_ <= 0.0f) {
      blinkPhase_ = 0.0f;
      doubleBlinkPending_ = (random(0, 100) < 25);
    }
  }
}

void RobotEyes::update(float dt) {
  globalTime_ += dt;
  moodTimer_ += dt;

  shakeX_ *= powf(0.02f, dt);
  shakeY_ *= powf(0.02f, dt);

  updateScheduler(dt);
  updateBlinkAndSaccade(dt);
  updateParticles(dt);

  buildTarget();
  stepSpring(dt);

  float kc = clampf(dt * 4.0f, 0.0f, 1.0f);
  colR_ = lerpf(colR_, colTR_, kc);
  colG_ = lerpf(colG_, colTG_, kc);
  colB_ = lerpf(colB_, colTB_, kc);

  emitMoodEffects(dt);
}

void RobotEyes::emitMoodEffects(float dt) {
  uint16_t thCol = canvas_.color565((uint8_t)colR_, (uint8_t)colG_,
                                    (uint8_t)colB_);
  switch (mood_) {
  case EyeMood::HAPPY_CURVE:
  case EyeMood::LAUGH: {
    particleEmitAcc_ += dt;
    if (particleEmitAcc_ >= 0.42f) {
      particleEmitAcc_ = 0.0f;
      float px = randRange(50.0f, 190.0f);
      float py = randRange(60.0f, 90.0f);
      if (random(0, 100) < 50 && mood_ == EyeMood::HAPPY_CURVE) {
        spawnParticle(px, py, randRange(-8.0f, 8.0f), randRange(-38.0f, -24.0f),
                      randRange(4.5f, 7.0f), randRange(1.0f, 1.5f),
                      ParticleType::HEART, canvas_.color565(255, 110, 175));
      } else {
        spawnParticle(px, py, randRange(-10.0f, 10.0f),
                      randRange(-34.0f, -20.0f), randRange(5.0f, 7.5f),
                      randRange(0.7f, 1.1f), ParticleType::SPARKLE, thCol);
      }
    }
    break;
  }
  case EyeMood::CHEERS: {
    float cyc = fmodf(moodTimer_, 2.5f);
    if (cyc < 0.25f) clinkBurstDone_ = false;
    if (cyc >= 0.72f && !clinkBurstDone_) {
      clinkBurstDone_ = true;
      shakeX_ = 3.0f;
      shakeY_ = -2.0f;
      for (int i = 0; i < 8; ++i) {
        float ang = randRange(-PI * 0.90f, -PI * 0.10f);
        float spd = randRange(45.0f, 90.0f);
        uint16_t col = (i % 2 == 0) ? canvas_.color565(255, 225, 110) : thCol;
        spawnParticle(120.0f, 150.0f, cosf(ang) * spd, sinf(ang) * spd,
                      randRange(2.0f, 3.5f), randRange(0.5f, 0.9f),
                      ParticleType::FOAM_DROP, col);
      }
      for (int i = 0; i < 4; ++i) {
        spawnParticle(randRange(104.0f, 136.0f), randRange(140.0f, 156.0f),
                      randRange(-12.0f, 12.0f), randRange(-50.0f, -32.0f),
                      randRange(2.5f, 4.5f), randRange(0.9f, 1.3f),
                      ParticleType::BUBBLE, thCol);
      }
    }
    break;
  }
  case EyeMood::DRUNK: {
    if (moodTimer_ < 3.0f) {
      particleEmitAcc_ += dt;
      if (particleEmitAcc_ >= 0.36f) {
        particleEmitAcc_ = 0.0f;
        spawnParticle(120.0f + randRange(-10.0f, 10.0f), 170.0f,
                      randRange(-10.0f, 10.0f), randRange(-45.0f, -30.0f),
                      randRange(3.0f, 5.0f), randRange(1.0f, 1.4f),
                      ParticleType::BUBBLE, thCol);
      }
    }
    break;
  }
  case EyeMood::VOMIT: {
    if (moodTimer_ >= 1.3f && moodTimer_ < 4.7f) {
      shakeX_ = randRange(-2.0f, 2.0f);
      shakeY_ = randRange(-1.5f, 1.5f);
      particleEmitAcc_ += dt;
      if (particleEmitAcc_ >= 0.10f) {
        particleEmitAcc_ = 0.0f;
        uint16_t col = (random(0, 3) == 0) ? canvas_.color565(180, 255, 120)
                                           : canvas_.color565(90, 235, 95);
        spawnParticle(120.0f + randRange(-16.0f, 16.0f), 222.0f,
                      randRange(-80.0f, 80.0f), randRange(-70.0f, -25.0f),
                      randRange(2.0f, 4.0f), randRange(0.45f, 0.70f),
                      ParticleType::VOMIT_DROP, col);
      }
    }
    break;
  }
  case EyeMood::LOVE: {
    particleEmitAcc_ += dt;
    if (particleEmitAcc_ >= 0.36f) {
      particleEmitAcc_ = 0.0f;
      spawnParticle(randRange(52.0f, 188.0f), randRange(60.0f, 100.0f),
                    randRange(-12.0f, 12.0f), randRange(-44.0f, -26.0f),
                    randRange(4.0f, 6.5f), randRange(1.0f, 1.5f),
                    ParticleType::HEART, canvas_.color565(255, 100, 165));
    }
    break;
  }
  case EyeMood::ANGRY:
  case EyeMood::FRUSTRATED:
    shakeX_ = randRange(-1.5f, 1.5f);
    shakeY_ = randRange(-1.0f, 1.0f);
    break;
  case EyeMood::SCARED:
    shakeX_ = randRange(-2.2f, 2.2f);
    shakeY_ = randRange(-1.5f, 1.5f);
    break;
  case EyeMood::COLD: {
    particleEmitAcc_ += dt;
    if (particleEmitAcc_ >= 0.32f) {
      particleEmitAcc_ = 0.0f;
      spawnParticle(randRange(45.0f, 195.0f), randRange(28.0f, 50.0f),
                    randRange(-8.0f, 8.0f), randRange(38.0f, 58.0f),
                    randRange(3.0f, 4.5f), 2.4f, ParticleType::SNOWFLAKE,
                    canvas_.color565(200, 245, 255));
    }
    break;
  }
  case EyeMood::CRYING: {
    particleEmitAcc_ += dt;
    if (particleEmitAcc_ >= 0.22f) {
      particleEmitAcc_ = 0.0f;
      bool leftSide = (random(0, 2) == 0);
      int i = leftSide ? 0 : 1;
      float tx = eyeX(i) + (leftSide ? -20.0f : 20.0f);
      float ty = eyeY(i) + cur_.eye[i].h * 0.35f;
      float vx = leftSide ? randRange(-20.0f, -4.0f) : randRange(4.0f, 20.0f);
      spawnParticle(tx, ty, vx, randRange(10.0f, 30.0f), 3.2f, 1.0f,
                    ParticleType::TEAR, thCol);
    }
    break;
  }
  case EyeMood::SLEEPY: {
    particleEmitAcc_ += dt;
    if (particleEmitAcc_ >= 0.75f && moodTimer_ > 1.2f) {
      particleEmitAcc_ = 0.0f;
      spawnParticle(170.0f, 92.0f, 20.0f, -30.0f,
                    (random(0, 2) == 0) ? 10.0f : 7.0f, 1.6f,
                    ParticleType::ZZZ, thCol);
    }
    break;
  }
  case EyeMood::FLY_CHASE: {
    flyTrailTimer_ += dt;
    if (flyTrailTimer_ >= 0.055f) {
      flyTrailTimer_ = 0.0f;
      float fx, fy;
      flyPos(fmodf(moodTimer_, 6.6f), fx, fy);
      flyTrailHead_ = (flyTrailHead_ + 1) % kFlyTrailLen;
      flyTrailX_[flyTrailHead_] = fx;
      flyTrailY_[flyTrailHead_] = fy;
    }
    break;
  }
  default:
    break;
  }
}

// =======================================================
// RENDER
// =======================================================
void RobotEyes::render() {
  canvas_.fillScreen(TFT_BLACK);

  const uint8_t cr = (uint8_t)colR_;
  const uint8_t cg = (uint8_t)colG_;
  const uint8_t cb = (uint8_t)colB_;
  const uint16_t col = canvas_.color565(cr, cg, cb);
  const float t = moodTimer_;

  switch (mood_) {
  case EyeMood::LOVE: {
    // Eilik heart-eyes with lub-dub beat
    float cyc = fmodf(globalTime_, 0.95f);
    float beat = 0.0f;
    if (cyc < 0.18f) {
      beat = sinf((cyc / 0.18f) * PI) * 0.15f;
    } else if (cyc > 0.24f && cyc < 0.42f) {
      beat = sinf(((cyc - 0.24f) / 0.18f) * PI) * 0.09f;
    }
    float sz = 34.0f * (1.0f + beat);
    uint16_t heartCol = canvas_.color565(255, 95, 165);
    uint16_t heartGlow = canvas_.color565(80, 25, 50);
    for (int i = 0; i < 2; ++i) {
      drawHeart(eyeX(i), eyeY(i) - 8.0f, sz + 5.0f, heartGlow);
      drawHeart(eyeX(i), eyeY(i) - 8.0f, sz, heartCol);
    }
    break;
  }
  case EyeMood::DRUNK:
    if (t >= 3.0f) {
      float spin = globalTime_ * 7.5f;
      drawSpiralEye(eyeX(0), eyeY(0), 27.0f, spin, false, col);
      drawSpiralEye(eyeX(1), eyeY(1), 27.0f, spin, true, col);
      for (int i = 0; i < 3; ++i) {
        float a = globalTime_ * 3.4f + i * (2.0f * PI / 3.0f);
        float sx = 120.0f + bounceX_ * 0.5f + cosf(a) * 52.0f;
        float sy = 50.0f + sinf(a) * 9.0f;
        uint16_t sCol =
            (sinf(a) > 0.0f) ? canvas_.color565(255, 225, 75) : col;
        drawSparkle4(sx, sy, 5.5f + sinf(a) * 2.0f, sCol);
      }
    } else {
      drawProceduralFace(cr, cg, cb);
    }
    break;
  case EyeMood::VOMIT:
    if (t >= 1.3f && t < 4.7f) {
      float p = t - 1.3f;
      uint16_t sick = canvas_.color565(120, 245, 105);
      drawChevronEye(eyeX(0), eyeY(0), 34.0f, 32.0f, true, sick);
      drawChevronEye(eyeX(1), eyeY(1), 34.0f, 32.0f, false, sick);

      // Bubbly green cascade gushing from below the eyes
      int mx = (int)roundf(120.0f + shakeX_);
      int yStart = (int)roundf(150.0f + shakeY_);
      float flowExtend = clampf(p / 0.25f, 0.0f, 1.0f);
      int yEnd = (int)lerpf((float)yStart, 238.0f, flowExtend);
      uint16_t outerGreen = canvas_.color565(85, 220, 90);
      uint16_t innerLime = canvas_.color565(165, 255, 130);
      uint16_t darkWave = canvas_.color565(35, 125, 45);
      canvas_.fillSmoothCircle(mx, yStart, 11, outerGreen);
      canvas_.fillSmoothCircle(mx, yStart, 5, innerLime);
      for (int y = yStart; y <= yEnd; y += 3) {
        float fy = (float)(y - yStart);
        float widen = 10.0f + fy * 0.15f + sinf(fy * 0.14f - p * 12.0f) * 3.0f;
        float sway = sinf(fy * 0.09f - p * 9.0f) * 4.0f;
        int cx = mx + (int)roundf(sway);
        int hw = imax(7, (int)roundf(widen));
        canvas_.fillRect(cx - hw, y, hw * 2, 4, outerGreen);
        canvas_.fillRect(cx - hw / 2, y, hw, 4, innerLime);
        if (sinf(fy * 0.25f - p * 16.0f) > 0.65f) {
          canvas_.fillRect(cx - hw + 3, y, (hw - 3) * 2, 2, darkWave);
        }
      }
      for (int i = 0; i < 6; ++i) {
        float tB = fmodf(p * 1.8f + i * 0.37f, 1.0f);
        int by = (int)lerpf((float)(yStart + 6), 230.0f, tB);
        int bx = mx + (int)(sinf(i * 2.4f + p * 6.0f) * 9.0f);
        canvas_.drawCircle(bx, by, 3, canvas_.color565(225, 255, 195));
      }
    } else {
      drawProceduralFace(cr, cg, cb);
      if (t >= 4.7f) {
        float u = (t - 4.7f) / 1.3f;
        drawSweatDrop(196, (int)lerpf(70.0f, 112.0f, easeInOutSine(u)), col);
      }
    }
    break;
  case EyeMood::DEAD_KO: {
    float sway = sinf(globalTime_ * 3.5f) * 2.0f;
    drawCrossXEye(eyeX(0), eyeY(0) + sway, 40.0f, col);
    drawCrossXEye(eyeX(1), eyeY(1) - sway, 40.0f, col);
    break;
  }
  case EyeMood::STARRY: {
    float p1 = 26.0f + 5.0f * sinf(globalTime_ * 9.0f);
    float p2 = 26.0f + 5.0f * cosf(globalTime_ * 9.0f);
    uint16_t gold = canvas_.color565(255, 225, 80);
    drawSparkle4(eyeX(0), eyeY(0), p1 + 4.0f, col);
    drawSparkle4(eyeX(0), eyeY(0), p1 * 0.72f, gold);
    drawSparkle4(eyeX(1), eyeY(1), p2 + 4.0f, col);
    drawSparkle4(eyeX(1), eyeY(1), p2 * 0.72f, gold);
    for (int i = 0; i < 4; ++i) {
      float a = globalTime_ * 2.6f + i * (PI * 0.5f);
      drawSparkle4(120.0f + cosf(a) * 86.0f, 120.0f + sinf(a) * 62.0f, 5.0f,
                   TFT_WHITE);
    }
    break;
  }
  case EyeMood::SCAN_GLITCH: {
    bool glitch = fmodf(t, 1.35f) > 1.18f;
    float gx = glitch ? randRange(-6.0f, 6.0f) : 0.0f;
    if (glitch) {
      drawProceduralFace(150, 20, 70, -6.0f, 0.0f);
      drawProceduralFace(20, 150, 130, 6.0f, 0.0f);
    }
    drawProceduralFace(cr, cg, cb, gx, 0.0f);
    float sweep = sinf(globalTime_ * 4.5f) * 14.0f;
    int sy = (int)roundf(eyeY(0) + sweep);
    for (int i = 0; i < 2; ++i) {
      int ex = (int)roundf(eyeX(i) + gx);
      canvas_.drawWideLine(ex - 36, sy, ex + 36, sy, 1.6f, TFT_BLACK);
    }
    break;
  }
  default:
    drawProceduralFace(cr, cg, cb);
    break;
  }

  renderOverlays(col);
  renderParticles();
}

void RobotEyes::renderOverlays(uint16_t col) {
  const float t = moodTimer_;
  const uint16_t pink = canvas_.color565(255, 115, 175);

  switch (mood_) {
  case EyeMood::FLY_CHASE: {
    float fx, fy;
    flyPos(fmodf(t, 6.6f), fx, fy);
    const ThemeColor &th = theme();
    for (int i = 0; i < kFlyTrailLen; ++i) {
      int idx = (flyTrailHead_ + 1 + i) % kFlyTrailLen;
      float alpha = (float)(i + 1) / (float)kFlyTrailLen * 0.40f;
      canvas_.fillCircle((int)roundf(flyTrailX_[idx]),
                         (int)roundf(flyTrailY_[idx]), 1,
                         scaleColor(th.r, th.g, th.b, alpha));
    }
    int ifx = (int)roundf(fx);
    int ify = (int)roundf(fy);
    bool wingUp = (((int)(globalTime_ * 28.0f)) & 1) == 0;
    uint16_t wingCol = canvas_.color565(225, 248, 255);
    if (wingUp) {
      canvas_.fillEllipse(ifx - 4, ify - 6, 3, 5, wingCol);
      canvas_.fillEllipse(ifx + 4, ify - 6, 3, 5, wingCol);
    } else {
      canvas_.fillEllipse(ifx - 6, ify - 2, 5, 2, wingCol);
      canvas_.fillEllipse(ifx + 6, ify - 2, 5, 2, wingCol);
    }
    canvas_.fillSmoothCircle(ifx, ify, 4, col);
    canvas_.fillCircle(ifx, ify, 2, TFT_BLACK);
    break;
  }
  case EyeMood::CHEERS: {
    float cyc = fmodf(t, 2.5f);
    float clinkFactor = 0.0f;
    float swing;
    if (cyc < 0.72f) {
      swing = easeOutCubic(cyc / 0.72f);
    } else if (cyc < 1.15f) {
      float u = (cyc - 0.72f) / 0.43f;
      swing = 1.0f - sinf(u * PI) * 0.16f;
      clinkFactor = 1.0f - u;
    } else if (cyc < 1.95f) {
      swing = 1.0f;
    } else {
      swing = 1.0f - easeInOutSine((cyc - 1.95f) / 0.55f);
    }
    float leftMugX = lerpf(62.0f, 100.0f, swing) + shakeX_;
    float rightMugX = lerpf(178.0f, 140.0f, swing) + shakeX_;
    float mugY = lerpf(192.0f, 178.0f, swing) + shakeY_;
    float tilt = lerpf(0.06f, 0.34f, swing);
    drawBeerMug(leftMugX, mugY, tilt, 1.0f, true, col);
    drawBeerMug(rightMugX, mugY, -tilt, 1.0f, false, col);
    if (clinkFactor > 0.08f) {
      int sx = (int)roundf(120.0f + shakeX_);
      int sy = (int)roundf(150.0f + shakeY_);
      uint16_t rayCol = canvas_.color565(255, 225, 95);
      for (int i = 0; i < 7; ++i) {
        float a = -PI * 0.88f + (i / 6.0f) * PI * 0.76f;
        int r0 = (int)(8.0f + (1.0f - clinkFactor) * 8.0f);
        int r1 = (int)(r0 + 11.0f * clinkFactor);
        canvas_.drawWideLine(sx + (int)(cosf(a) * r0), sy + (int)(sinf(a) * r0),
                             sx + (int)(cosf(a) * r1), sy + (int)(sinf(a) * r1),
                             1.3f, rayCol);
      }
    }
    break;
  }
  case EyeMood::DRUNK:
    drawOledBlushTicks(eyeX(0) - 10.0f, eyeY(0) + 46.0f, pink);
    drawOledBlushTicks(eyeX(1) + 10.0f, eyeY(1) + 46.0f, pink);
    break;
  case EyeMood::LOVE:
  case EyeMood::SHY:
    drawOledBlushTicks(eyeX(0) - 6.0f, eyeY(0) + 44.0f, pink);
    drawOledBlushTicks(eyeX(1) + 6.0f, eyeY(1) + 44.0f, pink);
    break;
  case EyeMood::ANGRY: {
    float pulse = 0.85f + 0.22f * sinf(globalTime_ * 14.0f);
    drawAngerVein(188.0f + shakeX_, 58.0f + shakeY_, pulse,
                  canvas_.color565(255, 110, 95));
    break;
  }
  case EyeMood::SURPRISED:
    if (((int)(globalTime_ * 12.0f) & 1) == 0 && t < 1.5f) {
      for (int i = 0; i < 8; ++i) {
        float a = i * (2.0f * PI / 8.0f) + 0.2f;
        int x0 = (int)(kScreenCx + cosf(a) * 104.0f);
        int y0 = (int)(kScreenCy + sinf(a) * 104.0f);
        int x1 = (int)(kScreenCx + cosf(a) * 113.0f);
        int y1 = (int)(kScreenCy + sinf(a) * 113.0f);
        canvas_.drawWideLine(x0, y0, x1, y1, 1.4f, col);
      }
    }
    break;
  case EyeMood::CONFUSED:
    canvas_.setTextDatum(middle_center);
    canvas_.setTextFont(4);
    canvas_.setTextSize(1);
    canvas_.setTextColor(col);
    canvas_.drawString("?", 200, (int)(58.0f + sinf(globalTime_ * 5.0f) * 4.0f));
    break;
  case EyeMood::SCARED:
    drawSweatDrop(200 + (int)shakeX_,
                  70 + (int)(fmodf(globalTime_ * 20.0f, 18.0f)), col);
    break;
  case EyeMood::WINK:
    if (fmodf(t, 2.1f) < 1.35f) drawSparkle4(204.0f, 70.0f, 7.0f, col);
    break;
  case EyeMood::THINKING: {
    int activeDot = ((int)(globalTime_ * 3.0f)) % 4;
    for (int i = 0; i < 3; ++i) {
      int dx = 168 + i * 11;
      int dy = 52 - (i == activeDot ? 3 : 0);
      canvas_.fillSmoothCircle(dx, dy, (i <= activeDot) ? 3 : 1, col);
    }
    break;
  }
  case EyeMood::COOL_SHADES: {
    float drop = easeOutCubic(clampf(t / 0.55f, 0.0f, 1.0f));
    int sy = (int)roundf(lerpf(32.0f, 118.0f, drop));
    uint16_t frameCol = canvas_.color565(225, 240, 255);
    uint16_t lensCol = canvas_.color565(16, 22, 32);
    canvas_.fillRect(102, sy - 10, 36, 7, frameCol);
    canvas_.drawWideLine(30, sy - 10, 44, sy - 8, 2.5f, frameCol);
    canvas_.drawWideLine(196, sy - 8, 210, sy - 10, 2.5f, frameCol);
    canvas_.fillRoundRect(42, sy - 18, 66, 38, 10, frameCol);
    canvas_.fillRoundRect(45, sy - 15, 60, 32, 8, lensCol);
    canvas_.fillRoundRect(132, sy - 18, 66, 38, 10, frameCol);
    canvas_.fillRoundRect(135, sy - 15, 60, 32, 8, lensCol);
    float sw = fmodf(t * 1.4f, 1.6f);
    if (drop > 0.95f && sw < 0.7f) {
      int ox = (int)lerpf(-18.0f, 34.0f, sw / 0.7f);
      canvas_.drawWideLine(62 + ox, sy - 12, 50 + ox, sy + 12, 2.2f, TFT_WHITE);
      canvas_.drawWideLine(152 + ox, sy - 12, 140 + ox, sy + 12, 2.2f,
                           TFT_WHITE);
    }
    break;
  }
  case EyeMood::MUSIC_EQ: {
    for (int i = 0; i < 7; ++i) {
      float ph = globalTime_ * (7.5f + i * 1.3f) + i * 1.1f;
      int h = 8 + (int)((0.5f + 0.5f * sinf(ph)) * 34.0f);
      int bx = 64 + i * 17;
      int by = 192 - h;
      uint16_t bc = (i % 2 == 0) ? col : canvas_.color565(255, 110, 210);
      canvas_.fillRoundRect(bx, by, 11, h, 4, bc);
    }
    break;
  }
  case EyeMood::LOW_BATT: {
    int bx = 86, by = 160, bw = 64, bh = 28;
    bool flash = (((int)(globalTime_ * 3.0f)) & 1) == 0;
    uint16_t rim = flash ? canvas_.color565(255, 85, 65)
                         : canvas_.color565(180, 185, 200);
    canvas_.drawRoundRect(bx, by, bw, bh, 5, rim);
    canvas_.fillRect(bx + bw, by + 8, 5, 12, rim);
    int fillW = 8 + (int)(fmodf(globalTime_ * 0.45f, 1.0f) * (bw - 14));
    uint16_t fillCol = (fillW < 20) ? canvas_.color565(255, 70, 50)
                                    : canvas_.color565(65, 235, 120);
    canvas_.fillRoundRect(bx + 3, by + 3, fillW, bh - 6, 3, fillCol);
    canvas_.fillTriangle(122, by + 4, 112, by + 15, 119, by + 15, TFT_WHITE);
    canvas_.fillTriangle(117, by + 13, 126, by + 13, 116, by + 24, TFT_WHITE);
    break;
  }
  default:
    break;
  }
}
