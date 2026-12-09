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

enum Scene {
  SCENE_FLOATING = 0,
  SCENE_HI,
  SCENE_TURBO,
  SCENE_COOLING,
  SCENE_MUSIC,
  SCENE_STARRY,
  SCENE_COUNT
};

static const char *kSceneNames[SCENE_COUNT] = {
    "Floating", "Hi!", "Turbo 45W", "Cooling", "Music Vibe", "Starry"};

static int gScene = SCENE_FLOATING;
static unsigned long gSceneEnterMs = 0;
static bool gAutoCycle = true;
static constexpr unsigned long kAutoCycleMs = 12000;

static const uint8_t kBrightnessLevels[] = {65, 130, 195, 255};
static int gBrightnessIdx = 2;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static float gBlink = 1.0f;
static bool gBlinking = false;
static unsigned long gBlinkStart = 0;
static unsigned long gNextBlink = 2400;

static void showToast(const String &msg, unsigned long ms = 1100) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static void switchScene(int nextScene, bool showLabel = true) {
  gScene = (nextScene + SCENE_COUNT) % SCENE_COUNT;
  gSceneEnterMs = millis();
  if (showLabel) {
    showToast(kSceneNames[gScene]);
  }
}

enum EyeStyle { EYE_NORMAL, EYE_HAPPY, EYE_WINK_R, EYE_COOL, EYE_STAR };

static void drawAnkerRobotHead(int cx, int cy, float scale, EyeStyle style,
                               float lookX, float lookY, uint16_t eyeCol,
                               bool headphones = false) {
  int rx = (int)(44 * scale);
  int ry = (int)(34 * scale);

  if (headphones) {
    uint16_t hpCol = canvas.color565(0, 210, 255);
    canvas.drawArc(cx, cy - (int)(4 * scale), rx + 6, rx + 2, 190, 350, hpCol);
    canvas.fillRoundRect(cx - rx - 9, cy - 10, 10, 22, 4, hpCol);
    canvas.fillRoundRect(cx + rx - 1, cy - 10, 10, 22, 4, hpCol);
  }

  canvas.fillEllipse(cx, cy + 2, rx + 2, ry + 2, canvas.color565(55, 115, 155));
  canvas.fillEllipse(cx, cy, rx, ry, canvas.color565(215, 238, 252));
  canvas.fillEllipse(cx - (int)(6 * scale), cy - (int)(13 * scale),
                     (int)(rx * 0.65f), (int)(ry * 0.32f), TFT_WHITE);

  int vx = (int)(rx * 0.78f);
  int vy = (int)(ry * 0.62f);
  int vcy = cy + (int)(3 * scale);
  canvas.fillEllipse(cx, vcy, vx, vy, canvas.color565(10, 16, 26));
  canvas.drawEllipse(cx, vcy, vx, vy, canvas.color565(45, 75, 110));

  int exOff = (int)(14 * scale);
  int lx = cx - exOff + (int)(lookX * scale);
  int rxp = cx + exOff + (int)(lookX * scale);
  int ey = vcy + (int)(lookY * scale);
  uint16_t glowCol = canvas.color565(0, 70, 95);

  if (style == EYE_HAPPY) {
    int er = max(5, (int)(9 * scale));
    canvas.fillArc(lx, ey + 4, er + 2, er - 2, 200, 340, eyeCol);
    canvas.fillArc(rxp, ey + 4, er + 2, er - 2, 200, 340, eyeCol);
  } else if (style == EYE_WINK_R) {
    int ew = max(6, (int)(12 * scale));
    int eh = max(3, (int)(16 * scale * gBlink));
    canvas.fillRoundRect(lx - ew / 2, ey - eh / 2, ew, eh, ew / 2, eyeCol);
    int er = max(5, (int)(8 * scale));
    canvas.fillArc(rxp, ey + 4, er + 2, er - 2, 200, 340, eyeCol);
  } else if (style == EYE_COOL) {
    int ew = max(8, (int)(14 * scale));
    int eh = max(4, (int)(7 * scale));
    canvas.fillRoundRect(lx - ew / 2, ey - eh / 2, ew, eh, 3, eyeCol);
    canvas.fillRoundRect(rxp - ew / 2, ey - eh / 2, ew, eh, 3, eyeCol);
  } else if (style == EYE_STAR) {
    int er = max(5, (int)(9 * scale));
    canvas.fillCircle(lx, ey, er + 2, glowCol);
    canvas.fillCircle(rxp, ey, er + 2, glowCol);
    canvas.fillCircle(lx, ey, er, eyeCol);
    canvas.fillCircle(rxp, ey, er, eyeCol);
    canvas.fillCircle(lx - 2, ey - 2, max(2, er / 3), TFT_WHITE);
    canvas.fillCircle(rxp - 2, ey - 2, max(2, er / 3), TFT_WHITE);
  } else {
    int ew = max(6, (int)(11 * scale));
    int eh = max(3, (int)(16 * scale * gBlink));
    canvas.fillRoundRect(lx - ew / 2 - 1, ey - eh / 2 - 1, ew + 2, eh + 2,
                         ew / 2 + 1, glowCol);
    canvas.fillRoundRect(rxp - ew / 2 - 1, ey - eh / 2 - 1, ew + 2, eh + 2,
                         ew / 2 + 1, glowCol);
    canvas.fillRoundRect(lx - ew / 2, ey - eh / 2, ew, eh, ew / 2, eyeCol);
    canvas.fillRoundRect(rxp - ew / 2, ey - eh / 2, ew, eh, ew / 2, eyeCol);
    if (gBlink > 0.5f) {
      canvas.fillCircle(lx - 2, ey - eh / 4, max(1, (int)(2 * scale)), TFT_WHITE);
      canvas.fillCircle(rxp - 2, ey - eh / 4, max(1, (int)(2 * scale)), TFT_WHITE);
    }
  }
}

static void drawSparkleStar(int cx, int cy, int r, uint16_t col) {
  canvas.drawFastHLine(cx - r, cy, r * 2 + 1, col);
  canvas.drawFastVLine(cx, cy - r, r * 2 + 1, col);
  int d = r / 2;
  canvas.fillCircle(cx, cy, max(1, r / 4), TFT_WHITE);
  canvas.drawLine(cx - d, cy - d, cx + d, cy + d, col);
  canvas.drawLine(cx - d, cy + d, cx + d, cy - d, col);
}

static void renderFloating(float t) {
  canvas.fillScreen(TFT_BLACK);
  canvas.drawCircle(120, 120, 118, canvas.color565(0, 70, 55));

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(4);
  canvas.setTextColor(canvas.color565(225, 245, 255));
  canvas.drawString("Floating", 104, 72);

  for (int i = 0; i < 5; i++) {
    float phase = fmodf(t * (0.45f + i * 0.1f) + i * 0.23f, 1.0f);
    int bx = 55 + i * 32 + (int)(sinf(t * 2.0f + i) * 6.0f);
    int by = 185 - (int)(phase * 135.0f);
    int br = 2 + (i % 3);
    canvas.drawCircle(bx, by, br, canvas.color565(0, 190, 175));
  }

  const int bx = 42, by = 138, bw = 156, bh = 18;
  canvas.fillRoundRect(bx, by, bw, bh, 9, canvas.color565(12, 32, 28));
  canvas.drawRoundRect(bx, by, bw, bh, 9, canvas.color565(0, 225, 155));

  float prog = 0.55f + 0.35f * sinf(t * 0.9f);
  int fillW = max(18, (int)((bw - 6) * prog));
  canvas.fillRoundRect(bx + 3, by + 3, fillW, bh - 6, 6,
                       canvas.color565(0, 230, 140));
  int shimX = bx + 6 + (int)(fmodf(t * 95.0f, (float)max(20, fillW - 14)));
  canvas.fillRoundRect(shimX, by + 4, 14, bh - 8, 4,
                       canvas.color565(170, 255, 230));

  int bobY = (int)(sinf(t * 3.0f) * 6.0f);
  int rx = 154 + (int)(cosf(t * 1.4f) * 6.0f);
  int ry = 112 + bobY;
  drawAnkerRobotHead(rx, ry, 0.72f, EYE_NORMAL, sinf(t) * 3.0f, -1.0f,
                     TFT_CYAN);

  canvas.setTextFont(2);
  canvas.setTextColor(canvas.color565(0, 210, 160));
  canvas.drawString("ANKER STYLE", 120, 186);
}

static void renderHi(float t, float dtScene) {
  canvas.fillScreen(TFT_BLACK);
  canvas.drawCircle(120, 120, 118, canvas.color565(0, 75, 125));

  float spring = 1.0f - expf(-dtScene * 5.0f) * cosf(dtScene * 11.0f);
  int targetY = 148 + (int)(sinf(t * 2.5f) * 4.0f);
  int ry = 230 - (int)((230 - targetY) * spring);
  int rx = 142 + (int)(sinf(t * 1.6f) * 5.0f);

  int hiY = 92 + (int)(sinf(t * 3.2f) * 4.0f);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(6);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("Hi", 76, hiY);

  bool winking = (fmodf(t, 2.8f) > 2.2f);
  drawAnkerRobotHead(rx, ry, 1.32f, winking ? EYE_WINK_R : EYE_HAPPY, -5.0f,
                     -2.0f, canvas.color565(0, 235, 255));

  int sr = 4 + (int)(fabsf(sinf(t * 4.5f)) * 5.0f);
  drawSparkleStar(46, 56, sr, TFT_YELLOW);
  drawSparkleStar(118, 52, 9 - sr, TFT_CYAN);
}

static void renderTurbo(float t) {
  canvas.fillScreen(canvas.color565(6, 10, 18));

  float a0 = fmodf(t * 160.0f, 360.0f);
  canvas.fillArc(120, 120, 118, 110, a0, a0 + 110.0f,
                 canvas.color565(0, 225, 255));
  canvas.fillArc(120, 120, 118, 110, a0 + 180.0f, a0 + 260.0f,
                 canvas.color565(0, 255, 140));

  int lx = 64, ly = 96 + (int)(sinf(t * 12.0f) * 2.0f);
  uint16_t boltCol = canvas.color565(255, 225, 40);
  canvas.fillTriangle(lx + 6, ly - 24, lx - 10, ly + 2, lx + 2, ly + 2, boltCol);
  canvas.fillTriangle(lx - 2, ly - 2, lx + 10, ly - 2, lx - 6, ly + 26, boltCol);

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(4);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("Fast 45W", 120, 56);

  int shake = (int)(sinf(t * 36.0f) * 1.8f);
  drawAnkerRobotHead(142 + shake, 120, 1.05f, EYE_STAR, -4.0f, 0.0f,
                     canvas.color565(0, 255, 180));

  for (int i = 0; i < 6; i++) {
    float p = fmodf(t * 1.4f + i * 0.17f, 1.0f);
    float ang = i * 1.05f + t * 0.7f;
    int px = 120 + (int)(cosf(ang) * (40.0f + p * 65.0f));
    int py = 120 + (int)(sinf(ang) * (40.0f + p * 65.0f));
    canvas.fillCircle(px, py, 2, (i % 2 == 0) ? TFT_CYAN : TFT_YELLOW);
  }

  canvas.setTextFont(2);
  canvas.setTextColor(canvas.color565(0, 255, 160));
  canvas.drawString("TURBO BOOST", 120, 186);
}

static void renderCooling(float t) {
  canvas.fillScreen(canvas.color565(4, 14, 24));
  canvas.drawCircle(120, 120, 118, canvas.color565(0, 150, 255));

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(4);
  canvas.setTextColor(canvas.color565(130, 230, 255));
  canvas.drawString("Cooling", 120, 58);

  for (int row = 0; row < 3; row++) {
    int baseY = 152 + row * 16;
    float offset = fmodf(t * (110.0f + row * 25.0f) + row * 40.0f, 220.0f);
    int startX = 220 - (int)offset;
    for (int x = 0; x < 55; x += 5) {
      int px = startX + x;
      if (px < 24 || px > 216) continue;
      int py1 = baseY + (int)(sinf((px * 0.08f) + t * 5.0f) * 4.0f);
      int py2 = baseY + (int)(sinf(((px + 5) * 0.08f) + t * 5.0f) * 4.0f);
      canvas.drawWideLine(px, py1, px + 5, py2, 2.2f,
                          canvas.color565(70, 210, 255));
    }
  }

  for (int i = 0; i < 6; i++) {
    int sx = 225 - (int)fmodf(t * (55.0f + i * 12.0f) + i * 38.0f, 210.0f);
    int sy = 76 + (i * 22) % 100 + (int)(sinf(t * 3.0f + i) * 4.0f);
    drawSparkleStar(sx, sy, 4, canvas.color565(160, 240, 255));
  }

  drawAnkerRobotHead(120, 112 + (int)(sinf(t * 2.2f) * 3.0f), 1.05f, EYE_COOL,
                     0.0f, 1.0f, canvas.color565(100, 240, 255));
}

static void renderMusic(float t) {
  canvas.fillScreen(canvas.color565(10, 6, 20));
  canvas.drawCircle(120, 120, 118, canvas.color565(150, 60, 255));

  for (int i = 0; i < 9; i++) {
    int h = 10 + (int)(fabsf(sinf(t * (5.5f + i * 0.7f) + i)) * 32.0f);
    int bx = 56 + i * 15;
    uint16_t col = (i % 2 == 0) ? canvas.color565(0, 225, 255)
                                : canvas.color565(255, 70, 200);
    canvas.fillRoundRect(bx, 194 - h, 9, h, 3, col);
  }

  int beatY = (int)(fabsf(sinf(t * 6.0f)) * -8.0f);
  int swayX = (int)(sinf(t * 3.0f) * 7.0f);
  drawAnkerRobotHead(120 + swayX, 108 + beatY, 1.08f, EYE_HAPPY, 0.0f, 0.0f,
                     canvas.color565(0, 245, 220), true);

  for (int i = 0; i < 3; i++) {
    float p = fmodf(t * 0.6f + i * 0.33f, 1.0f);
    int nx = 64 + i * 56 + (int)(sinf(t * 4.0f + i) * 6.0f);
    int ny = 96 - (int)(p * 55.0f);
    uint16_t nc = (i == 1) ? TFT_YELLOW : canvas.color565(255, 110, 220);
    canvas.fillCircle(nx, ny, 4, nc);
    canvas.drawFastVLine(nx + 3, ny - 12, 12, nc);
    canvas.drawFastHLine(nx + 3, ny - 12, 6, nc);
  }
}

static void renderStarry(float t) {
  canvas.fillScreen(canvas.color565(5, 8, 22));
  canvas.drawCircle(120, 120, 118, canvas.color565(65, 60, 140));

  static const int sx[7] = {52, 85, 168, 192, 64, 140, 182};
  static const int sy[7] = {66, 46, 56, 94, 116, 42, 134};
  for (int i = 0; i < 7; i++) {
    int r = 2 + (int)(fabsf(sinf(t * (2.5f + i * 0.4f) + i)) * 5.0f);
    drawSparkleStar(sx[i], sy[i], r,
                    (i % 2 == 0) ? TFT_YELLOW : canvas.color565(170, 230, 255));
  }

  float shootP = fmodf(t, 3.2f) / 1.1f;
  float lookX = sinf(t * 1.1f) * 6.0f;
  float lookY = -5.0f;
  if (shootP < 1.0f) {
    int mx = 40 + (int)(shootP * 165.0f);
    int my = 52 + (int)(shootP * 55.0f);
    canvas.drawWideLine(mx - 24, my - 8, mx, my, 2.5f,
                        canvas.color565(255, 235, 120));
    canvas.fillCircle(mx, my, 4, TFT_WHITE);
    lookX = (mx - 120) * 0.08f;
    lookY = (my - 140) * 0.06f;
  }

  drawAnkerRobotHead(120, 146 + (int)(sinf(t * 1.8f) * 3.0f), 1.12f, EYE_STAR,
                     lookX, lookY, canvas.color565(90, 235, 255));
}

static void updateBlink(unsigned long now) {
  if (!gBlinking && now >= gNextBlink) {
    gBlinking = true;
    gBlinkStart = now;
  }
  if (gBlinking) {
    unsigned long dt = now - gBlinkStart;
    if (dt < 80) gBlink = 1.0f - (dt / 80.0f);
    else if (dt < 130) gBlink = 0.0f;
    else if (dt < 210) gBlink = (dt - 130) / 80.0f;
    else {
      gBlink = 1.0f;
      gBlinking = false;
      gNextBlink = now + random(2000, 4800);
    }
  }
}

static void handleInputs(unsigned long now) {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      switchScene(gScene + 1);
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      switchScene(gScene - 1);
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
  bool pressed = tft.getTouch(&tx, &ty);
  if (pressed && !touchDown) {
    touchDown = true;
    if (tx > 155) {
      switchScene(gScene + 1);
    } else if (tx < 85) {
      switchScene(gScene - 1);
    } else {
      gAutoCycle = !gAutoCycle;
      showToast(gAutoCycle ? "AUTO: ON" : "AUTO: OFF");
    }
  } else if (!pressed) {
    touchDown = false;
  }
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
  canvas.createSprite(240, 240);

  gSceneEnterMs = millis();
  Serial.println("JXL+ ESP32-S3 Anker Nano Style 60FPS UI (proj_5) READY");
}

void loop() {
  unsigned long now = millis();
  handleInputs(now);
  updateBlink(now);

  if (gAutoCycle && (now - gSceneEnterMs >= kAutoCycleMs)) {
    switchScene(gScene + 1, false);
  }

  float t = now * 0.001f;
  float dtScene = (now - gSceneEnterMs) * 0.001f;

  switch (gScene) {
  case SCENE_FLOATING: renderFloating(t); break;
  case SCENE_HI:       renderHi(t, dtScene); break;
  case SCENE_TURBO:    renderTurbo(t); break;
  case SCENE_COOLING:  renderCooling(t); break;
  case SCENE_MUSIC:    renderMusic(t); break;
  default:             renderStarry(t); break;
  }

  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(60, 18, 120, 24, 10, canvas.color565(18, 24, 36));
    canvas.drawRoundRect(60, 18, 120, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 30);
  }

  canvas.pushSprite(0, 0);
  unsigned long elapsed = millis() - now;
  if (elapsed < 16) delay(16 - elapsed);
}
