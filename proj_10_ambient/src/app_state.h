#pragma once
#include <Arduino.h>

enum AmbientScene {
  SCENE_KOI = 0,
  SCENE_FIRE,
  SCENE_LAVA,
  SCENE_RADIO_CTRL,
  SCENE_QR_CONNECT,
  SCENE_COUNT
};

enum WifiModeType {
  NET_OFF = 0,
  NET_AP = 1,
  NET_STA = 2
};

extern const char *kSceneNames[SCENE_COUNT];

extern volatile int gScene;
extern volatile int gBrightnessIdx;
extern volatile bool gAutoCycle;
extern unsigned long gLastAutoMs;

extern WifiModeType gWifiMode;
extern bool gStaConnected;
extern String gStaIp;
extern bool gBleEnabled;
extern bool gBleConnected;

extern int gQrTab;
extern bool gQrDirty;
extern uint8_t gLastAppliedBright;

extern String gToastText;
extern unsigned long gToastUntil;
extern volatile bool gApplyBrightness;

extern bool gTouching;
extern bool gWasTouching;
extern float gTouchX;
extern float gTouchY;
extern unsigned long gLastTouchMs;

void showToast(const String &msg, unsigned long ms = 1200);
String stateJson();
void setScene(int s);
void setBrightnessIndex(int idx);
void processCommand(String cmd);
