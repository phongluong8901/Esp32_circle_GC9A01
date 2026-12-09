#include <AnimatedGIF.h>
#include <Arduino.h>
#include <LittleFS.h>
#include <LovyanGFX.hpp>
#include <vector>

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
AnimatedGIF gif;
static uint8_t *gGifBuf = nullptr;
static size_t gGifBufSize = 0;

static std::vector<String> gGifList;
static int gCurIdx = 0;
static int gOffX = 0, gOffY = 0;
static bool gAutoSlide = true;
static unsigned long gGifStartMs = 0;
static constexpr unsigned long kSlideIntervalMs = 15000;

static const uint8_t kBrightnessLevels[] = {65, 130, 195, 255};
static int gBrightnessIdx = 2;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static uint16_t gLineBuf[240];

static void showToast(const String &msg, unsigned long ms = 1200) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

// Ve tung dong scanline cua GIF vao PSRAM sprite (xu ly ca pixel trong suot)
static void gifDraw(GIFDRAW *pDraw) {
  int y = gOffY + pDraw->iY + pDraw->y;
  int x = gOffX + pDraw->iX;
  int w = pDraw->iWidth;
  if (y < 0 || y >= 240 || w <= 0) return;
  if (x + w > 240) w = 240 - x;
  if (w <= 0) return;

  uint8_t *s = pDraw->pPixels;
  uint16_t *usPalette = pDraw->pPalette;

  if (pDraw->ucDisposalMethod == 2) {
    for (int i = 0; i < w; i++) {
      if (s[i] == pDraw->ucTransparent) {
        s[i] = pDraw->ucBackground;
      }
    }
    pDraw->ucHasTransparency = 0;
  }

  if (pDraw->ucHasTransparency) {
    uint8_t cTransparent = pDraw->ucTransparent;
    int i = 0;
    while (i < w) {
      while (i < w && s[i] == cTransparent) i++;
      int runStart = i;
      int runLen = 0;
      while (i < w && s[i] != cTransparent && runLen < 240) {
        gLineBuf[runLen++] = usPalette[s[i++]];
      }
      if (runLen > 0) {
        canvas.pushImage(x + runStart, y, runLen, 1, gLineBuf);
      }
    }
  } else {
    for (int i = 0; i < w; i++) {
      gLineBuf[i] = usPalette[s[i]];
    }
    canvas.pushImage(x, y, w, 1, gLineBuf);
  }
}

static void scanGifFiles() {
  gGifList.clear();
  File root = LittleFS.open("/");
  if (!root || !root.isDirectory()) return;
  File f = root.openNextFile();
  while (f) {
    if (!f.isDirectory()) {
      String name = String(f.name());
      if (!name.startsWith("/")) name = "/" + name;
      String lower = name;
      lower.toLowerCase();
      if (lower.endsWith(".gif")) {
        gGifList.push_back(name);
        Serial.printf("  [GIF] %s (%u bytes)\n", name.c_str(),
                      (unsigned)f.size());
      }
    }
    f = root.openNextFile();
  }
}

static bool openGifByIndex(int idx) {
  if (gGifList.empty()) return false;
  gif.close();
  if (gGifBuf) {
    free(gGifBuf);
    gGifBuf = nullptr;
    gGifBufSize = 0;
  }

  gCurIdx = (idx + (int)gGifList.size()) % (int)gGifList.size();
  const String &path = gGifList[gCurIdx];
  canvas.fillScreen(TFT_BLACK);

  File f = LittleFS.open(path, "r");
  if (!f) {
    Serial.printf("[ERR] Khong mo duoc file LittleFS: %s\n", path.c_str());
    return false;
  }
  size_t sz = f.size();
  gGifBuf = (uint8_t *)ps_malloc(sz);
  if (!gGifBuf) {
    Serial.printf("[ERR] Khong du PSRAM (%u bytes)\n", (unsigned)sz);
    f.close();
    return false;
  }
  size_t got = f.read(gGifBuf, sz);
  f.close();
  gGifBufSize = got;

  if (gif.open(gGifBuf, (int)gGifBufSize, gifDraw)) {
    gOffX = (240 - gif.getCanvasWidth()) / 2;
    gOffY = (240 - gif.getCanvasHeight()) / 2;
    gGifStartMs = millis();
    Serial.printf("[PLAY] (%d/%d) %s (%dx%d, %u bytes in PSRAM)\n", gCurIdx + 1,
                  (int)gGifList.size(), path.c_str(), gif.getCanvasWidth(),
                  gif.getCanvasHeight(), (unsigned)gGifBufSize);
    String shortName = path.substring(1);
    if (shortName.length() > 14) shortName = shortName.substring(0, 14);
    showToast(shortName);
    return true;
  }
  Serial.printf("[ERR] AnimatedGIF.open(%s) fail, err=%d, header=%02X %02X %02X\n",
                path.c_str(), gif.getLastError(),
                gGifBufSize > 0 ? gGifBuf[0] : 0,
                gGifBufSize > 1 ? gGifBuf[1] : 0,
                gGifBufSize > 2 ? gGifBuf[2] : 0);
  return false;
}

static void drawNoGifScreen() {
  canvas.fillScreen(canvas.color565(8, 12, 22));
  canvas.drawCircle(120, 120, 117, TFT_CYAN);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(4);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString("CHUA CO GIF", 120, 86);
  canvas.setTextFont(2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("Bo file .gif vao data/", 120, 126);
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString("Chay: pio run -t uploadfs", 120, 152);
  canvas.pushSprite(0, 0);
}

static void handleInputs() {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;
  unsigned long now = millis();

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW && !gGifList.empty()) {
      openGifByIndex(gCurIdx + 1);
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW && !gGifList.empty()) {
      openGifByIndex(gCurIdx - 1);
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
    if (tx > 155 && !gGifList.empty()) {
      openGifByIndex(gCurIdx + 1);
    } else if (tx < 85 && !gGifList.empty()) {
      openGifByIndex(gCurIdx - 1);
    } else {
      gAutoSlide = !gAutoSlide;
      showToast(gAutoSlide ? "SLIDE: ON" : "SLIDE: OFF");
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

  tft.init();
  tft.setRotation(0);
  tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  canvas.createSprite(240, 240);
  canvas.setSwapBytes(true); // Khop voi LITTLE_ENDIAN_PIXELS cua AnimatedGIF

  gif.begin(LITTLE_ENDIAN_PIXELS);

  Serial.println("===========================================");
  Serial.println("JXL+ ESP32-S3 16MB Flash GIF Player (proj_6)");
  Serial.println("===========================================");

  if (!LittleFS.begin(true)) {
    Serial.println("[ERR] LittleFS mount that bai!");
  } else {
    Serial.printf("[FS] Total: %u KB, Used: %u KB\n",
                  (unsigned)(LittleFS.totalBytes() / 1024),
                  (unsigned)(LittleFS.usedBytes() / 1024));
    scanGifFiles();
  }

  if (gGifList.empty()) {
    drawNoGifScreen();
  } else {
    openGifByIndex(0);
  }
}

void loop() {
  handleInputs();

  if (gGifList.empty()) {
    delay(50);
    return;
  }

  if (gAutoSlide && gGifList.size() > 1 &&
      (millis() - gGifStartMs >= kSlideIntervalMs)) {
    openGifByIndex(gCurIdx + 1);
  }

  int frameDelay = 0;
  int res = gif.playFrame(false, &frameDelay);
  if (res == 0) {
    // Het vong GIF -> lap lai tu dau
    gif.reset();
    gif.playFrame(false, &frameDelay);
  }

  if (millis() < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(52, 18, 136, 24, 10, canvas.color565(18, 22, 32));
    canvas.drawRoundRect(52, 18, 136, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 30);
  }

  canvas.pushSprite(0, 0);

  // Cho dung thoi gian frame nhung van doc nut/cam ung nhay
  int waitMs = constrain(frameDelay, 16, 200);
  unsigned long endWait = millis() + waitMs;
  while (millis() < endWait) {
    handleInputs();
    delay(5);
  }
}
