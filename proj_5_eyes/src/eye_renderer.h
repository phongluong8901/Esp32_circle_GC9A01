#pragma once

#include "eye_types.h"
#include <LovyanGFX.hpp>

// Vector / Eilik style procedural robot eyes - no mouth, expression is
// carried entirely by eye shape, eyelids, gaze and spring physics.
class RobotEyes {
public:
  explicit RobotEyes(LGFX_Sprite &canvas);

  void begin();
  void update(float dt);
  void render();

  void setMood(EyeMood mood, bool fromUser = true);
  void nextMood(bool fromUser = true);
  void prevMood(bool fromUser = true);
  EyeMood currentMood() const { return mood_; }

  void setAutoMode(bool enabled);
  bool autoMode() const { return autoMode_; }

  void nextTheme();
  int themeIndex() const { return themeIdx_; }
  const ThemeColor &theme() const { return kThemes[themeIdx_]; }

  // Eilik (smooth OLED glow) <-> Vector (teal + scanlines)
  void nextStyle();
  bool vectorStyle() const { return vectorStyle_; }
  const char *styleName() const { return vectorStyle_ ? "Vector" : "Eilik"; }

  void setLookTargetFromTouch(int tx, int ty);
  void clearTouchLook();

private:
  LGFX_Sprite &canvas_;

  // Mood & scheduler state
  EyeMood mood_ = EyeMood::IDLE;
  float moodTimer_ = 0.0f;
  float moodDuration_ = 2.4f;
  int showcaseIdx_ = 0;
  bool autoMode_ = true;
  float autoPauseTimer_ = 0.0f;
  int themeIdx_ = 0;
  bool vectorStyle_ = false;

  // Spring-animated face (current, velocity, target)
  FaceShape cur_;
  FaceShape vel_;
  FaceShape tgt_;

  // Un-sprung per-frame offsets (fast bounces, orbits, shivers)
  float bounceX_ = 0.0f;
  float bounceY_ = 0.0f;

  // Smoothed eye color
  float colR_ = 105.0f, colG_ = 228.0f, colB_ = 255.0f;
  float colTR_ = 105.0f, colTG_ = 228.0f, colTB_ = 255.0f;

  // Natural blinking & saccades
  float blinkTimer_ = 1.4f;
  float blinkPhase_ = -1.0f;
  bool doubleBlinkPending_ = false;
  float saccadeTimer_ = 1.1f;
  float lookTargetX_ = 0.0f;
  float lookTargetY_ = 0.0f;
  float lookX_ = 0.0f;
  float lookY_ = 0.0f;
  bool touchLookActive_ = false;
  float touchLookHold_ = 0.0f;

  // Global animation clock & shake
  float globalTime_ = 0.0f;
  float shakeX_ = 0.0f;
  float shakeY_ = 0.0f;

  // Fly chase trail ring buffer
  static constexpr int kFlyTrailLen = 7;
  float flyTrailX_[kFlyTrailLen] = {};
  float flyTrailY_[kFlyTrailLen] = {};
  float flyTrailTimer_ = 0.0f;
  int flyTrailHead_ = 0;

  // Particle pool (fixed size, no heap alloc)
  static constexpr int kMaxParticles = 36;
  Particle particles_[kMaxParticles];
  float particleEmitAcc_ = 0.0f;
  bool clinkBurstDone_ = false;

  // Color helpers
  uint16_t scaleColor(uint8_t r, uint8_t g, uint8_t b, float factor) const;

  // Particle helpers
  void clearParticles();
  void spawnParticle(float x, float y, float vx, float vy, float size,
                     float maxLife, ParticleType type, uint16_t color);
  void updateParticles(float dt);
  void renderParticles();

  // Procedural eye engine
  void rasterEye(float cx, float cy, float w, float h, float r,
                 const EyeShape &lid, float innerDir,
                 uint8_t cr, uint8_t cg, uint8_t cb);
  void drawProceduralFace(uint8_t cr, uint8_t cg, uint8_t cb,
                          float offX = 0.0f, float offY = 0.0f);
  float eyeX(int i) const;
  float eyeY(int i) const;
  void buildTarget();
  void stepSpring(float dt);
  static void flyPos(float t, float &fx, float &fy);

  // Prop primitives (Eilik-style icon eyes & effects)
  void drawOledBlushTicks(float cx, float cy, uint16_t col);
  void drawHeart(float cx, float cy, float size, uint16_t col);
  void drawSparkle4(float cx, float cy, float size, uint16_t col);
  void drawTiltedQuad(float x0, float y0, float x1, float y1,
                      float x2, float y2, float x3, float y3, uint16_t col);
  void drawBeerMug(float cx, float cy, float angleRad, float scale,
                   bool handleOnLeft, uint16_t outlineCol);
  void drawSpiralEye(float cx, float cy, float maxR, float spinOffset,
                     bool reverseDir, uint16_t col);
  void drawChevronEye(float cx, float cy, float w, float h, bool pointRight,
                      uint16_t col);
  void drawCrossXEye(float cx, float cy, float size, uint16_t col);
  void drawAngerVein(float cx, float cy, float scale, uint16_t col);
  void drawSweatDrop(int sx, int sy, uint16_t col);

  // Mood logic
  void onEnterMood(EyeMood m);
  float defaultDurationFor(EyeMood m) const;
  void updateScheduler(float dt);
  void updateBlinkAndSaccade(float dt);
  void emitMoodEffects(float dt);
  void renderOverlays(uint16_t col);
};
