#pragma once

#include <LovyanGFX.hpp>
#include <stdint.h>

enum class NarutoEyeType : uint8_t {
  SHARINGAN_1 = 0,
  SHARINGAN_2,
  SHARINGAN_3,
  MS_ITACHI,
  MS_SASUKE,
  EMS_SASUKE,
  MS_KAKASHI,
  MS_SHISUI,
  MS_MADARA,
  RINNEGAN,
  RINNE_SHARINGAN,
  BYAKUGAN,
  TENSEIGAN,
  SAGE_MODE,
  KURAMA,
  COUNT
};

inline const char *narutoEyeName(NarutoEyeType t) {
  switch (t) {
  case NarutoEyeType::SHARINGAN_1:     return "Sharingan 1";
  case NarutoEyeType::SHARINGAN_2:     return "Sharingan 2";
  case NarutoEyeType::SHARINGAN_3:     return "Sharingan 3";
  case NarutoEyeType::MS_ITACHI:       return "MS Itachi";
  case NarutoEyeType::MS_SASUKE:       return "MS Sasuke";
  case NarutoEyeType::EMS_SASUKE:      return "EMS Sasuke";
  case NarutoEyeType::MS_KAKASHI:      return "MS Kakashi";
  case NarutoEyeType::MS_SHISUI:       return "MS Shisui";
  case NarutoEyeType::MS_MADARA:       return "MS Madara";
  case NarutoEyeType::RINNEGAN:        return "Rinnegan";
  case NarutoEyeType::RINNE_SHARINGAN: return "Rinne Shar.";
  case NarutoEyeType::BYAKUGAN:        return "Byakugan";
  case NarutoEyeType::TENSEIGAN:       return "Tenseigan";
  case NarutoEyeType::SAGE_MODE:       return "Sage Mode";
  case NarutoEyeType::KURAMA:          return "Kurama";
  default:                             return "Naruto Eye";
  }
}

class NarutoEye {
public:
  explicit NarutoEye(LGFX_Sprite &canvas);

  void begin();
  void update(float dt);
  void render();

  void setEye(NarutoEyeType t, bool fromUser = true);
  void nextEye(bool fromUser = true);
  void prevEye(bool fromUser = true);
  NarutoEyeType currentEye() const { return type_; }

  void triggerSpinBurst();

  void setAutoMode(bool enabled) { autoMode_ = enabled; autoPause_ = 0.0f; }
  bool autoMode() const { return autoMode_; }

  void setLookTargetFromTouch(int tx, int ty);
  void clearTouchLook() { touchLookActive_ = false; }

private:
  LGFX_Sprite &canvas_;
  LGFX_Sprite irisTex_; // Pre-baked 240x240 PSRAM texture for ~60 FPS rotation
  bool texReady_ = false;
  int bakedVar_ = -1;

  NarutoEyeType type_ = NarutoEyeType::SHARINGAN_3;
  bool autoMode_ = true;
  float autoPause_ = 0.0f;
  float eyeTimer_ = 0.0f;

  float rotDeg_ = 0.0f;
  float spinBoost_ = 0.0f;
  float pulseTime_ = 0.0f;

  float lx_ = 0.0f, ly_ = 0.0f;
  float lxTgt_ = 0.0f, lyTgt_ = 0.0f;
  float saccadeTimer_ = 1.4f;
  bool touchLookActive_ = false;
  float touchLookHold_ = 0.0f;

  float blinkTimer_ = 2.6f;
  float blinkPhase_ = -1.0f;
  bool doubleBlink_ = false;

  struct BakeParams {
    uint16_t *buf;
    int var;
    float madC[3], madS[3];
  };

  void bakeCurrentTexture();
  static void bakeRows(int yStart, int yEnd, void *ctx);
};
