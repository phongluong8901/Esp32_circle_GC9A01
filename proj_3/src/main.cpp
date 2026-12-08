#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// =======================================================
// PINOUT CHUAN CUA BO JXL-ESP32S3-SPI
// =======================================================
#define LCD_SCLK 3
#define LCD_MOSI 10
#define LCD_MISO -1
#define LCD_DC   18
#define LCD_CS   2
#define LCD_RST  21
#define LCD_BL   42

#define TP_SDA   8
#define TP_SCL   9
#define TP_INT   11
#define TP_RST   0

#define SW_UP    14
#define SW_PW    15
#define SW_DOWN  16

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
  lgfx::Light_PWM _light_instance;
  lgfx::Touch_CST816S _touch_instance;

public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 80000000;
      cfg.freq_read = 20000000;
      cfg.spi_3wire = true;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = LCD_SCLK;
      cfg.pin_mosi = LCD_MOSI;
      cfg.pin_miso = LCD_MISO;
      cfg.pin_dc = LCD_DC;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs = LCD_CS;
      cfg.pin_rst = LCD_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 240;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert = true;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel_instance.config(cfg);
    }

    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = LCD_BL;
      cfg.invert = false;
      cfg.freq = 5000;
      cfg.pwm_channel = 1;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }

    {
      auto cfg = _touch_instance.config();
      cfg.x_min = 0;
      cfg.x_max = 239;
      cfg.y_min = 0;
      cfg.y_max = 239;
      cfg.pin_int = TP_INT;
      cfg.pin_rst = TP_RST;
      cfg.bus_shared = false;
      cfg.i2c_port = 0;
      cfg.i2c_addr = 0x15;
      cfg.pin_sda = TP_SDA;
      cfg.pin_scl = TP_SCL;
      cfg.freq = 400000;
      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }

    setPanel(&_panel_instance);
  }
};

LGFX tft;
LGFX_Sprite canvas(&tft);

enum Mood {
  MOOD_CUTE = 0,
  MOOD_HAPPY,
  MOOD_SLEEPY,
  MOOD_ANGRY,
  MOOD_LOVE,
  MOOD_SURPRISED,
  MOOD_COUNT
};

static const char *kMoodNames[MOOD_COUNT] = {
    "CUTE", "HAPPY", "SLEEPY", "ANGRY", "LOVE", "WOW!"};

static int gMood = MOOD_CUTE;
static const uint8_t kBrightnessLevels[] = {60, 125, 195, 255};
static int gBrightnessIdx = 2;

// Trang thai chuyen dong muot (lerp)
static float gLookX = 0.0f, gLookY = 0.0f;
static float gTargetX = 0.0f, gTargetY = 0.0f;
static float gBlinkOpen = 1.0f; // 1.0 = mo hoan toan, 0.0 = nham mat
static bool gBlinking = false;
static unsigned long gBlinkStartMs = 0;
static unsigned long gNextBlinkMs = 2500;
static unsigned long gNextSaccadeMs = 1800;
static unsigned long gLastTouchMs = 0;
static unsigned long gPetStartMs = 0;
static bool gPetting = false;
static bool gIsTouching = false;
static int gTouchX = 120, gTouchY = 120;

static String gToastText = "";
static unsigned long gToastUntil = 0;

struct Particle {
  float x, y, vy, alpha;
  bool active;
};
static Particle gParticles[6];

static void showToast(const String &text, unsigned long ms = 1200) {
  gToastText = text;
  gToastUntil = millis() + ms;
}

static void spawnParticle(float x, float y) {
  for (auto &p : gParticles) {
    if (!p.active) {
      p.x = x;
      p.y = y;
      p.vy = -0.9f - (random(0, 8) * 0.1f);
      p.alpha = 1.0f;
      p.active = true;
      break;
    }
  }
}

static void drawHeart(int cx, int cy, int size, uint16_t color) {
  int r = size / 2;
  canvas.fillCircle(cx - r / 2, cy - r / 3, r / 2 + 1, color);
  canvas.fillCircle(cx + r / 2, cy - r / 3, r / 2 + 1, color);
  canvas.fillTriangle(cx - r - 1, cy - r / 6, cx + r + 1, cy - r / 6, cx,
                      cy + r + 2, color);
}

static void drawBlush(int lx, int rx, int y) {
  uint16_t pink = canvas.color565(255, 85, 140);
  canvas.fillEllipse(lx - 14, y + 32, 12, 6, pink);
  canvas.fillEllipse(rx + 14, y + 32, 12, 6, pink);
}

static void drawCuteEye(int cx, int cy, int w, int h, float openRatio,
                        uint16_t mainCol, uint16_t glowCol) {
  int curH = max(6, (int)(h * openRatio));
  int rad = min(w / 2, curH / 2);

  // Vien sang nhe quanh mat
  canvas.fillRoundRect(cx - w / 2 - 2, cy - curH / 2 - 2, w + 4, curH + 4,
                       rad + 2, glowCol);
  // Phan mat chinh
  canvas.fillRoundRect(cx - w / 2, cy - curH / 2, w, curH, rad, mainCol);

  // 2 dom sang long lanh khi mat dang mo
  if (openRatio > 0.45f) {
    canvas.fillCircle(cx - w / 5, cy - curH / 5, max(4, w / 8), TFT_WHITE);
    canvas.fillCircle(cx + w / 5, cy + curH / 6, max(2, w / 16),
                      canvas.color565(220, 250, 255));
  }
}

static void drawHappyEye(int cx, int cy, int r, uint16_t col) {
  // Vong cung cuoi cong hinh ^
  canvas.fillArc(cx, cy + 12, r + 6, r - 6, 200, 340, col);
  // Bo tron 2 dau cung
  float a1 = 200.0f * DEG_TO_RAD;
  float a2 = 340.0f * DEG_TO_RAD;
  canvas.fillCircle(cx + (int)(cosf(a1) * r), cy + 12 + (int)(sinf(a1) * r), 6,
                    col);
  canvas.fillCircle(cx + (int)(cosf(a2) * r), cy + 12 + (int)(sinf(a2) * r), 6,
                    col);
}

static void drawSleepyEye(int cx, int cy, int w, int h, uint16_t col) {
  int curH = h / 2 + 4;
  canvas.fillRoundRect(cx - w / 2, cy - curH / 2 + 8, w, curH, 14, col);
  // Mi tren sup xuong
  canvas.fillRect(cx - w / 2 - 2, cy - h / 2 - 4, w + 4, h / 2 + 4, TFT_BLACK);
  canvas.drawWideLine(cx - w / 2 - 2, cy + 2, cx + w / 2 + 2, cy + 2, 3.0f,
                      canvas.color565(170, 150, 255));
}

static void drawAngryEye(int cx, int cy, int w, int h, bool isLeft,
                         float openRatio, uint16_t col) {
  int curH = max(8, (int)(h * openRatio));
  canvas.fillRoundRect(cx - w / 2, cy - curH / 2, w, curH, 14, col);
  // Cat cheo long may giận du
  if (isLeft) {
    canvas.fillTriangle(cx - w / 2 - 4, cy - h / 2 - 6, cx + w / 2 + 6,
                        cy - h / 2 - 6, cx + w / 2 + 6, cy - 2, TFT_BLACK);
  } else {
    canvas.fillTriangle(cx - w / 2 - 6, cy - h / 2 - 6, cx + w / 2 + 4,
                        cy - h / 2 - 6, cx - w / 2 - 6, cy - 2, TFT_BLACK);
  }
  if (openRatio > 0.5f) {
    canvas.fillCircle(cx + (isLeft ? 4 : -4), cy + 6, 5, TFT_YELLOW);
  }
}

static void drawSurprisedEye(int cx, int cy, int r, uint16_t col,
                             float jitterX, float jitterY) {
  canvas.fillCircle(cx, cy, r, col);
  canvas.fillCircle(cx + (int)jitterX, cy + (int)jitterY, r / 3, TFT_BLACK);
  canvas.fillCircle(cx - r / 3, cy - r / 3, 6, TFT_WHITE);
}

static void updateBlinkAndIdle(unsigned long now) {
  // Tu dong chop mat tu nhien
  if (!gBlinking && now >= gNextBlinkMs) {
    gBlinking = true;
    gBlinkStartMs = now;
  }
  if (gBlinking) {
    unsigned long dt = now - gBlinkStartMs;
    if (dt < 85) {
      gBlinkOpen = 1.0f - (dt / 85.0f);
    } else if (dt < 140) {
      gBlinkOpen = 0.0f;
    } else if (dt < 230) {
      gBlinkOpen = (dt - 140) / 90.0f;
    } else {
      gBlinkOpen = 1.0f;
      gBlinking = false;
      // Thinh thoang chop doi 2 cai cho de thuong
      gNextBlinkMs = now + ((random(0, 5) == 0) ? 180 : random(2200, 5200));
    }
  }

  // Liec mat ngau nhien khi ranh (> 2 giay khong cham)
  if (!gIsTouching && (now - gLastTouchMs > 2000) && now >= gNextSaccadeMs) {
    if (random(0, 3) == 0) {
      gTargetX = 0.0f;
      gTargetY = 0.0f;
    } else {
      gTargetX = random(-22, 23);
      gTargetY = random(-14, 15);
    }
    gNextSaccadeMs = now + random(1400, 3400);
  }

  // Lerp muot theo muc tieu
  float speed = gIsTouching ? 0.28f : 0.12f;
  gLookX += (gTargetX - gLookX) * speed;
  gLookY += (gTargetY - gLookY) * speed;
}

static void handleInputs(unsigned long now) {
  static unsigned long lastBtnMs = 0;

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      gMood = (gMood + 1) % MOOD_COUNT;
      showToast(kMoodNames[gMood]);
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      gMood = (gMood + MOOD_COUNT - 1) % MOOD_COUNT;
      showToast(kMoodNames[gMood]);
      lastBtnMs = now;
    } else if (digitalRead(SW_PW) == LOW) {
      gBrightnessIdx = (gBrightnessIdx + 1) % 4;
      tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
      int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
      showToast("BRIGHT " + String(pct) + "%");
      lastBtnMs = now;
    }
  }

  uint16_t tx = 0, ty = 0;
  if (tft.getTouch(&tx, &ty)) {
    gIsTouching = true;
    gTouchX = tx;
    gTouchY = ty;
    gLastTouchMs = now;

    // Liec mat theo ngon tay
    gTargetX = constrain((tx - 120) * 0.30f, -26.0f, 26.0f);
    gTargetY = constrain((ty - 120) * 0.25f, -20.0f, 20.0f);

    // Xoa dau (vung tren y < 85) > 350ms -> vui/tim bay!
    if (ty < 85) {
      if (!gPetting) {
        gPetStartMs = now;
        gPetting = true;
      } else if (now - gPetStartMs > 350 && random(0, 6) == 0) {
        spawnParticle(tx + random(-14, 15), ty);
      }
    } else {
      gPetting = false;
    }
  } else {
    gIsTouching = false;
    gPetting = false;
  }
}

static void renderFrame(unsigned long now) {
  float t = now * 0.001f;
  int activeMood = (gPetting && (now - gPetStartMs > 350)) ? MOOD_HAPPY : gMood;

  // Hieu ung tho nhe (bobbing)
  float bobY = sinf(t * (activeMood == MOOD_SLEEPY ? 1.5f : 2.6f)) * 3.5f;
  float shakeX = (activeMood == MOOD_ANGRY) ? sinf(t * 48.0f) * 2.5f : 0.0f;

  canvas.fillScreen(TFT_BLACK);

  // Vien anh sang mong theo cam xuc
  uint16_t rimCol = canvas.color565(0, 60, 80);
  if (activeMood == MOOD_HAPPY) rimCol = canvas.color565(0, 90, 75);
  else if (activeMood == MOOD_SLEEPY) rimCol = canvas.color565(55, 35, 95);
  else if (activeMood == MOOD_ANGRY) rimCol = canvas.color565(130, 20, 10);
  else if (activeMood == MOOD_LOVE) rimCol = canvas.color565(120, 20, 60);
  else if (activeMood == MOOD_SURPRISED) rimCol = canvas.color565(110, 95, 10);
  canvas.drawCircle(120, 120, 118, rimCol);

  // Tam 2 mat + hieu ung phoi canh nhe khi liec
  int lx = 76 + (int)(gLookX + shakeX);
  int rx = 164 + (int)(gLookX + shakeX);
  int ey = 112 + (int)(gLookY + bobY);

  int leftScale = (int)(gLookX * -0.15f);
  int rightScale = (int)(gLookX * 0.15f);

  switch (activeMood) {
  case MOOD_CUTE: {
    uint16_t mainCol = canvas.color565(0, 225, 255);
    uint16_t glowCol = canvas.color565(0, 75, 105);
    drawCuteEye(lx, ey, 50 + leftScale, 68 + leftScale, gBlinkOpen, mainCol,
                glowCol);
    drawCuteEye(rx, ey, 50 + rightScale, 68 + rightScale, gBlinkOpen, mainCol,
                glowCol);
    // Mieng cuoi nho xinh
    canvas.fillArc(120 + (int)(gLookX * 0.5f), ey + 42, 16, 13, 25, 155,
                   mainCol);
    break;
  }

  case MOOD_HAPPY: {
    uint16_t col = canvas.color565(40, 255, 200);
    int bounce = (int)(fabsf(sinf(t * 5.0f)) * -6.0f);
    drawHappyEye(lx, ey + bounce, 24, col);
    drawHappyEye(rx, ey + bounce, 24, col);
    drawBlush(lx, rx, ey + bounce);
    canvas.fillArc(120 + (int)(gLookX * 0.4f), ey + 36 + bounce, 22, 17, 15,
                   165, col);
    break;
  }

  case MOOD_SLEEPY: {
    uint16_t col = canvas.color565(135, 120, 255);
    drawSleepyEye(lx, ey + 6, 52, 54, col);
    drawSleepyEye(rx, ey + 6, 52, 54, col);
    // Mieng ngap nho hinh oval
    int yawnR = 6 + (int)(sinf(t * 1.5f) * 3.0f);
    canvas.fillCircle(120, ey + 48, yawnR, canvas.color565(90, 75, 170));
    // Chu Z z z bay len
    static unsigned long lastZ = 0;
    if (now - lastZ > 900) {
      lastZ = now;
      spawnParticle(170 + random(-8, 9), 78);
    }
    break;
  }

  case MOOD_ANGRY: {
    uint16_t col = canvas.color565(255, 55, 35);
    drawAngryEye(lx, ey, 52, 60, true, gBlinkOpen, col);
    drawAngryEye(rx, ey, 52, 60, false, gBlinkOpen, col);
    // Mieng cau co
    canvas.fillArc(120 + (int)shakeX, ey + 64, 20, 16, 210, 330, col);
    break;
  }

  case MOOD_LOVE: {
    float pulse = 1.0f + sinf(t * 7.5f) * 0.14f;
    int sz = (int)(44 * pulse);
    uint16_t heartCol = canvas.color565(255, 50, 120);
    drawHeart(lx, ey, sz, heartCol);
    drawHeart(rx, ey, sz, heartCol);
    drawBlush(lx, rx, ey);
    canvas.fillArc(120, ey + 42, 18, 14, 20, 160, heartCol);
    static unsigned long lastHeart = 0;
    if (now - lastHeart > 650) {
      lastHeart = now;
      spawnParticle(random(70, 170), 80);
    }
    break;
  }

  case MOOD_SURPRISED: {
    uint16_t col = canvas.color565(255, 220, 40);
    float jx = sinf(t * 35.0f) * 2.0f;
    float jy = cosf(t * 29.0f) * 2.0f;
    drawSurprisedEye(lx, ey, 30, col, jx, jy);
    drawSurprisedEye(rx, ey, 30, col, -jx, jy);
    // Mieng chu O ngac nhien
    canvas.drawCircle(120, ey + 52, 11, col);
    canvas.drawCircle(120, ey + 52, 10, col);
    break;
  }
  }

  // Cap nhat & ve hat hieu ung (Zzz hoac tim bay)
  for (auto &p : gParticles) {
    if (!p.active) continue;
    p.y += p.vy;
    p.alpha -= 0.015f;
    if (p.alpha <= 0.0f || p.y < 16) {
      p.active = false;
      continue;
    }
    if (activeMood == MOOD_SLEEPY) {
      canvas.setTextDatum(middle_center);
      canvas.setTextFont(2);
      canvas.setTextColor(canvas.color565(180, 165, 255));
      canvas.drawString("Z", (int)p.x, (int)p.y);
    } else {
      drawHeart((int)p.x, (int)p.y, 12, canvas.color565(255, 80, 150));
    }
  }

  // Vong gợn nhẹ tại vị trí chạm tay
  if (gIsTouching) {
    canvas.drawCircle(gTouchX, gTouchY, 10, canvas.color565(100, 220, 255));
  }

  // Thong bao ten cam xuc / do sang
  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(65, 196, 110, 24, 10, canvas.color565(18, 22, 32));
    canvas.drawRoundRect(65, 196, 110, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 208);
  }

  canvas.pushSprite(0, 0);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(SW_UP, INPUT_PULLUP);
  pinMode(SW_PW, INPUT_PULLUP);
  pinMode(SW_DOWN, INPUT_PULLUP);

  randomSeed(esp_random());

  tft.init();
  tft.setRotation(0);
  tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    Serial.println("[ERR] PSRAM sprite allocation failed!");
  }

  Serial.println("=========================================");
  Serial.println("JXL+ ESP32-S3 Robot Pet Eyes 60FPS (proj_3)");
  Serial.printf("Free PSRAM: %lu bytes\n", (unsigned long)ESP.getFreePsram());
  Serial.println("SW_UP/SW_DOWN: Doi cam xuc | SW_PW: Do sang");
  Serial.println("Cham man hinh: Liec mat | Xoa dinh dau: Vui!");
  Serial.println("=========================================");
  showToast("HI! ^-^", 1500);
}

void loop() {
  unsigned long frameStart = millis();

  handleInputs(frameStart);
  updateBlinkAndIdle(frameStart);
  renderFrame(frameStart);

  // Giu nhip ~60 FPS (16ms/frame)
  unsigned long elapsed = millis() - frameStart;
  if (elapsed < 16) {
    delay(16 - elapsed);
  }
}
