#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <WiFi.h>
#include <math.h>
#include <sys/time.h>
#include <time.h>

// =======================================================
// CAU HINH WI-FI (dien Wi-Fi cua ban hoac go qua Serial: wifi <ten> <matkhau>)
// =======================================================
static const char *DEFAULT_WIFI_SSID = "";
static const char *DEFAULT_WIFI_PASS = "";
static constexpr long GMT_OFFSET_SEC = 7 * 3600; // Viet Nam GMT+7
static constexpr int DAYLIGHT_OFFSET_SEC = 0;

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
Preferences prefs;

// Trang thai dong ho
static constexpr int kFaceCount = 3;
static int gFace = 0;
static const uint8_t kBrightnessLevels[] = {60, 120, 190, 255};
static int gBrightnessIdx = 2; // Mac dinh ~75%
static unsigned long gToastUntil = 0;
static String gToastText = "";

static String gWifiSsid = "";
static String gWifiPass = "";
static bool gNtpSynced = false;
static bool gWifiConfigured = false;
static unsigned long gLastNtpCheck = 0;

// Chuyen doi ngay/gio bien dich thanh thoi gian mac dinh khi chua co Wi-Fi
static void setFallbackCompileTime() {
  static const char *kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char monStr[4] = {0};
  int day = 1, year = 2026, hour = 0, min = 0, sec = 0;
  sscanf(__DATE__, "%3s %d %d", monStr, &day, &year);
  sscanf(__TIME__, "%d:%d:%d", &hour, &min, &sec);
  const char *p = strstr(kMonths, monStr);
  int month = p ? (int)((p - kMonths) / 3) : 0;

  struct tm t = {};
  t.tm_year = year - 1900;
  t.tm_mon = month;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_min = min;
  t.tm_sec = sec;

  // Dat timezone GMT+7 truoc khi goi mktime
  setenv("TZ", "ICT-7", 1);
  tzset();
  time_t epoch = mktime(&t);
  struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
  settimeofday(&tv, nullptr);
}

static void showToast(const String &msg, unsigned long ms = 1400) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static void startWifiAndNtp() {
  if (gWifiSsid.isEmpty()) {
    gWifiConfigured = false;
    return;
  }
  gWifiConfigured = true;
  gNtpSynced = false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(gWifiSsid.c_str(), gWifiPass.c_str());
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, "pool.ntp.org",
             "time.nist.gov", "time.google.com");
  Serial.printf("[WiFi] Connecting to '%s'...\n", gWifiSsid.c_str());
}

static void handleSerialCommands() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      line.trim();
      if (line.startsWith("wifi ")) {
        int sp = line.indexOf(' ', 5);
        if (sp > 5) {
          gWifiSsid = line.substring(5, sp);
          gWifiPass = line.substring(sp + 1);
          prefs.putString("ssid", gWifiSsid);
          prefs.putString("pass", gWifiPass);
          Serial.printf("[WiFi] Saved SSID='%s'. Connecting...\n",
                        gWifiSsid.c_str());
          showToast("WiFi: " + gWifiSsid, 2000);
          startWifiAndNtp();
        } else {
          Serial.println("Cu phap: wifi <ten_wifi> <mat_khau>");
        }
      } else if (line == "face") {
        gFace = (gFace + 1) % kFaceCount;
        showToast("Face " + String(gFace + 1));
      } else if (line == "help") {
        Serial.println("Lenh Serial:");
        Serial.println("  wifi <ssid> <pass>  - Luu & ket noi Wi-Fi NTP");
        Serial.println("  face                - Doi mat dong ho");
      }
      line = "";
    } else {
      line += c;
    }
  }
}

static uint16_t wifiDotColor() {
  if (gNtpSynced) return canvas.color565(0, 230, 118);   // Xanh la: da dong bo NTP
  if (WiFi.status() == WL_CONNECTED) return TFT_CYAN;    // Xanh cyan: dang lay gio
  if (gWifiConfigured) return TFT_YELLOW;                // Vang: dang ket noi Wi-Fi
  return canvas.color565(120, 120, 130);                 // Xam: offline
}

static const char *vietWeekday(int wday) {
  static const char *kDays[] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
  return (wday >= 0 && wday < 7) ? kDays[wday] : "--";
}

// =======================================================
// MAT 0: DONG HO KIM CO DIEN CAO CAP
// =======================================================
static void drawAnalogFace(const struct tm &ti, float fracSec) {
  const int cx = 120, cy = 120;
  canvas.fillScreen(canvas.color565(8, 12, 22));

  // Vong vien ngoai
  canvas.drawCircle(cx, cy, 118, canvas.color565(60, 110, 160));
  canvas.drawCircle(cx, cy, 115, canvas.color565(25, 45, 75));

  // 60 vach phut / 12 vach gio
  for (int i = 0; i < 60; i++) {
    float ang = (i * 6.0f - 90.0f) * DEG_TO_RAD;
    float cs = cosf(ang), sn = sinf(ang);
    bool isHour = (i % 5 == 0);
    int rOuter = 111;
    int rInner = isHour ? 98 : 105;
    uint16_t col = isHour ? TFT_WHITE : canvas.color565(90, 105, 130);
    if (isHour && (i % 15 == 0)) {
      col = TFT_CYAN;
      rInner = 95;
    }
    int x1 = cx + (int)(cs * rInner);
    int y1 = cy + (int)(sn * rInner);
    int x2 = cx + (int)(cs * rOuter);
    int y2 = cy + (int)(sn * rOuter);
    if (isHour) {
      canvas.drawWideLine(x1, y1, x2, y2, (i % 15 == 0) ? 2.5f : 1.8f, col);
    } else {
      canvas.drawLine(x1, y1, x2, y2, col);
    }
  }

  // So 12, 3, 6, 9
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextSize(1);
  canvas.setTextColor(canvas.color565(210, 225, 245));
  canvas.drawString("12", cx, 36);
  canvas.drawString("3", 204, cy);
  canvas.drawString("6", cx, 204);
  canvas.drawString("9", 36, cy);

  // O ngay thang + cham Wi-Fi
  char dateBuf[16];
  snprintf(dateBuf, sizeof(dateBuf), "%s %02d/%02d", vietWeekday(ti.tm_wday),
           ti.tm_mday, ti.tm_mon + 1);
  canvas.fillRoundRect(cx - 42, 148, 84, 22, 6, canvas.color565(18, 28, 46));
  canvas.drawRoundRect(cx - 42, 148, 84, 22, 6, canvas.color565(50, 90, 130));
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(dateBuf, cx, 159);
  canvas.fillCircle(cx, 66, 4, wifiDotColor());

  // Tinh goc 3 kim (kim giay troi muot)
  float sec = ti.tm_sec + fracSec;
  float min = ti.tm_min + sec / 60.0f;
  float hr = (ti.tm_hour % 12) + min / 60.0f;

  float hAng = (hr * 30.0f - 90.0f) * DEG_TO_RAD;
  float mAng = (min * 6.0f - 90.0f) * DEG_TO_RAD;
  float sAng = (sec * 6.0f - 90.0f) * DEG_TO_RAD;

  // Kim gio
  canvas.drawWideLine(cx - (int)(cosf(hAng) * 14), cy - (int)(sinf(hAng) * 14),
                      cx + (int)(cosf(hAng) * 58), cy + (int)(sinf(hAng) * 58),
                      5.0f, TFT_WHITE);
  // Kim phut
  canvas.drawWideLine(cx - (int)(cosf(mAng) * 18), cy - (int)(sinf(mAng) * 18),
                      cx + (int)(cosf(mAng) * 84), cy + (int)(sinf(mAng) * 84),
                      3.2f, canvas.color565(180, 230, 255));
  // Kim giay mau do cam
  canvas.drawWideLine(cx - (int)(cosf(sAng) * 22), cy - (int)(sinf(sAng) * 22),
                      cx + (int)(cosf(sAng) * 96), cy + (int)(sinf(sAng) * 96),
                      1.6f, canvas.color565(255, 75, 75));

  // Chot tam
  canvas.fillCircle(cx, cy, 7, TFT_WHITE);
  canvas.fillCircle(cx, cy, 3, canvas.color565(255, 75, 75));
}

// =======================================================
// MAT 1: DONG HO SO THE THAO + VONG CUNG TIEN DO
// =======================================================
static void drawSportDigitalFace(const struct tm &ti, float fracSec) {
  const int cx = 120, cy = 120;
  canvas.fillScreen(TFT_BLACK);

  // Vong nen giay va phut
  canvas.fillArc(cx, cy, 117, 108, 0, 360, canvas.color565(22, 26, 36));
  canvas.fillArc(cx, cy, 102, 95, 0, 360, canvas.color565(20, 28, 30));

  // Vong cung giay troi muot (bat dau tu dinh 12h = 270 deg)
  float secAngle = (ti.tm_sec + fracSec) * 6.0f;
  if (secAngle > 0.5f) {
    canvas.fillArc(cx, cy, 117, 108, 270.0f, 270.0f + secAngle,
                   canvas.color565(0, 215, 255));
  }
  // Vong cung phut
  float minAngle = (ti.tm_min + ti.tm_sec / 60.0f) * 6.0f;
  if (minAngle > 0.5f) {
    canvas.fillArc(cx, cy, 102, 95, 270.0f, 270.0f + minAngle,
                   canvas.color565(120, 255, 90));
  }

  // Gio : Phut lon o giua
  char hmBuf[8];
  snprintf(hmBuf, sizeof(hmBuf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(6);
  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(hmBuf, cx, 106);

  // Giay dang vien thuoc
  char secBuf[8];
  snprintf(secBuf, sizeof(secBuf), "%02d", ti.tm_sec);
  canvas.fillRoundRect(cx - 22, 138, 44, 24, 10, canvas.color565(0, 55, 75));
  canvas.setTextFont(4);
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(secBuf, cx, 151);

  // Ngay thang o tren
  char dateBuf[24];
  snprintf(dateBuf, sizeof(dateBuf), "%s %02d/%02d/%04d",
           vietWeekday(ti.tm_wday), ti.tm_mday, ti.tm_mon + 1,
           ti.tm_year + 1900);
  canvas.setTextFont(2);
  canvas.setTextColor(canvas.color565(255, 200, 70));
  canvas.drawString(dateBuf, cx, 62);

  // Trang thai Wi-Fi o duoi
  canvas.fillCircle(cx - 28, 182, 4, wifiDotColor());
  canvas.setTextFont(1);
  canvas.setTextColor(canvas.color565(170, 180, 200));
  canvas.drawString(gNtpSynced ? "NTP OK" : (gWifiConfigured ? "WIFI..." : "OFFLINE"),
                    cx + 8, 182);
}

// =======================================================
// MAT 2: CYBER NEON TOI GIAN (GIO/PHUT XEP CHONG)
// =======================================================
static void drawNeonMinimalFace(const struct tm &ti, float fracSec) {
  const int cx = 120, cy = 120;
  canvas.fillScreen(canvas.color565(5, 8, 10));

  // 24 vach neon chia gio quanh vien
  int activeSeg = (int)((ti.tm_sec + fracSec) / 2.5f);
  for (int i = 0; i < 24; i++) {
    float a0 = 270.0f + i * 15.0f;
    uint16_t col = (i <= activeSeg) ? canvas.color565(255, 165, 0)
                                    : canvas.color565(28, 32, 36);
    canvas.fillArc(cx, cy, 118, 111, a0, a0 + 10.0f, col);
  }

  // Gio to ben tren, phut to ben duoi
  char hBuf[4], mBuf[4];
  snprintf(hBuf, sizeof(hBuf), "%02d", ti.tm_hour);
  snprintf(mBuf, sizeof(mBuf), "%02d", ti.tm_min);

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(7);
  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(hBuf, cx, 78);

  canvas.setTextColor(canvas.color565(0, 255, 170));
  canvas.drawString(mBuf, cx, 140);

  // Thanh thong tin duoi cung
  char subBuf[24];
  snprintf(subBuf, sizeof(subBuf), "%s %02d-%02d  :%02d",
           vietWeekday(ti.tm_wday), ti.tm_mday, ti.tm_mon + 1, ti.tm_sec);
  canvas.setTextFont(2);
  canvas.setTextColor(canvas.color565(255, 190, 80));
  canvas.drawString(subBuf, cx, 192);
  canvas.fillCircle(cx, 32, 4, wifiDotColor());
}

static void drawToastOverlay() {
  if (millis() < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(46, 18, 148, 26, 12, canvas.color565(20, 20, 28));
    canvas.drawRoundRect(46, 18, 148, 26, 12, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 31);
  }
}

static void handleInputs() {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;
  unsigned long now = millis();

  // 3 nut ben hong (debounce 220ms)
  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      gFace = (gFace + 1) % kFaceCount;
      showToast("Mat dong ho " + String(gFace + 1));
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      gFace = (gFace + kFaceCount - 1) % kFaceCount;
      showToast("Mat dong ho " + String(gFace + 1));
      lastBtnMs = now;
    } else if (digitalRead(SW_PW) == LOW) {
      gBrightnessIdx = (gBrightnessIdx + 1) % 4;
      tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
      int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
      showToast("Do sang: " + String(pct) + "%");
      lastBtnMs = now;
    }
  }

  // Cam ung CST816S: cham phai = doi mat tiep, cham trai = mat truoc, cham giua = do sang
  uint16_t tx = 0, ty = 0;
  bool pressed = tft.getTouch(&tx, &ty);
  if (pressed && !touchDown) {
    touchDown = true;
    if (tx > 155) {
      gFace = (gFace + 1) % kFaceCount;
      showToast("Mat dong ho " + String(gFace + 1));
    } else if (tx < 85) {
      gFace = (gFace + kFaceCount - 1) % kFaceCount;
      showToast("Mat dong ho " + String(gFace + 1));
    } else {
      gBrightnessIdx = (gBrightnessIdx + 1) % 4;
      tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
      int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
      showToast("Do sang: " + String(pct) + "%");
    }
  } else if (!pressed) {
    touchDown = false;
  }
}

void setup() {
  Serial.begin(115200);
  delay(400);

  pinMode(SW_UP, INPUT_PULLUP);
  pinMode(SW_PW, INPUT_PULLUP);
  pinMode(SW_DOWN, INPUT_PULLUP);

  setFallbackCompileTime();

  // Doc Wi-Fi da luu trong NVS (uu tien DEFAULT_WIFI_SSID neu nguoi dung da dien)
  prefs.begin("clock", false);
  if (strlen(DEFAULT_WIFI_SSID) > 0) {
    gWifiSsid = DEFAULT_WIFI_SSID;
    gWifiPass = DEFAULT_WIFI_PASS;
  } else {
    gWifiSsid = prefs.getString("ssid", "");
    gWifiPass = prefs.getString("pass", "");
  }

  tft.init();
  tft.setRotation(0);
  tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);

  // Tao full-screen sprite 240x240 tren PSRAM de ve muot khong nhay
  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    Serial.println("[ERR] Khong tao duoc PSRAM sprite!");
  }

  Serial.println("==========================================");
  Serial.println("JXL+ ESP32-S3 Smart Round Clock (proj_2)");
  Serial.printf("Free PSRAM: %lu bytes\n", (unsigned long)ESP.getFreePsram());
  Serial.println("Go 'wifi <ten_wifi> <mat_khau>' de dong bo gio NTP.");
  Serial.println("==========================================");

  startWifiAndNtp();
}

void loop() {
  handleSerialCommands();
  handleInputs();

  // Kiem tra trang thai dong bo NTP moi 2 giay
  if (gWifiConfigured && !gNtpSynced && millis() - gLastNtpCheck > 2000) {
    gLastNtpCheck = millis();
    if (WiFi.status() == WL_CONNECTED) {
      struct tm ti;
      if (getLocalTime(&ti, 10) && ti.tm_year + 1900 >= 2024) {
        gNtpSynced = true;
        Serial.printf("[NTP] Da dong bo gio: %02d:%02d:%02d %02d/%02d/%04d\n",
                      ti.tm_hour, ti.tm_min, ti.tm_sec, ti.tm_mday,
                      ti.tm_mon + 1, ti.tm_year + 1900);
        showToast("NTP da dong bo!", 1800);
      }
    }
  }

  // Lay thoi gian hien tai kem mili-giay de kim giay troi muot
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm ti;
  localtime_r(&tv.tv_sec, &ti);
  float fracSec = tv.tv_usec / 1000000.0f;

  switch (gFace) {
  case 0:
    drawAnalogFace(ti, fracSec);
    break;
  case 1:
    drawSportDigitalFace(ti, fracSec);
    break;
  default:
    drawNeonMinimalFace(ti, fracSec);
    break;
  }

  drawToastOverlay();
  canvas.pushSprite(0, 0);
  delay(25); // ~40 FPS muot ma
}
