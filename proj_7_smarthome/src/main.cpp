#include <Arduino.h>
#include <LittleFS.h>
#include <LovyanGFX.hpp>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>

// =======================================================
// WI-FI HOTSPOT DIEU KHIEN BANG DIEN THOAI (http://192.168.4.1)
// =======================================================
static const char *AP_SSID = "SmartHome-3D";
static const char *AP_PASS = "12345678";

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
WebServer server(80);

static constexpr int kW = 240;
static constexpr int kH = 240;
static constexpr size_t kPixels = kW * kH;

static uint16_t *gBufOff = nullptr;
static uint16_t *gBufOn = nullptr;
static uint8_t *gRoomMap = nullptr;
static uint16_t *gBufOut = nullptr;
static bool gAssetsOk = false;

// 6 che do hoat dong
enum HomeMode {
  MODE_MANUAL = 0,
  MODE_SLEEP,
  MODE_CINEMA,
  MODE_RAIN,
  MODE_PARTY,
  MODE_POMODORO,
  MODE_COUNT
};

static const char *kModeNames[MODE_COUNT] = {
    "THU CONG", "DI NGU", "XEM PHIM", "MUA DEM", "PARTY RGB", "POMODORO"};

static int gMode = MODE_MANUAL;

// 4 phong (index 1..4)
static const char *kRoomNames[5] = {
    "", "PHONG NGU", "PHONG KHACH", "LAM VIEC", "PHONG BEP"};
static bool gRoomOn[5] = {false, true, false, false, true};
static float gRoomTarget[5] = {0.0f, 1.0f, 0.0f, 0.0f, 1.0f};
static float gRoomLvl[5] = {0.0f, 1.0f, 0.0f, 0.0f, 1.0f};

// Pomodoro 25 phut lam viec / 5 phut nghi
static constexpr unsigned long kFocusMs = 25UL * 60UL * 1000UL;
static constexpr unsigned long kBreakMs = 5UL * 60UL * 1000UL;
static bool gPomoBreak = false;
static unsigned long gPomoStartMs = 0;

// Hat mua & sam chop cho che do MUA DEM
struct RainDrop {
  float x, y, speed;
  int len;
};
static constexpr int kRainCount = 28;
static RainDrop gRain[kRainCount];
static float gLightning = 0.0f;
static unsigned long gNextLightningMs = 3500;

static const uint8_t kBrightnessLevels[] = {70, 135, 200, 255};
static int gBrightnessIdx = 3;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static void showToast(const String &msg, unsigned long ms = 1300) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static inline uint16_t blend565(uint16_t c0, uint16_t c1, uint8_t alpha) {
  if (alpha == 0) return c0;
  if (alpha == 255) return c1;
  uint8_t r0 = (c0 >> 11) & 0x1F, g0 = (c0 >> 5) & 0x3F, b0 = c0 & 0x1F;
  uint8_t r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
  uint8_t r = r0 + (((int)(r1 - r0) * alpha) >> 8);
  uint8_t g = g0 + (((int)(g1 - g0) * alpha) >> 8);
  uint8_t b = b0 + (((int)(b1 - b0) * alpha) >> 8);
  return (r << 11) | (g << 5) | b;
}

// Nhuom mau RGB (tint) cho anh goc RGB565 (dung cho Party RGB / Cinema TV)
static inline uint16_t tint565(uint16_t c, uint8_t tr, uint8_t tg, uint8_t tb) {
  uint8_t r = ((c >> 11) & 0x1F) * tr >> 8;
  uint8_t g = ((c >> 5) & 0x3F) * tg >> 8;
  uint8_t b = (c & 0x1F) * tb >> 8;
  return (r << 11) | (g << 5) | b;
}

static void hsvToRgb255(float h, uint8_t &r, uint8_t &g, uint8_t &b) {
  h = fmodf(h, 360.0f);
  if (h < 0) h += 360.0f;
  float x = 1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f);
  float rf = 0, gf = 0, bf = 0;
  if (h < 60)       { rf = 1; gf = x; bf = 0; }
  else if (h < 120) { rf = x; gf = 1; bf = 0; }
  else if (h < 180) { rf = 0; gf = 1; bf = x; }
  else if (h < 240) { rf = 0; gf = x; bf = 1; }
  else if (h < 300) { rf = x; gf = 0; bf = 1; }
  else              { rf = 1; gf = 0; bf = x; }
  // Giu do sang nen toi thieu 45% de khong bi qua toi
  r = (uint8_t)(110 + rf * 145);
  g = (uint8_t)(110 + gf * 145);
  b = (uint8_t)(110 + bf * 145);
}

static bool loadFileToPsram(const char *path, void **dst, size_t expectedSize) {
  File f = LittleFS.open(path, "r");
  if (!f || f.size() != expectedSize) {
    if (f) f.close();
    return false;
  }
  *dst = ps_malloc(expectedSize);
  if (!*dst) {
    f.close();
    return false;
  }
  f.read((uint8_t *)(*dst), expectedSize);
  f.close();
  return true;
}

static void applyMode(int newMode) {
  gMode = (newMode + MODE_COUNT) % MODE_COUNT;
  if (gMode == MODE_SLEEP) {
    gRoomOn[1] = true; gRoomOn[2] = false; gRoomOn[3] = false; gRoomOn[4] = false;
  } else if (gMode == MODE_CINEMA) {
    gRoomOn[1] = false; gRoomOn[2] = true; gRoomOn[3] = false; gRoomOn[4] = false;
  } else if (gMode == MODE_RAIN) {
    gRoomOn[1] = true; gRoomOn[2] = false; gRoomOn[3] = true; gRoomOn[4] = false;
  } else if (gMode == MODE_PARTY) {
    for (int i = 1; i <= 4; i++) gRoomOn[i] = true;
  } else if (gMode == MODE_POMODORO) {
    gPomoBreak = false;
    gPomoStartMs = millis();
    gRoomOn[1] = false; gRoomOn[2] = false; gRoomOn[3] = true; gRoomOn[4] = false;
  }
  showToast(kModeNames[gMode]);
}

static void toggleRoom(int r) {
  if (gMode != MODE_MANUAL) {
    gMode = MODE_MANUAL;
  }
  if (r == 0) {
    bool anyOff = !(gRoomOn[1] && gRoomOn[2] && gRoomOn[3] && gRoomOn[4]);
    for (int i = 1; i <= 4; i++) gRoomOn[i] = anyOff;
    showToast(anyOff ? "BAT TAT CA" : "TAT TAT CA");
  } else if (r >= 1 && r <= 4) {
    gRoomOn[r] = !gRoomOn[r];
    showToast(String(kRoomNames[r]) + (gRoomOn[r] ? ": ON" : ": OFF"));
  }
}

// =======================================================
// WEB DASHBOARD DIEU KHIEN BANG DIEN THOAI (http://192.168.4.1)
// =======================================================
static const char kWebHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SmartHome 3D Pro</title>
<style>
body{margin:0;font-family:-apple-system,system-ui,sans-serif;background:#10131b;color:#fff;padding:16px}
h2{margin:0 0 4px;font-size:19px;text-align:center}
.sub{text-align:center;color:#8e99b3;font-size:12px;margin-bottom:14px}
.sec{max-width:420px;margin:12px auto 6px;font-size:12px;color:#7aa2f7;letter-spacing:.8px;font-weight:700}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px;max-width:420px;margin:0 auto}
.card{background:#1b2030;border-radius:14px;padding:14px 12px;cursor:pointer;border:2px solid #282f44;transition:.18s;user-select:none}
.card.on{background:#2d2514;border-color:#ffb703;box-shadow:0 0 16px rgba(255,183,3,.26)}
.card.act{background:#182b3a;border-color:#00d4ff;box-shadow:0 0 14px rgba(0,212,255,.28)}
.title{font-weight:700;font-size:14px;margin-bottom:4px}
.state{font-size:12px;color:#8e99b3}
.card.on .state{color:#ffd166;font-weight:600}
.card.act .state{color:#7ce8ff;font-weight:600}
.wide{grid-column:1 / span 2;text-align:center}
</style></head><body>
<h2>SmartHome 3D - TFT Display</h2>
<div class="sub">Cham tren dien thoai hoac truc tiep len ngoi nha 3D</div>

<div class="sec">DIEU KHIEN TUNG PHONG</div>
<div class="grid">
  <div class="card" id="r1" onclick="tog(1)"><div class="title">DEN 1</div><div class="state" id="s1">Off</div></div>
  <div class="card" id="r2" onclick="tog(2)"><div class="title">DEN 2</div><div class="state" id="s2">Off</div></div>
  <div class="card" id="r3" onclick="tog(3)"><div class="title">DEN 3</div><div class="state" id="s3">Off</div></div>
  <div class="card" id="r4" onclick="tog(4)"><div class="title">DEN 4</div><div class="state" id="s4">Off</div></div>
  <div class="card wide" id="all" onclick="tog(0)"><div class="title">TAT CA DEN</div><div class="state">Bat / Tat het 4 phong</div></div>
</div>

<div class="sec">CHE DO NGU CANH & HIEU UNG</div>
<div class="grid">
  <div class="card" id="m0" onclick="mode(0)"><div class="title">Thu cong</div><div class="state">Cham tung phong</div></div>
  <div class="card" id="m1" onclick="mode(1)"><div class="title">Di ngu</div><div class="state">Den ngu mo 35%</div></div>
  <div class="card" id="m2" onclick="mode(2)"><div class="title">Xem phim</div><div class="state">Anh sang TV</div></div>
  <div class="card" id="m3" onclick="mode(3)"><div class="title">Mua dem</div><div class="state">Mua + sam chop</div></div>
  <div class="card" id="m4" onclick="mode(4)"><div class="title">Party RGB</div><div class="state">Den RGB 4 phong</div></div>
  <div class="card" id="m5" onclick="mode(5)"><div class="title">Pomodoro</div><div class="state">25p lam / 5p nghi</div></div>
</div>
<script>
const names=['','Phong ngu','Phong khach','Lam viec','Phong bep'];
function render(d){
  for(let i=1;i<=4;i++){
    const on=d['r'+i]==1;
    document.getElementById('r'+i).className='card'+(on?' on':'');
    document.getElementById('s'+i).innerText=names[i]+' • '+(on?'On':'Off');
  }
  for(let m=0;m<6;m++){
    document.getElementById('m'+m).className='card'+(d.mode==m?' act':'');
  }
}
function sync(){fetch('/api/state').then(r=>r.json()).then(render).catch(()=>{});}
function tog(id){fetch('/api/toggle?room='+id).then(r=>r.json()).then(render);}
function mode(m){fetch('/api/mode?id='+m).then(r=>r.json()).then(render);}
sync(); setInterval(sync, 1200);
</script></body></html>
)rawliteral";

static String jsonState() {
  return String("{\"r1\":") + (gRoomOn[1] ? "1" : "0") +
         ",\"r2\":" + (gRoomOn[2] ? "1" : "0") +
         ",\"r3\":" + (gRoomOn[3] ? "1" : "0") +
         ",\"r4\":" + (gRoomOn[4] ? "1" : "0") +
         ",\"mode\":" + String(gMode) + "}";
}

static void setupWebServer() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("[WiFi AP] SSID: %s | PASS: %s | URL: http://%s\n", AP_SSID,
                AP_PASS, WiFi.softAPIP().toString().c_str());

  server.on("/", []() { server.send_P(200, "text/html", kWebHtml); });
  server.on("/api/state", []() { server.send(200, "application/json", jsonState()); });
  server.on("/api/toggle", []() {
    if (server.hasArg("room")) toggleRoom(server.arg("room").toInt());
    server.send(200, "application/json", jsonState());
  });
  server.on("/api/mode", []() {
    if (server.hasArg("id")) applyMode(server.arg("id").toInt());
    server.send(200, "application/json", jsonState());
  });
  server.begin();
}

static void handleInputs() {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;
  unsigned long now = millis();

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      if (gMode == MODE_POMODORO) {
        gPomoBreak = !gPomoBreak;
        gPomoStartMs = now;
        showToast(gPomoBreak ? "NGHI 5 PHUT" : "TAP TRUNG 25P");
      } else {
        toggleRoom(0);
      }
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      applyMode(gMode + 1);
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
    if (gAssetsOk && tx < kW && ty < kH) {
      uint8_t room = gRoomMap[ty * kW + tx];
      if (room >= 1 && room <= 4) {
        toggleRoom(room);
      } else {
        // Cham mep ngoai -> doi nhanh che do tiep theo
        applyMode(gMode + 1);
      }
    }
  } else if (!pressed) {
    touchDown = false;
  }
}

static void updateEffects(unsigned long now, float t) {
  // Tinh muc sang muc tieu cho tung phong theo che do
  for (int r = 1; r <= 4; r++) {
    gRoomTarget[r] = gRoomOn[r] ? 1.0f : 0.0f;
  }

  if (gMode == MODE_SLEEP) {
    gRoomTarget[1] = 0.34f + 0.08f * sinf(t * 1.4f); // Den ngu tho nhe
  } else if (gMode == MODE_CINEMA) {
    // Hieu ung anh sang TV nhap nhay tu nhien trong phong khach
    float tv = 0.62f + 0.16f * sinf(t * 4.3f) + 0.08f * sinf(t * 11.7f);
    gRoomTarget[2] = constrain(tv, 0.35f, 0.92f);
  } else if (gMode == MODE_RAIN) {
    gRoomTarget[1] = 0.72f + 0.05f * sinf(t * 6.0f);
    gRoomTarget[3] = 0.85f + 0.06f * sinf(t * 8.5f);
    if (now >= gNextLightningMs) {
      gLightning = 1.0f;
      gNextLightningMs = now + random(3500, 8500);
    }
    if (gLightning > 0.01f) {
      gLightning *= 0.80f;
    } else {
      gLightning = 0.0f;
    }
    for (auto &d : gRain) {
      d.x -= d.speed * 0.35f;
      d.y += d.speed;
      if (d.y > 245 || d.x < -10) {
        d.x = random(20, 270);
        d.y = random(-20, 10);
        d.speed = 4.5f + random(0, 40) * 0.1f;
        d.len = random(8, 15);
      }
    }
  } else if (gMode == MODE_POMODORO) {
    unsigned long dur = gPomoBreak ? kBreakMs : kFocusMs;
    if (now - gPomoStartMs >= dur) {
      gPomoBreak = !gPomoBreak;
      gPomoStartMs = now;
      showToast(gPomoBreak ? "NGHI NGOI 5P!" : "TAP TRUNG 25P!", 2000);
    }
    if (!gPomoBreak) {
      gRoomOn[1] = false; gRoomOn[2] = false; gRoomOn[3] = true; gRoomOn[4] = false;
      gRoomTarget[1] = 0.0f; gRoomTarget[2] = 0.0f; gRoomTarget[3] = 1.0f; gRoomTarget[4] = 0.0f;
    } else {
      gRoomOn[1] = false; gRoomOn[2] = true; gRoomOn[3] = false; gRoomOn[4] = true;
      gRoomTarget[1] = 0.0f; gRoomTarget[2] = 1.0f; gRoomTarget[3] = 0.0f; gRoomTarget[4] = 1.0f;
    }
  }

  for (int r = 1; r <= 4; r++) {
    float diff = gRoomTarget[r] - gRoomLvl[r];
    if (fabsf(diff) > 0.005f) {
      gRoomLvl[r] += diff * 0.22f;
    } else {
      gRoomLvl[r] = gRoomTarget[r];
    }
  }
}

static void renderHouse(unsigned long now, float t) {
  uint8_t alphas[5] = {0, 0, 0, 0, 0};
  uint8_t tr[5] = {255, 255, 255, 255, 255};
  uint8_t tg[5] = {255, 255, 255, 255, 255};
  uint8_t tb[5] = {255, 255, 255, 255, 255};
  bool useTint = false;

  for (int r = 1; r <= 4; r++) {
    float lvl = gRoomLvl[r];
    if (gMode == MODE_RAIN && gLightning > 0.05f) {
      lvl = max(lvl, gLightning);
    }
    alphas[r] = (uint8_t)constrain((int)roundf(lvl * 255.0f), 0, 255);
  }

  if (gMode == MODE_PARTY) {
    useTint = true;
    for (int r = 1; r <= 4; r++) {
      hsvToRgb255(t * 75.0f + r * 90.0f, tr[r], tg[r], tb[r]);
    }
  } else if (gMode == MODE_CINEMA) {
    useTint = true;
    // Tong xanh tim rap phim cho phong khach
    tr[2] = 140; tg[2] = 185; tb[2] = 255;
  }

  uint8_t flashAlpha = (gMode == MODE_RAIN) ? (uint8_t)(gLightning * 180.0f) : 0;

  for (size_t i = 0; i < kPixels; i++) {
    uint8_t r = gRoomMap[i];
    if (r == 0) {
      gBufOut[i] = (flashAlpha > 0) ? blend565(gBufOff[i], gBufOn[i], flashAlpha)
                                    : gBufOff[i];
    } else {
      uint16_t lit = useTint ? tint565(gBufOn[i], tr[r], tg[r], tb[r]) : gBufOn[i];
      gBufOut[i] = blend565(gBufOff[i], lit, alphas[r]);
    }
  }

  canvas.pushImage(0, 0, kW, kH, gBufOut);

  // Ve hat mua roi cheo o che do MUA DEM
  if (gMode == MODE_RAIN) {
    uint16_t rainCol = (gLightning > 0.3f) ? TFT_WHITE : canvas.color565(120, 195, 255);
    for (const auto &d : gRain) {
      canvas.drawLine((int)d.x, (int)d.y, (int)(d.x - d.len * 0.35f),
                      (int)(d.y + d.len), rainCol);
    }
  }

  // Vong dem nguoc Pomodoro quanh vien tron
  if (gMode == MODE_POMODORO) {
    unsigned long dur = gPomoBreak ? kBreakMs : kFocusMs;
    unsigned long el = min(dur, now - gPomoStartMs);
    float remRatio = 1.0f - ((float)el / (float)dur);
    uint16_t arcCol = gPomoBreak ? canvas.color565(0, 235, 135)
                                 : canvas.color565(0, 215, 255);
    canvas.fillArc(120, 120, 119, 115, 0, 360, canvas.color565(20, 28, 38));
    if (remRatio > 0.005f) {
      canvas.fillArc(120, 120, 119, 115, 270.0f, 270.0f + remRatio * 360.0f, arcCol);
    }
    unsigned long remSec = (dur - el) / 1000;
    char tbuf[16];
    snprintf(tbuf, sizeof(tbuf), "%s %02lu:%02lu", gPomoBreak ? "BREAK" : "FOCUS",
             remSec / 60, remSec % 60);
    canvas.fillRoundRect(68, 12, 104, 20, 8, canvas.color565(12, 18, 28));
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(arcCol);
    canvas.drawString(tbuf, 120, 22);
  }

  // 4 cham trang thai nho o day
  for (int r = 1; r <= 4; r++) {
    int dx = 90 + (r - 1) * 20;
    uint16_t col = gRoomOn[r] ? canvas.color565(255, 200, 50)
                              : canvas.color565(45, 55, 75);
    canvas.fillCircle(dx, 224, 4, col);
  }

  // Toast thong bao (khong de len dong ho Pomodoro)
  if (now < gToastUntil && !gToastText.isEmpty()) {
    int ty = (gMode == MODE_POMODORO) ? 38 : 14;
    canvas.fillRoundRect(46, ty, 148, 24, 10, canvas.color565(16, 20, 30));
    canvas.drawRoundRect(46, ty, 148, 24, 10, canvas.color565(255, 195, 50));
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, ty + 12);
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

  for (auto &d : gRain) {
    d.x = random(0, 260);
    d.y = random(0, 240);
    d.speed = 4.5f + random(0, 40) * 0.1f;
    d.len = random(8, 15);
  }

  tft.init();
  tft.setRotation(0);
  tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  canvas.createSprite(kW, kH);
  canvas.setSwapBytes(true);

  if (LittleFS.begin(true)) {
    bool ok1 = loadFileToPsram("/house_off.bin", (void **)&gBufOff, kPixels * 2);
    bool ok2 = loadFileToPsram("/house_on.bin", (void **)&gBufOn, kPixels * 2);
    bool ok3 = loadFileToPsram("/room_map.bin", (void **)&gRoomMap, kPixels);
    gBufOut = (uint16_t *)ps_malloc(kPixels * 2);
    gAssetsOk = ok1 && ok2 && ok3 && (gBufOut != nullptr);
  }

  setupWebServer();

  if (!gAssetsOk) {
    canvas.fillScreen(TFT_BLACK);
    canvas.drawCircle(120, 120, 117, TFT_YELLOW);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_YELLOW);
    canvas.drawString("Thieu anh 3D!", 120, 105);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString("Chay pio run -t uploadfs", 120, 130);
    canvas.pushSprite(0, 0);
  } else {
    showToast("SmartHome 3D Pro", 1600);
  }
}

void loop() {
  server.handleClient();
  handleInputs();

  if (!gAssetsOk) {
    delay(20);
    return;
  }

  unsigned long now = millis();
  float t = now * 0.001f;
  updateEffects(now, t);
  renderHouse(now, t);

  unsigned long elapsed = millis() - now;
  if (elapsed < 22) delay(22 - elapsed);
}
