#include <Arduino.h>
#include "app_state.h"
#include "config.h"
#include "display.h"
#include "net_control.h"
#include "scenes.h"

static void handleInputs(unsigned long now) {
  static unsigned long lastBtnMs = 0;
  static unsigned long lastRippleMs = 0;
  static unsigned long lastTapMs = 0;

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      setScene(gScene + 1);
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      setScene(gScene - 1);
      lastBtnMs = now;
    } else if (digitalRead(SW_PW) == LOW) {
      setBrightnessIndex(gBrightnessIdx + 1);
      lastBtnMs = now;
    }
  }

  uint16_t tx = 0, ty = 0;
  if (tft.getTouch(&tx, &ty)) {
    bool justTapped = !gWasTouching && (now - lastTapMs > 260);
    gTouching = true;
    gWasTouching = true;
    gTouchX = tx;
    gTouchY = ty;
    gLastTouchMs = now;

    if (gScene == SCENE_KOI && now - lastRippleMs > 180) {
      spawnRipple(tx, ty);
      lastRippleMs = now;
    } else if (gScene == SCENE_RADIO_CTRL && justTapped) {
      lastTapMs = now;
      if (ty >= 54 && ty <= 122) {
        WifiModeType nextMode = (gWifiMode == NET_AP)
                                    ? NET_STA
                                    : (gWifiMode == NET_STA ? NET_OFF : NET_AP);
        setWifiMode(nextMode);
      } else if (ty >= 124 && ty <= 194) {
        setBleEnabled(!gBleEnabled);
      }
    } else if (gScene == SCENE_QR_CONNECT && justTapped) {
      lastTapMs = now;
      gQrTab = (gQrTab + 1) % 3;
      gQrDirty = true;
    }
  } else {
    gTouching = false;
    gWasTouching = false;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(SW_UP, INPUT_PULLUP);
  pinMode(SW_PW, INPUT_PULLUP);
  pinMode(SW_DOWN, INPUT_PULLUP);
  randomSeed(esp_random());

  initDisplay(kBrightnessLevels[gBrightnessIdx]);
  gLastAppliedBright = kBrightnessLevels[gBrightnessIdx];

  initScenes();
  setupWebServer();
  setupBle();

  gLastAutoMs = millis();
  Serial.println("JXL+ ESP32-S3 Ambient Desk Toy (Modular WiFi AP/STA + BLE) READY");
  showToast("HO CA KOI", 1400);
}

void loop() {
  unsigned long now = millis();
  handleNetworkLoop();
  handleInputs(now);

  // Tu dong sang 100% khi vao man hinh QR de quet cho nhanh
  uint8_t targetBright =
      (gScene == SCENE_QR_CONNECT) ? 255 : kBrightnessLevels[gBrightnessIdx];
  if (gApplyBrightness || targetBright != gLastAppliedBright) {
    gApplyBrightness = false;
    gLastAppliedBright = targetBright;
    tft.setBrightness(targetBright);
  }

  // Auto cycle chi chuyen trong 3 canh ambient (0..2)
  if (gAutoCycle && gScene < 3 && (now - gLastAutoMs >= kAutoIntervalMs)) {
    setScene((gScene + 1) % 3);
  }

  bool showToastNow = (now < gToastUntil && !gToastText.isEmpty());
  static bool prevToastVisible = false;
  if (prevToastVisible && !showToastNow) {
    gQrDirty = true;
  }
  prevToastVisible = showToastNow;

  float t = now * 0.001f;
  bool needPush = true;
  switch (gScene) {
  case SCENE_KOI:        renderKoiPond(t, now); break;
  case SCENE_FIRE:       renderFireplace(t); break;
  case SCENE_LAVA:       renderLavaLamp(t); break;
  case SCENE_RADIO_CTRL: renderRadioCtrl(); break;
  case SCENE_QR_CONNECT:
    if (gQrDirty || showToastNow) {
      renderQrConnect();
      gQrDirty = false;
    } else {
      needPush = false;
    }
    break;
  default:
    renderKoiPond(t, now);
    break;
  }

  if (needPush) {
    if (gScene < 3 && gBleConnected) {
      canvas.fillCircle(120, 226, 3, canvas.color565(60, 170, 255));
    }

    if (showToastNow) {
      canvas.fillRoundRect(52, 18, 136, 24, 10, canvas.color565(14, 20, 30));
      canvas.drawRoundRect(52, 18, 136, 24, 10, TFT_CYAN);
      canvas.setTextDatum(middle_center);
      canvas.setTextFont(2);
      canvas.setTextColor(TFT_WHITE);
      canvas.drawString(gToastText, 120, 30);
    }

    canvas.pushSprite(0, 0);
  }

  unsigned long elapsed = millis() - now;
  if (elapsed < 18) delay(18 - elapsed);
}
