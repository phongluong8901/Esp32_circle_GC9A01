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

// Du lieu nhan tu PC qua USB Serial
struct PcStats {
  float cpu = 0.0f;
  float ram = 0.0f;
  float ramUsedGb = 0.0f;
  float ramTotalGb = 16.0f;
  float tempC = 0.0f;
  float diskPct = 0.0f;
  float netKbps = 0.0f;
  unsigned long lastRxMs = 0;
};

static PcStats gTarget;
static float gDispCpu = 0.0f;
static float gDispRam = 0.0f;
static float gDispTemp = 0.0f;

// Lich su 60 mau cho bieu do View 2
static constexpr int kHistLen = 60;
static uint8_t gCpuHist[kHistLen] = {0};
static uint8_t gRamHist[kHistLen] = {0};
static int gHistIdx = 0;

static constexpr int kViewCount = 3;
static int gView = 0;
static const uint8_t kBrightnessLevels[] = {60, 125, 195, 255};
static int gBrightnessIdx = 2;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static void showToast(const String &msg, unsigned long ms = 1200) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static uint16_t colorForLoad(float pct) {
  if (pct < 50.0f) return canvas.color565(0, 230, 140);   // Xanh la ngoc
  if (pct < 80.0f) return canvas.color565(255, 195, 0);   // Vang cam
  return canvas.color565(255, 55, 55);                    // Do canh bao
}

static uint16_t colorForTemp(float tempC) {
  if (tempC <= 0.1f) return canvas.color565(130, 140, 160);
  if (tempC < 60.0f) return canvas.color565(0, 215, 255);
  if (tempC < 78.0f) return canvas.color565(255, 180, 0);
  return canvas.color565(255, 50, 50);
}

// Giao thuc Serial: S,<cpu>,<ram>,<ramUsedGB>,<ramTotalGB>,<tempC>,<diskPct>,<netKbps>\n
static void handleSerial() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      line.trim();
      if (line.startsWith("S,")) {
        float cpu = 0, ram = 0, ru = 0, rt = 16, temp = 0, disk = 0, net = 0;
        int n = sscanf(line.c_str() + 2, "%f,%f,%f,%f,%f,%f,%f",
                       &cpu, &ram, &ru, &rt, &temp, &disk, &net);
        if (n >= 2) {
          gTarget.cpu = constrain(cpu, 0.0f, 100.0f);
          gTarget.ram = constrain(ram, 0.0f, 100.0f);
          if (n >= 4) {
            gTarget.ramUsedGb = ru;
            gTarget.ramTotalGb = rt;
          }
          if (n >= 5) gTarget.tempC = temp;
          if (n >= 6) gTarget.diskPct = constrain(disk, 0.0f, 100.0f);
          if (n >= 7) gTarget.netKbps = max(0.0f, net);
          gTarget.lastRxMs = millis();

          gCpuHist[gHistIdx] = (uint8_t)gTarget.cpu;
          gRamHist[gHistIdx] = (uint8_t)gTarget.ram;
          gHistIdx = (gHistIdx + 1) % kHistLen;
        }
      }
      line = "";
    } else if (line.length() < 96) {
      line += c;
    }
  }
}

static void handleInputs() {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;
  unsigned long now = millis();

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      gView = (gView + 1) % kViewCount;
      showToast("VIEW " + String(gView + 1));
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      gView = (gView + kViewCount - 1) % kViewCount;
      showToast("VIEW " + String(gView + 1));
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
      gView = (gView + 1) % kViewCount;
      showToast("VIEW " + String(gView + 1));
    } else if (tx < 85) {
      gView = (gView + kViewCount - 1) % kViewCount;
      showToast("VIEW " + String(gView + 1));
    } else {
      gBrightnessIdx = (gBrightnessIdx + 1) % 4;
      tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
      int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
      showToast("BRIGHT " + String(pct) + "%");
    }
  } else if (!pressed) {
    touchDown = false;
  }
}

// =======================================================
// VIEW 0: DUAL ARC DASHBOARD (CPU + RAM + TEMP + DISK)
// =======================================================
static void drawDualGaugeView(bool online) {
  const int cx = 120, cy = 120;
  canvas.fillScreen(canvas.color565(6, 10, 16));

  // Vong nen CPU (ngoai) va RAM (trong) - cung 270 do tu 135 -> 405
  canvas.fillArc(cx, cy, 117, 105, 135, 405, canvas.color565(24, 30, 40));
  canvas.fillArc(cx, cy, 99, 89, 135, 405, canvas.color565(22, 26, 36));

  uint16_t cpuCol = colorForLoad(gDispCpu);
  uint16_t ramCol = canvas.color565(170, 95, 255);

  if (gDispCpu > 0.5f) {
    canvas.fillArc(cx, cy, 117, 105, 135.0f, 135.0f + gDispCpu * 2.7f, cpuCol);
  }
  if (gDispRam > 0.5f) {
    canvas.fillArc(cx, cy, 99, 89, 135.0f, 135.0f + gDispRam * 2.7f, ramCol);
  }

  // Tieu de nho & cham trang thai ket noi
  canvas.fillCircle(cx - 24, 52, 4, online ? TFT_GREEN : TFT_RED);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(online ? TFT_CYAN : canvas.color565(255, 100, 100));
  canvas.drawString(online ? "PC LIVE" : "WAIT PC", cx + 10, 52);

  // CPU % lon o giua
  char buf[32];
  snprintf(buf, sizeof(buf), "%d%%", (int)roundf(gDispCpu));
  canvas.setTextFont(6);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(buf, cx, 104);

  canvas.setTextFont(2);
  canvas.setTextColor(cpuCol);
  canvas.drawString("CPU", cx, 74);

  // RAM + TEMP ben duoi
  snprintf(buf, sizeof(buf), "RAM %d%%", (int)roundf(gDispRam));
  canvas.setTextColor(ramCol);
  canvas.drawString(buf, cx - 38, 148);

  if (gDispTemp > 0.5f) {
    snprintf(buf, sizeof(buf), "%d C", (int)roundf(gDispTemp));
  } else {
    snprintf(buf, sizeof(buf), "-- C");
  }
  canvas.setTextColor(colorForTemp(gDispTemp));
  canvas.drawString(buf, cx + 40, 148);

  // O thong so nho o day (RAM GB + Disk)
  snprintf(buf, sizeof(buf), "%.1f/%.0fG  SSD %d%%", gTarget.ramUsedGb,
           gTarget.ramTotalGb, (int)roundf(gTarget.diskPct));
  canvas.fillRoundRect(46, 174, 148, 22, 8, canvas.color565(18, 24, 34));
  canvas.setTextFont(1);
  canvas.setTextColor(canvas.color565(185, 200, 220));
  canvas.drawString(buf, cx, 185);
}

// =======================================================
// VIEW 1: DONG HO TUA MAY CPU (SPEEDOMETER)
// =======================================================
static void drawSpeedometerView(bool online) {
  const int cx = 120, cy = 120;
  canvas.fillScreen(TFT_BLACK);

  // Vach chia 0..100%
  for (int i = 0; i <= 20; i++) {
    float deg = 135.0f + i * 13.5f;
    float rad = deg * DEG_TO_RAD;
    bool major = (i % 5 == 0);
    int r1 = major ? 94 : 102;
    int r2 = 114;
    uint16_t col = (i >= 16) ? TFT_RED : (major ? TFT_WHITE : canvas.color565(80, 95, 115));
    int x1 = cx + (int)(cosf(rad) * r1);
    int y1 = cy + (int)(sinf(rad) * r1);
    int x2 = cx + (int)(cosf(rad) * r2);
    int y2 = cy + (int)(sinf(rad) * r2);
    if (major) {
      canvas.drawWideLine(x1, y1, x2, y2, 2.5f, col);
    } else {
      canvas.drawLine(x1, y1, x2, y2, col);
    }
  }

  // Kim dong ho chi CPU %
  float needleDeg = 135.0f + gDispCpu * 2.7f;
  float nRad = needleDeg * DEG_TO_RAD;
  uint16_t cpuCol = colorForLoad(gDispCpu);
  canvas.drawWideLine(cx - (int)(cosf(nRad) * 14), cy - (int)(sinf(nRad) * 14),
                      cx + (int)(cosf(nRad) * 86), cy + (int)(sinf(nRad) * 86),
                      4.0f, cpuCol);
  canvas.fillCircle(cx, cy, 10, TFT_WHITE);
  canvas.fillCircle(cx, cy, 5, cpuCol);

  // So CPU % o tren, Temp & RAM o duoi
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(online ? TFT_CYAN : TFT_RED);
  canvas.drawString(online ? "CPU LOAD" : "NO SIGNAL", cx, 62);

  char buf[32];
  snprintf(buf, sizeof(buf), "%d%%", (int)roundf(gDispCpu));
  canvas.setTextFont(4);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(buf, cx, 158);

  if (gDispTemp > 0.5f) {
    snprintf(buf, sizeof(buf), "T:%dC  R:%d%%", (int)roundf(gDispTemp),
             (int)roundf(gDispRam));
  } else {
    snprintf(buf, sizeof(buf), "T:--C  R:%d%%", (int)roundf(gDispRam));
  }
  canvas.setTextFont(2);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString(buf, cx, 192);
}

// =======================================================
// VIEW 2: BIEU DO THOI GIAN THUC (SPARKLINE GRAPH)
// =======================================================
static void drawGraphView(bool online) {
  const int cx = 120;
  canvas.fillScreen(canvas.color565(6, 10, 16));
  canvas.drawCircle(120, 120, 118, canvas.color565(35, 65, 95));

  // Header CPU + RAM
  char buf[32];
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  snprintf(buf, sizeof(buf), "CPU %d%%", (int)roundf(gDispCpu));
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(buf, 82, 46);

  snprintf(buf, sizeof(buf), "RAM %d%%", (int)roundf(gDispRam));
  canvas.setTextColor(canvas.color565(255, 90, 210));
  canvas.drawString(buf, 158, 46);

  // Khung bieu do 180 x 90
  const int gx = 30, gy = 72, gw = 180, gh = 92;
  canvas.fillRoundRect(gx, gy, gw, gh, 6, canvas.color565(14, 20, 30));
  canvas.drawRoundRect(gx, gy, gw, gh, 6, canvas.color565(45, 60, 80));
  // Duong luoi 50%
  canvas.drawFastHLine(gx + 2, gy + gh / 2, gw - 4, canvas.color565(28, 38, 52));

  // Ve duong RAM va CPU
  for (int i = 1; i < kHistLen; i++) {
    int i0 = (gHistIdx + i - 1) % kHistLen;
    int i1 = (gHistIdx + i) % kHistLen;
    int x0 = gx + 3 + ((i - 1) * (gw - 6)) / (kHistLen - 1);
    int x1 = gx + 3 + (i * (gw - 6)) / (kHistLen - 1);

    int ry0 = gy + gh - 3 - (gRamHist[i0] * (gh - 6)) / 100;
    int ry1 = gy + gh - 3 - (gRamHist[i1] * (gh - 6)) / 100;
    canvas.drawLine(x0, ry0, x1, ry1, canvas.color565(255, 90, 210));

    int cy0 = gy + gh - 3 - (gCpuHist[i0] * (gh - 6)) / 100;
    int cy1 = gy + gh - 3 - (gCpuHist[i1] * (gh - 6)) / 100;
    canvas.drawWideLine(x0, cy0, x1, cy1, 1.8f, TFT_CYAN);
  }

  // Thong tin duoi: Nhiet do + Mang KB/s
  if (gDispTemp > 0.5f) {
    snprintf(buf, sizeof(buf), "TEMP %dC | %.0f KB/s", (int)roundf(gDispTemp),
             gTarget.netKbps);
  } else {
    snprintf(buf, sizeof(buf), "NET %.0f KB/s", gTarget.netKbps);
  }
  canvas.setTextFont(2);
  canvas.setTextColor(online ? TFT_YELLOW : TFT_RED);
  canvas.drawString(online ? buf : "Chay pc_monitor.py", cx, 188);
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

  Serial.println("JXL+ ESP32-S3 PC System Monitor (proj_4) READY");
}

void loop() {
  handleSerial();
  handleInputs();

  unsigned long now = millis();
  bool online = (gTarget.lastRxMs > 0) && (now - gTarget.lastRxMs < 4000);

  // Lam muot kim/vong cung
  float targetCpu = online ? gTarget.cpu : 0.0f;
  float targetRam = online ? gTarget.ram : 0.0f;
  float targetTemp = online ? gTarget.tempC : 0.0f;
  gDispCpu += (targetCpu - gDispCpu) * 0.22f;
  gDispRam += (targetRam - gDispRam) * 0.22f;
  gDispTemp += (targetTemp - gDispTemp) * 0.22f;

  switch (gView) {
  case 0:
    drawDualGaugeView(online);
    break;
  case 1:
    drawSpeedometerView(online);
    break;
  default:
    drawGraphView(online);
    break;
  }

  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(60, 18, 120, 24, 10, canvas.color565(18, 22, 32));
    canvas.drawRoundRect(60, 18, 120, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 30);
  }

  canvas.pushSprite(0, 0);
  delay(33); // ~30 FPS
}
