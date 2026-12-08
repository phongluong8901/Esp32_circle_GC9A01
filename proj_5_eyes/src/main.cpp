#include <Arduino.h>
#include "connect_hub.h"
#include "display_config.h"
#include "eye_renderer.h"
#include "naruto_eye.h"
#include "parallel_render.h"

LGFX tft;
LGFX_Sprite canvas(&tft);

RobotEyes eyes2d(canvas);
NarutoEye narutoEye(canvas);
ConnectHub connectHub(canvas);

enum class ScreenMode : uint8_t {
  SCREEN_2D = 0,
  SCREEN_NARUTO = 1,
  SCREEN_CONNECT = 2,
  COUNT = 3
};

static ScreenMode gScreen = ScreenMode::SCREEN_2D;
static bool gSleeping = false;

static const uint8_t kBrightnessLevels[] = {64, 128, 192, 255};
static int gBrightnessIdx = 2; // Mac dinh ~75%

static unsigned long gToastUntil = 0;
static String gToastText = "";

static void showToast(const String &msg, unsigned long ms = 1350) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static const char *screenTitle(ScreenMode m) {
  switch (m) {
  case ScreenMode::SCREEN_2D:      return "Man 1: 2D Eilik";
  case ScreenMode::SCREEN_NARUTO:  return "Man 2: Naruto";
  case ScreenMode::SCREEN_CONNECT: return "Man 3: WiFi/BLE";
  default:                         return "Screen";
  }
}

static void showCurrentItemToast() {
  if (gScreen == ScreenMode::SCREEN_2D) {
    int idx = (int)eyes2d.currentMood() + 1;
    int total = (int)EyeMood::COUNT;
    showToast(String(idx) + "/" + String(total) + " " +
              moodName(eyes2d.currentMood()));
  } else if (gScreen == ScreenMode::SCREEN_NARUTO) {
    int idx = (int)narutoEye.currentEye() + 1;
    int total = (int)NarutoEyeType::COUNT;
    showToast(String(idx) + "/" + String(total) + " " +
              narutoEyeName(narutoEye.currentEye()));
  }
}

static void switchScreen(ScreenMode next) {
  gScreen = (ScreenMode)((uint8_t)next % (uint8_t)ScreenMode::COUNT);
  showToast(screenTitle(gScreen), 1450);
}

static void nextScreen() {
  switchScreen((ScreenMode)(((uint8_t)gScreen + 1) % (uint8_t)ScreenMode::COUNT));
}

static void prevScreen() {
  uint8_t cnt = (uint8_t)ScreenMode::COUNT;
  switchScreen((ScreenMode)(((uint8_t)gScreen + cnt - 1) % cnt));
}

static void nextItem() {
  if (gScreen == ScreenMode::SCREEN_2D) {
    eyes2d.nextMood(true);
    showCurrentItemToast();
  } else if (gScreen == ScreenMode::SCREEN_NARUTO) {
    narutoEye.nextEye(true);
    showCurrentItemToast();
  }
}

static void prevItem() {
  if (gScreen == ScreenMode::SCREEN_2D) {
    eyes2d.prevMood(true);
    showCurrentItemToast();
  } else if (gScreen == ScreenMode::SCREEN_NARUTO) {
    narutoEye.prevEye(true);
    showCurrentItemToast();
  }
}

static void setBrightnessIdx(int idx) {
  if (idx < 0) idx = 0;
  if (idx > 3) idx = 3;
  gBrightnessIdx = idx;
  if (!gSleeping) {
    tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
  }
  int pct = (kBrightnessLevels[gBrightnessIdx] * 100 + 127) / 255;
  showToast("Do sang: " + String(pct) + "%");
}

static void toggleSleep() {
  gSleeping = !gSleeping;
  if (gSleeping) {
    tft.setBrightness(0);
    tft.fillScreen(TFT_BLACK);
    Serial.println("[Power] Screen SLEEP");
  } else {
    tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
    showToast("Da bat man hinh", 1000);
    Serial.println("[Power] Screen WAKE");
  }
}

static void toggleAutoAll() {
  bool nextAuto = !eyes2d.autoMode();
  eyes2d.setAutoMode(nextAuto);
  narutoEye.setAutoMode(nextAuto);
  showToast(nextAuto ? "AUTO: ON" : "GIU HIEU UNG");
}

static void printHelp() {
  Serial.println("==========================================");
  Serial.println("ESP32-S3 Robot Eyes (3 Man: 2D / Naruto / WiFi+BLE)");
  Serial.println("  s1 / s2 / s3   - Chon Man 1 / Man 2 / Man 3");
  Serial.println("  m1:<n> / m2:<n>- Chon truc tiep mat 2D / Naruto");
  Serial.println("  next / prev    - Chuyen mat trong man hien tai");
  Serial.println("  wifi / ble     - Bat/tat Wi-Fi AP / BLE UART");
  Serial.println("  style / color  - Doi Eilik/Vector & mau mat");
  Serial.println("  auto           - Bat/tat tu dong chuyen");
  Serial.println("  bright+ / -    - Tang/giam do sang");
  Serial.println("  sleep          - Tat/bat man hinh");
  Serial.println("==========================================");
}

static void executeCommand(const String &raw) {
  String cmd = raw;
  cmd.trim();
  if (cmd.isEmpty()) return;

  if (gSleeping && cmd != "sleep") {
    toggleSleep();
  }

  if (cmd == "help" || cmd == "list") {
    printHelp();
  } else if (cmd == "s1") {
    switchScreen(ScreenMode::SCREEN_2D);
  } else if (cmd == "s2") {
    switchScreen(ScreenMode::SCREEN_NARUTO);
  } else if (cmd == "s3") {
    switchScreen(ScreenMode::SCREEN_CONNECT);
  } else if (cmd == "screen") {
    nextScreen();
  } else if (cmd == "next") {
    nextItem();
  } else if (cmd == "prev") {
    prevItem();
  } else if (cmd == "auto") {
    toggleAutoAll();
  } else if (cmd == "style") {
    eyes2d.nextStyle();
    showToast(String("Style: ") + eyes2d.styleName());
  } else if (cmd == "color") {
    eyes2d.nextTheme();
    showToast(String("Mau: ") + eyes2d.theme().name);
  } else if (cmd == "bright+" || cmd == "bright") {
    setBrightnessIdx((gBrightnessIdx + 1) % 4);
  } else if (cmd == "bright-") {
    setBrightnessIdx((gBrightnessIdx + 3) % 4);
  } else if (cmd == "wifi") {
    connectHub.toggleWifi();
    showToast(connectHub.wifiEnabled() ? "WiFi AP: ON" : "WiFi AP: OFF");
  } else if (cmd == "ble") {
    connectHub.toggleBle();
    showToast(connectHub.bleEnabled() ? "BLE: ON" : "BLE: OFF");
  } else if (cmd == "sleep") {
    toggleSleep();
  } else if (cmd.startsWith("m1:")) {
    int val = cmd.substring(3).toInt();
    if (val >= 0 && val < (int)EyeMood::COUNT) {
      gScreen = ScreenMode::SCREEN_2D;
      eyes2d.setMood((EyeMood)val, true);
      showCurrentItemToast();
    }
  } else if (cmd.startsWith("m2:")) {
    int val = cmd.substring(3).toInt();
    if (val >= 0 && val < (int)NarutoEyeType::COUNT) {
      gScreen = ScreenMode::SCREEN_NARUTO;
      narutoEye.setEye((NarutoEyeType)val, true);
      showCurrentItemToast();
    }
  } else {
    bool isDigits = true;
    for (size_t i = 0; i < cmd.length(); ++i) {
      if (!isDigit(cmd[i])) {
        isDigits = false;
        break;
      }
    }
    if (isDigits) {
      int val = cmd.toInt();
      if (gScreen == ScreenMode::SCREEN_2D && val < (int)EyeMood::COUNT) {
        eyes2d.setMood((EyeMood)val, true);
        showCurrentItemToast();
      } else if (gScreen == ScreenMode::SCREEN_NARUTO &&
                 val < (int)NarutoEyeType::COUNT) {
        narutoEye.setEye((NarutoEyeType)val, true);
        showCurrentItemToast();
      }
    }
  }
}

static void handleSerialCommands() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      executeCommand(line);
      line = "";
    } else {
      line += c;
    }
  }
}

struct ButtonState {
  bool down = false;
  bool longHandled = false;
  unsigned long downMs = 0;
};

static void handleButtons(unsigned long now) {
  static ButtonState bUp, bDown, bPw;

  auto pollBtn = [&](int pin, ButtonState &b, unsigned long longMs,
                     void (*onShort)(), void (*onLong)()) {
    bool pressed = (digitalRead(pin) == LOW);
    if (pressed && !b.down) {
      b.down = true;
      b.longHandled = false;
      b.downMs = now;
    } else if (pressed && b.down && !b.longHandled) {
      if (now - b.downMs >= longMs) {
        b.longHandled = true;
        if (onLong) onLong();
      }
    } else if (!pressed && b.down) {
      if (!b.longHandled && (now - b.downMs >= 30)) {
        if (gSleeping) {
          toggleSleep();
        } else if (onShort) {
          onShort();
        }
      }
      b.down = false;
    }
  };

  // SW_UP: short = Brightness +, long (600ms) = Color/Style
  pollBtn(
      SW_UP, bUp, 600,
      []() { setBrightnessIdx(gBrightnessIdx + 1); },
      []() {
        if (gSleeping) {
          toggleSleep();
          return;
        }
        if (eyes2d.themeIndex() == kThemeCount - 1) {
          eyes2d.nextStyle();
          showToast(String("Style: ") + eyes2d.styleName());
        } else {
          eyes2d.nextTheme();
          showToast(String("Mau: ") + eyes2d.theme().name);
        }
      });

  // SW_DOWN: short = Brightness -, long (600ms) = Toggle Auto
  pollBtn(
      SW_DOWN, bDown, 600,
      []() { setBrightnessIdx(gBrightnessIdx - 1); },
      []() {
        if (gSleeping) {
          toggleSleep();
          return;
        }
        toggleAutoAll();
      });

  // SW_PW: short = Switch Screen, long (800ms) = Sleep / Wake
  pollBtn(SW_PW, bPw, 800, nextScreen, toggleSleep);
}

static void handleTouch(unsigned long now) {
  static bool touching = false;
  static bool trackingLook = false;
  static uint16_t startX = 0, startY = 0;
  static uint16_t lastX = 0, lastY = 0;
  static int maxMove = 0;
  static unsigned long startMs = 0;
  static unsigned long lastSeenMs = 0;

  static uint8_t centerTapCount = 0;
  static unsigned long firstCenterTapMs = 0;

  uint16_t tx = 0, ty = 0;
  bool pressed = tft.getTouch(&tx, &ty);

  if (gSleeping) {
    if (pressed) {
      toggleSleep();
      delay(220);
    }
    return;
  }

  if (pressed) {
    lastSeenMs = now;
    if (!touching) {
      touching = true;
      trackingLook = false;
      startX = tx;
      startY = ty;
      lastX = tx;
      lastY = ty;
      maxMove = 0;
      startMs = now;
    } else {
      lastX = tx;
      lastY = ty;
      int adx = abs((int)lastX - (int)startX);
      int ady = abs((int)lastY - (int)startY);
      int mv = (adx > ady) ? adx : ady;
      if (mv > maxMove) maxMove = mv;

      // Hold relatively still > 320ms to enter live finger-look (Man 1 & 2)
      if (!trackingLook && (now - startMs > 320) && maxMove < 18 &&
          gScreen != ScreenMode::SCREEN_CONNECT) {
        trackingLook = true;
      }
      if (trackingLook) {
        if (gScreen == ScreenMode::SCREEN_2D) {
          if (eyes2d.currentMood() == EyeMood::IDLE) {
            eyes2d.setLookTargetFromTouch(lastX, lastY);
          }
        } else if (gScreen == ScreenMode::SCREEN_NARUTO) {
          narutoEye.setLookTargetFromTouch(lastX, lastY);
        }
      }
    }
  } else if (touching && (now - lastSeenMs >= 55)) {
    touching = false;
    bool wasTracking = trackingLook;
    trackingLook = false;
    eyes2d.clearTouchLook();
    narutoEye.clearTouchLook();

    unsigned long dur = lastSeenMs - startMs;
    int dx = (int)lastX - (int)startX;
    int dy = (int)lastY - (int)startY;

    if (!wasTracking && dur < 1200 && (abs(dx) >= 24 || abs(dy) >= 24)) {
      if (abs(dy) > abs(dx)) {
        if (dy < 0) {
          nextScreen();
        } else {
          prevScreen();
        }
      } else {
        if (dx < 0) {
          nextItem();
        } else {
          prevItem();
        }
      }
    } else if (!wasTracking && dur < 450 && maxMove < 24) {
      if (gScreen == ScreenMode::SCREEN_CONNECT) {
        String msg;
        if (connectHub.handleTap(startX, startY, msg)) {
          showToast(msg, 1400);
        }
      } else if (gScreen == ScreenMode::SCREEN_2D && startY < 56) {
        eyes2d.nextStyle();
        showToast(String("Style: ") + eyes2d.styleName());
      } else if (startX > 175) {
        nextItem();
      } else if (startX < 65) {
        prevItem();
      } else {
        if (gScreen == ScreenMode::SCREEN_2D) {
          if (now - firstCenterTapMs > 1500) {
            centerTapCount = 0;
            firstCenterTapMs = now;
          }
          centerTapCount++;
          if (centerTapCount >= 3) {
            centerTapCount = 0;
            eyes2d.setMood(
                (random(0, 2) == 0) ? EyeMood::ANGRY : EyeMood::SURPRISED,
                true);
          } else {
            eyes2d.setMood((centerTapCount == 1) ? EyeMood::HAPPY_CURVE
                                                 : EyeMood::LOVE,
                           true);
          }
          showCurrentItemToast();
        } else if (gScreen == ScreenMode::SCREEN_NARUTO) {
          narutoEye.triggerSpinBurst();
        }
      }
    }
  }
}

static void drawToastOverlay() {
  if (millis() < gToastUntil && !gToastText.isEmpty()) {
    const int x = 44;
    const int y = 18;
    const int w = 152;
    const int h = 22;
    uint16_t borderCol =
        (gScreen == ScreenMode::SCREEN_2D)
            ? canvas.color565(eyes2d.theme().r, eyes2d.theme().g,
                              eyes2d.theme().b)
            : ((gScreen == ScreenMode::SCREEN_NARUTO)
                   ? canvas.color565(240, 50, 60)
                   : canvas.color565(0, 215, 255));
    canvas.fillRoundRect(x, y, w, h, 11, canvas.color565(12, 14, 20));
    canvas.drawRoundRect(x, y, w, h, 11, borderCol);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, y + h / 2);

    // 3-dot screen indicator at bottom
    for (int i = 0; i < (int)ScreenMode::COUNT; ++i) {
      int dx = 104 + i * 16;
      bool active = ((int)gScreen == i);
      canvas.fillSmoothCircle(dx, 224, active ? 4 : 2,
                              active ? borderCol : canvas.color565(75, 82, 95));
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(250);

  pinMode(SW_UP, INPUT_PULLUP);
  pinMode(SW_PW, INPUT_PULLUP);
  pinMode(SW_DOWN, INPUT_PULLUP);

  randomSeed((uint32_t)esp_random());

  tft.init();
  tft.setRotation(0);
  tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    Serial.println("[ERR] Khong tao duoc PSRAM sprite!");
  }

  gfx::ParallelRenderer::instance().begin();

  eyes2d.begin();
  narutoEye.begin();
  connectHub.begin(executeCommand);

  showToast(screenTitle(gScreen), 1600);
  printHelp();
}

void loop() {
  static unsigned long lastMs = millis();
  unsigned long frameStart = millis();
  float dt = (float)(frameStart - lastMs) / 1000.0f;
  lastMs = frameStart;
  if (dt < 0.001f) dt = 0.001f;
  if (dt > 0.06f) dt = 0.06f;

  handleSerialCommands();
  handleButtons(frameStart);
  handleTouch(frameStart);

  // Keep Wi-Fi Web Server & BLE UART responsive on every screen
  connectHub.update(dt);

  if (gSleeping) {
    delay(35);
    return;
  }

  switch (gScreen) {
  case ScreenMode::SCREEN_2D:
    eyes2d.update(dt);
    eyes2d.render();
    break;
  case ScreenMode::SCREEN_NARUTO:
    narutoEye.update(dt);
    narutoEye.render();
    break;
  case ScreenMode::SCREEN_CONNECT:
    connectHub.render();
    break;
  default:
    break;
  }

  drawToastOverlay();
  canvas.pushSprite(0, 0);

  unsigned long elapsed = millis() - frameStart;
  if (elapsed < 18) {
    delay(18 - elapsed);
  }
}
