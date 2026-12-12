#include "app_state.h"
#include "config.h"
#include "net_control.h"
#include <WiFi.h>

const char *kSceneNames[SCENE_COUNT] = {
    "HO CA KOI", "LO SUOI", "DEN LAVA", "WIFI & BLE", "QUET MA QR"};

volatile int gScene = SCENE_KOI;
volatile int gBrightnessIdx = 2;
volatile bool gAutoCycle = false;
unsigned long gLastAutoMs = 0;

WifiModeType gWifiMode = NET_AP;
bool gStaConnected = false;
String gStaIp = "";
bool gBleEnabled = true;
bool gBleConnected = false;

int gQrTab = 0;
bool gQrDirty = true;
uint8_t gLastAppliedBright = 0;

String gToastText = "";
unsigned long gToastUntil = 0;
volatile bool gApplyBrightness = false;

bool gTouching = false;
bool gWasTouching = false;
float gTouchX = 120.0f;
float gTouchY = 120.0f;
unsigned long gLastTouchMs = 0;

void showToast(const String &msg, unsigned long ms) {
  gToastText = msg;
  gToastUntil = millis() + ms;
  gQrDirty = true;
}

String stateJson() {
  String ip = "";
  if (gWifiMode == NET_STA) {
    ip = gStaIp;
  } else if (gWifiMode == NET_AP) {
    ip = WiFi.softAPIP().toString();
  }
  return String("{\"scene\":") + String((int)gScene) +
         ",\"bright\":" + String((int)gBrightnessIdx) +
         ",\"auto\":" + (gAutoCycle ? "1" : "0") +
         ",\"wifi\":" + String((int)gWifiMode) +
         ",\"ip\":\"" + ip + "\"" +
         ",\"ble_on\":" + (gBleEnabled ? "1" : "0") +
         ",\"ble\":" + (gBleConnected ? "1" : "0") + "}";
}

void setScene(int s) {
  gScene = (s + SCENE_COUNT) % SCENE_COUNT;
  gLastAutoMs = millis();
  gQrDirty = true;
  gApplyBrightness = true;
  showToast(kSceneNames[gScene]);
  notifyBleState();
}

void setBrightnessIndex(int idx) {
  gBrightnessIdx = (idx + 4) % 4;
  gApplyBrightness = true;
  int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
  showToast("BRIGHT " + String(pct) + "%");
  notifyBleState();
}

void processCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd == "S0" || cmd == "0") setScene(0);
  else if (cmd == "S1" || cmd == "1") setScene(1);
  else if (cmd == "S2" || cmd == "2") setScene(2);
  else if (cmd == "S3" || cmd == "3") setScene(3);
  else if (cmd == "S4" || cmd == "4") setScene(4);
  else if (cmd == "NEXT" || cmd == "N") setScene(gScene + 1);
  else if (cmd == "PREV" || cmd == "P") setScene(gScene - 1);
  else if (cmd == "W1") setWifiMode(NET_AP);
  else if (cmd == "W2") setWifiMode(NET_STA);
  else if (cmd == "W0") setWifiMode(NET_OFF);
  else if (cmd == "E1") setBleEnabled(true);
  else if (cmd == "E0") setBleEnabled(false);
  else if (cmd == "B0") setBrightnessIndex(0);
  else if (cmd == "B1") setBrightnessIndex(1);
  else if (cmd == "B2") setBrightnessIndex(2);
  else if (cmd == "B3") setBrightnessIndex(3);
  else if (cmd == "A1") {
    gAutoCycle = true;
    gLastAutoMs = millis();
    showToast("AUTO: ON");
    notifyBleState();
  } else if (cmd == "A0") {
    gAutoCycle = false;
    showToast("AUTO: OFF");
    notifyBleState();
  }
}
