#pragma once

#include <stdint.h>

enum class EyeMood : uint8_t {
  IDLE = 0,
  EYE_ROLL,
  FLY_CHASE,
  HAPPY_CURVE,
  CHEERS,
  DRUNK,
  VOMIT,
  LOVE,
  ANGRY,
  SLEEPY,
  SURPRISED,
  SCAN_GLITCH,
  SAD,
  CRYING,
  SUSPICIOUS,
  CONFUSED,
  SCARED,
  FRUSTRATED,
  WINK,
  SHY,
  LAUGH,
  COLD,
  THINKING,
  DEAD_KO,
  COOL_SHADES,
  STARRY,
  MUSIC_EQ,
  LOW_BATT,
  COUNT
};

inline const char *moodName(EyeMood m) {
  switch (m) {
  case EyeMood::IDLE:        return "Tu nhien";
  case EyeMood::EYE_ROLL:    return "Dao mat tron";
  case EyeMood::FLY_CHASE:   return "Ruoi bay qua";
  case EyeMood::HAPPY_CURVE: return "Cong mat";
  case EyeMood::CHEERS:      return "Cung ly";
  case EyeMood::DRUNK:       return "Say";
  case EyeMood::VOMIT:       return "Non";
  case EyeMood::LOVE:        return "Yeu thuong";
  case EyeMood::ANGRY:       return "Gian du";
  case EyeMood::SLEEPY:      return "Buon ngu";
  case EyeMood::SURPRISED:   return "Ngac nhien";
  case EyeMood::SCAN_GLITCH: return "Cyber Scan";
  case EyeMood::SAD:         return "Buon";
  case EyeMood::CRYING:      return "Khoc";
  case EyeMood::SUSPICIOUS:  return "Nghi ngo";
  case EyeMood::CONFUSED:    return "Boi roi";
  case EyeMood::SCARED:      return "So hai";
  case EyeMood::FRUSTRATED:  return "Kho chiu";
  case EyeMood::WINK:        return "Nhay mat";
  case EyeMood::SHY:         return "Ngai ngung";
  case EyeMood::LAUGH:       return "Cuoi nac";
  case EyeMood::COLD:        return "Run lanh";
  case EyeMood::THINKING:    return "Dang nghi";
  case EyeMood::DEAD_KO:     return "Xiu KO";
  case EyeMood::COOL_SHADES: return "Kinh ram";
  case EyeMood::STARRY:      return "Mat sao";
  case EyeMood::MUSIC_EQ:    return "Quay nhac";
  case EyeMood::LOW_BATT:    return "Sac pin";
  default:                   return "Eye";
  }
}

struct ThemeColor {
  const char *name;
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

static constexpr int kThemeCount = 5;
static constexpr ThemeColor kThemes[kThemeCount] = {
    {"Eilik Ice",   105, 228, 255},
    {"Vector Teal", 0,   225, 195},
    {"Pure OLED",   235, 248, 255},
    {"Amber",       255, 195, 65},
    {"Sakura",      255, 130, 190},
};

enum class ParticleType : uint8_t {
  HEART = 0,
  SPARKLE,
  BUBBLE,
  FOAM_DROP,
  VOMIT_DROP,
  ZZZ,
  STAR,
  SHOCK_DOT,
  TEAR,
  SNOWFLAKE
};

struct Particle {
  bool active = false;
  float x = 0.0f;
  float y = 0.0f;
  float vx = 0.0f;
  float vy = 0.0f;
  float size = 4.0f;
  float life = 0.0f;
  float maxLife = 1.0f;
  ParticleType type = ParticleType::SPARKLE;
  uint16_t color = 0xFFFF;
};

// Parametric eye shape (Vector ProceduralFace style). All floats so the
// whole face can be tweened with a spring as a flat float array.
//  ox, oy   : per-eye offset (px)
//  w, h, r  : rounded-rect size & corner radius (px)
//  upY      : upper lid coverage from top (fraction of h)
//  upSlope  : upper lid tilt, + = lower on inner side (angry), - = sad
//  upBend   : upper lid curve, + = lower in the middle
//  loY      : lower lid coverage from bottom (fraction of h)
//  loSlope  : lower lid tilt, + = higher on inner side
//  loBend   : lower lid curve, + = pushed up in middle (happy arch)
struct EyeShape {
  float ox = 0.0f;
  float oy = 0.0f;
  float w = 62.0f;
  float h = 72.0f;
  float r = 20.0f;
  float upY = 0.0f;
  float upSlope = 0.0f;
  float upBend = 0.0f;
  float loY = 0.0f;
  float loSlope = 0.0f;
  float loBend = 0.0f;
};

struct FaceShape {
  EyeShape eye[2];
  float gx = 0.0f; // global gaze offset X
  float gy = 0.0f; // global gaze offset Y
};

static constexpr int kFaceFloats = sizeof(FaceShape) / sizeof(float);
