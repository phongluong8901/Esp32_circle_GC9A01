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

enum AmbientScene {
  SCENE_KOI = 0,
  SCENE_FIRE,
  SCENE_LAVA,
  SCENE_COUNT
};

static const char *kSceneNames[SCENE_COUNT] = {
    "HO CA KOI", "LO SUOI", "DEN LAVA"};

static int gScene = SCENE_KOI;
static const uint8_t kBrightnessLevels[] = {70, 135, 200, 255};
static int gBrightnessIdx = 2;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static bool gTouching = false;
static float gTouchX = 120.0f, gTouchY = 120.0f;
static unsigned long gLastTouchMs = 0;

static void showToast(const String &msg, unsigned long ms = 1200) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

// =======================================================
// SCENE 0: HO CA KOI TUONG TAC (5 CON CA + GON SONG NUOC)
// =======================================================
struct KoiFish {
  float x, y, ang, speed, phase;
  uint16_t bodyCol, spotCol;
  float size;
};

struct Ripple {
  float x, y, r;
  bool active;
};

static constexpr int kFishCount = 5;
static KoiFish gFish[kFishCount];
static constexpr int kRippleCount = 6;
static Ripple gRipples[kRippleCount];

static void initKoi() {
  uint16_t bodies[5] = {
      canvas.color565(255, 95, 25),   // Cam do Kohaku
      canvas.color565(255, 240, 225), // Trang kem
      canvas.color565(255, 195, 25),  // Vang Yamabuki
      canvas.color565(245, 55, 45),   // Do tuoi
      canvas.color565(255, 135, 35)   // Cam vang
  };
  uint16_t spots[5] = {
      TFT_WHITE, canvas.color565(255, 65, 35), canvas.color565(255, 235, 140),
      canvas.color565(30, 30, 35), TFT_WHITE};

  for (int i = 0; i < kFishCount; i++) {
    float a = i * (2.0f * PI / kFishCount);
    gFish[i].x = 120.0f + cosf(a) * 52.0f;
    gFish[i].y = 120.0f + sinf(a) * 52.0f;
    gFish[i].ang = a + 1.5f;
    gFish[i].speed = 1.05f + (i % 3) * 0.25f;
    gFish[i].phase = i * 1.3f;
    gFish[i].bodyCol = bodies[i];
    gFish[i].spotCol = spots[i];
    gFish[i].size = 0.85f + (i % 3) * 0.16f;
  }
}

static void spawnRipple(float x, float y) {
  for (auto &rp : gRipples) {
    if (!rp.active) {
      rp.x = x;
      rp.y = y;
      rp.r = 4.0f;
      rp.active = true;
      break;
    }
  }
}

static void drawLilyPad(int cx, int cy, int r, float rotDeg, bool flower) {
  canvas.fillArc(cx, cy, r, 0, rotDeg + 18, rotDeg + 342,
                 canvas.color565(20, 115, 65));
  canvas.drawArc(cx, cy, r, r - 1, rotDeg + 18, rotDeg + 342,
                 canvas.color565(45, 165, 95));
  if (flower) {
    uint16_t pink = canvas.color565(255, 130, 185);
    for (int k = 0; k < 6; k++) {
      float a = k * (PI / 3.0f);
      canvas.fillCircle(cx + (int)(cosf(a) * 6), cy + (int)(sinf(a) * 6), 4, pink);
    }
    canvas.fillCircle(cx, cy, 4, TFT_YELLOW);
  }
}

static void renderKoiPond(float t, unsigned long now) {
  canvas.fillScreen(canvas.color565(4, 24, 38));
  canvas.drawCircle(120, 120, 118, canvas.color565(12, 65, 90));

  // Soi da nho mo duoi day ho
  canvas.fillCircle(72, 165, 14, canvas.color565(8, 34, 50));
  canvas.fillCircle(172, 150, 11, canvas.color565(8, 34, 50));
  canvas.fillCircle(128, 70, 16, canvas.color565(8, 34, 50));

  bool attract = (now - gLastTouchMs < 3500);

  // Cap nhat & ve 5 con ca Koi (co bong mo + than uon luon 6 dot + vay)
  for (auto &f : gFish) {
    f.phase += 0.20f * f.speed;
    float desiredAng = f.ang;

    if (attract) {
      float dx = gTouchX - f.x;
      float dy = gTouchY - f.y;
      if (dx * dx + dy * dy > 400.0f) {
        desiredAng = atan2f(dy, dx);
      } else {
        desiredAng = f.ang + 0.04f;
      }
    } else {
      float dx = f.x - 120.0f;
      float dy = f.y - 120.0f;
      if (dx * dx + dy * dy > 86.0f * 86.0f) {
        desiredAng = atan2f(-dy, -dx);
      } else {
        desiredAng = f.ang + sinf(t * 0.9f + f.phase * 0.1f) * 0.03f;
      }
    }

    float diff = fmodf(desiredAng - f.ang + 3.0f * PI, 2.0f * PI) - PI;
    f.ang += constrain(diff, -0.07f, 0.07f);
    float spd = attract ? f.speed * 1.45f : f.speed;
    f.x += cosf(f.ang) * spd;
    f.y += sinf(f.ang) * spd;

    // Ve bong duoi nuoc
    float backX = -cosf(f.ang), backY = -sinf(f.ang);
    float perpX = -backY, perpY = backX;
    for (int s = 0; s < 6; s++) {
      float sway = sinf(f.phase - s * 0.65f) * (1.2f + s * 1.15f);
      float sx = f.x + backX * (s * 5.2f * f.size) + perpX * sway;
      float sy = f.y + backY * (s * 5.2f * f.size) + perpY * sway;
      int sr = max(2, (int)((6.5f - s * 0.85f) * f.size));
      canvas.fillCircle((int)sx + 4, (int)sy + 6, sr, canvas.color565(2, 14, 24));
    }

    // Vay nguc 2 ben
    float finSwing = sinf(f.phase) * 3.0f;
    canvas.fillCircle((int)(f.x + backX * 4 + perpX * (8 * f.size + finSwing)),
                      (int)(f.y + backY * 4 + perpY * (8 * f.size + finSwing)),
                      max(2, (int)(3.5f * f.size)), f.spotCol);
    canvas.fillCircle((int)(f.x + backX * 4 - perpX * (8 * f.size - finSwing)),
                      (int)(f.y + backY * 4 - perpY * (8 * f.size - finSwing)),
                      max(2, (int)(3.5f * f.size)), f.spotCol);

    // Than 6 dot + duoi ca vay muot
    for (int s = 0; s < 6; s++) {
      float sway = sinf(f.phase - s * 0.65f) * (1.2f + s * 1.15f);
      float sx = f.x + backX * (s * 5.2f * f.size) + perpX * sway;
      float sy = f.y + backY * (s * 5.2f * f.size) + perpY * sway;
      int sr = max(2, (int)((6.5f - s * 0.85f) * f.size));
      uint16_t col = (s == 2 || s == 5) ? f.spotCol : f.bodyCol;
      canvas.fillCircle((int)sx, (int)sy, sr, col);
    }
  }

  // Gon song nuoc lan toa
  for (auto &rp : gRipples) {
    if (!rp.active) continue;
    rp.r += 1.6f;
    if (rp.r > 64.0f) {
      rp.active = false;
      continue;
    }
    float fade = 1.0f - (rp.r / 64.0f);
    uint16_t col = canvas.color565((uint8_t)(40 * fade), (uint8_t)(210 * fade),
                                   (uint8_t)(245 * fade));
    canvas.drawCircle((int)rp.x, (int)rp.y, (int)rp.r, col);
  }

  // La sen + hoa sen troi nhe tren mat nuoc
  int lBob = (int)(sinf(t * 1.3f) * 2.0f);
  drawLilyPad(48, 72 + lBob, 22, 30.0f + sinf(t) * 6.0f, true);
  drawLilyPad(188, 178 - lBob, 25, 210.0f + cosf(t) * 5.0f, false);
  drawLilyPad(196, 76 + lBob, 15, 130.0f, false);
}

// =======================================================
// SCENE 1: NGON LUA LO SUOI AM AP (COZY FIREPLACE)
// =======================================================
struct Ember {
  float x, y, vx, vy;
  int life;
};
static constexpr int kEmberCount = 24;
static Ember gEmbers[kEmberCount];

static void renderFireplace(float t) {
  canvas.fillScreen(canvas.color565(12, 4, 2));

  float boost = gTouching ? 1.35f : 1.0f;

  // Quanh sang am do quanh vien
  canvas.fillCircle(120, 150, 96, canvas.color565(42, 12, 4));
  canvas.drawCircle(120, 120, 118, canvas.color565(130, 40, 10));

  // 3 lop ngon lua uon luon (do -> cam -> vang trang)
  for (int i = 0; i < 9; i++) {
    float fx = 66.0f + i * 13.5f;
    float centerWeight = 1.0f - fabsf(fx - 120.0f) / 68.0f;
    float wave = sinf(t * (7.0f + i * 0.9f) + i * 1.4f);
    int hRed = (int)((42 + centerWeight * 68 + wave * 14) * boost);
    int hOrg = (int)((26 + centerWeight * 50 - wave * 10) * boost);
    int hYel = (int)((14 + centerWeight * 32 + wave * 7) * boost);
    int sway = (int)(sinf(t * 5.5f + i) * 8.0f);

    canvas.fillTriangle((int)fx - 16, 184, (int)fx + 16, 184, (int)fx + sway,
                        184 - hRed, canvas.color565(225, 45, 10));
    canvas.fillTriangle((int)fx - 11, 186, (int)fx + 11, 186,
                        (int)fx + sway / 2, 186 - hOrg,
                        canvas.color565(255, 135, 15));
    canvas.fillTriangle((int)fx - 7, 188, (int)fx + 7, 188, (int)fx - sway / 3,
                        188 - hYel, canvas.color565(255, 240, 120));
  }

  // Khuc cui chay do ruc o day
  canvas.fillRoundRect(58, 178, 124, 18, 8, canvas.color565(65, 26, 12));
  canvas.fillRoundRect(74, 184, 92, 10, 5, canvas.color565(255, 100, 20));

  // Tia lua tan bay len
  for (auto &e : gEmbers) {
    e.x += e.vx + sinf(t * 6.0f + e.y * 0.05f) * 0.4f;
    e.y += e.vy * boost;
    e.life--;
    if (e.life <= 0 || e.y < 16) {
      e.x = random(72, 168);
      e.y = random(155, 185);
      e.vx = (random(-10, 11)) * 0.04f;
      e.vy = -(1.2f + random(0, 18) * 0.1f);
      e.life = random(35, 85);
    }
    uint16_t ec = (e.life > 40) ? TFT_YELLOW : canvas.color565(255, 95, 20);
    canvas.fillCircle((int)e.x, (int)e.y, (e.life > 55) ? 2 : 1, ec);
  }
}

// =======================================================
// SCENE 2: DEN LAVA THAI GIAC (HYPNOTIC LAVA LAMP)
// =======================================================
struct LavaBlob {
  float x, y, vx, vy, r;
  uint16_t col, hiCol;
};
static constexpr int kBlobCount = 7;
static LavaBlob gBlobs[kBlobCount];

static void initLava() {
  uint16_t cols[7] = {
      canvas.color565(255, 45, 150), canvas.color565(175, 45, 255),
      canvas.color565(0, 200, 255),  canvas.color565(255, 110, 40),
      canvas.color565(255, 55, 200), canvas.color565(90, 90, 255),
      canvas.color565(0, 240, 180)};
  for (int i = 0; i < kBlobCount; i++) {
    gBlobs[i].x = random(65, 175);
    gBlobs[i].y = random(55, 185);
    gBlobs[i].vx = (random(-10, 11)) * 0.05f;
    gBlobs[i].vy = (random(-10, 11)) * 0.07f;
    gBlobs[i].r = 22.0f + (i % 3) * 11.0f;
    gBlobs[i].col = cols[i];
    gBlobs[i].hiCol = TFT_WHITE;
  }
}

static void renderLavaLamp(float t) {
  canvas.fillScreen(canvas.color565(12, 4, 24));
  canvas.drawCircle(120, 120, 118, canvas.color565(130, 45, 195));

  for (auto &b : gBlobs) {
    b.x += b.vx + sinf(t * 0.8f + b.r) * 0.25f;
    b.y += b.vy + cosf(t * 0.7f + b.x * 0.02f) * 0.35f;

    if (gTouching) {
      float dx = gTouchX - b.x;
      float dy = gTouchY - b.y;
      float d2 = dx * dx + dy * dy + 100.0f;
      b.vx += (dx / d2) * 8.0f;
      b.vy += (dy / d2) * 8.0f;
      b.vx = constrain(b.vx, -2.5f, 2.5f);
      b.vy = constrain(b.vy, -2.5f, 2.5f);
    }

    float dx = b.x - 120.0f;
    float dy = b.y - 120.0f;
    float dist = sqrtf(dx * dx + dy * dy);
    if (dist > 112.0f - b.r) {
      float nx = dx / max(1.0f, dist);
      float ny = dy / max(1.0f, dist);
      b.x = 120.0f + nx * (112.0f - b.r);
      b.y = 120.0f + ny * (112.0f - b.r);
      b.vx = -b.vx * 0.9f;
      b.vy = -b.vy * 0.9f;
    }

    int rad = (int)(b.r + sinf(t * 2.2f + b.x * 0.05f) * 3.0f);
    canvas.fillCircle((int)b.x, (int)b.y, rad, b.col);
    canvas.fillCircle((int)b.x - rad / 3, (int)b.y - rad / 3, max(3, rad / 4),
                      canvas.color565(255, 220, 250));
  }
}

static void handleInputs(unsigned long now) {
  static unsigned long lastBtnMs = 0;
  static unsigned long lastRippleMs = 0;

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      gScene = (gScene + 1) % SCENE_COUNT;
      showToast(kSceneNames[gScene]);
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      gScene = (gScene + SCENE_COUNT - 1) % SCENE_COUNT;
      showToast(kSceneNames[gScene]);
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
    gTouching = true;
    gTouchX = tx;
    gTouchY = ty;
    gLastTouchMs = now;
    if (gScene == SCENE_KOI && now - lastRippleMs > 180) {
      spawnRipple(tx, ty);
      lastRippleMs = now;
    }
  } else {
    gTouching = false;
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

  initKoi();
  initLava();

  Serial.println("JXL+ ESP32-S3 Ambient Desk Toy (proj_10_ambient) READY");
  showToast("HO CA KOI", 1400);
}

void loop() {
  unsigned long now = millis();
  handleInputs(now);

  float t = now * 0.001f;
  switch (gScene) {
  case SCENE_KOI:  renderKoiPond(t, now); break;
  case SCENE_FIRE: renderFireplace(t); break;
  default:         renderLavaLamp(t); break;
  }

  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(56, 18, 128, 24, 10, canvas.color565(14, 20, 30));
    canvas.drawRoundRect(56, 18, 128, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 30);
  }

  canvas.pushSprite(0, 0);
  unsigned long elapsed = millis() - now;
  if (elapsed < 16) delay(16 - elapsed);
}
