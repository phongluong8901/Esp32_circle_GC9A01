#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>

// =======================================================
// WI-FI SUA DANH SACH VONG QUAY (http://192.168.4.1)
// =======================================================
static const char *AP_SSID = "LuckyWheel-3D";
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
Preferences prefs;
WebServer server(80);

// 0 = Lucky Wheel ("Hom nay an gi?"), 1 = Circular Pong 60fps
static int gAppMode = 0;
static const uint8_t kBrightnessLevels[] = {70, 135, 200, 255};
static int gBrightnessIdx = 2;
static String gToastText = "";
static unsigned long gToastUntil = 0;

static void showToast(const String &msg, unsigned long ms = 1200) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

// =======================================================
// DU LIEU VONG QUAY MAY MAN (8 O, LUU VAO NVS)
// =======================================================
static constexpr int kWheelSlices = 8;
static String gItems[kWheelSlices];
static float gWheelAngle = 0.0f; // Do (0..360)
static float gWheelVel = 0.0f;   // Do/frame
static bool gWheelSpinning = false;
static int gWinnerIdx = -1;
static unsigned long gWinnerShowUntil = 0;
static float gLastTouchAng = 0.0f;
static bool gWheelDragging = false;

static uint16_t sliceColor(int i) {
  static const uint8_t rgb[8][3] = {
      {235, 65, 85},   {255, 145, 30}, {235, 195, 20}, {40, 195, 110},
      {0, 185, 225},   {65, 115, 245}, {165, 85, 240}, {240, 80, 175}};
  return canvas.color565(rgb[i % 8][0], rgb[i % 8][1], rgb[i % 8][2]);
}

static void loadWheelItems() {
  static const char *kDefaults[kWheelSlices] = {
      "PHO BO", "BUN CHA", "COM TAM", "BANH MI",
      "MI CAY", "LAU",     "PIZZA",   "GA RAN"};
  prefs.begin("proj9", false);
  for (int i = 0; i < kWheelSlices; i++) {
    gItems[i] = prefs.getString(("w" + String(i)).c_str(), kDefaults[i]);
  }
}

static void spinWheel(float speed = 0.0f) {
  if (fabsf(speed) < 6.0f) {
    gWheelVel = 16.0f + (random(0, 140) * 0.1f);
  } else {
    gWheelVel = constrain(speed, -32.0f, 32.0f);
  }
  gWheelSpinning = true;
  gWinnerIdx = -1;
}

// =======================================================
// DU LIEU GAME CIRCULAR PONG 60FPS
// =======================================================
static constexpr float kArenaR = 104.0f;
static constexpr float kPaddleHalfDeg = 22.0f;
static float gPaddleDeg = 90.0f;
static float gBallX = 120.0f, gBallY = 120.0f;
static float gBallVX = 2.6f, gBallVY = 2.1f;
static int gScore = 0;
static int gBestScore = 0;
static bool gGameOver = false;
static float gTrailX[8], gTrailY[8];

static void resetPong() {
  gBallX = 120.0f;
  gBallY = 120.0f;
  float ang = random(0, 360) * DEG_TO_RAD;
  gBallVX = cosf(ang) * 2.8f;
  gBallVY = sinf(ang) * 2.8f;
  gScore = 0;
  gGameOver = false;
  for (int i = 0; i < 8; i++) {
    gTrailX[i] = 120.0f;
    gTrailY[i] = 120.0f;
  }
}

// =======================================================
// WEB SUA DANH SACH MON AN (http://192.168.4.1)
// =======================================================
static const char kWebHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Lucky Wheel - Hom nay an gi?</title>
<style>
body{margin:0;font-family:-apple-system,system-ui,sans-serif;background:#10131c;color:#fff;padding:16px}
.box{max-width:420px;margin:0 auto}
h2{text-align:center;margin:0 0 6px}
.sub{text-align:center;color:#8e99b3;font-size:12px;margin-bottom:14px}
input{width:100%;box-sizing:border-box;background:#1b2030;border:1px solid #323c58;border-radius:10px;color:#fff;padding:9px 10px;font-size:14px;margin-bottom:8px}
button{width:100%;padding:12px;border:none;border-radius:12px;font-weight:700;font-size:15px;cursor:pointer;margin-top:6px}
.save{background:#00d4ff;color:#05141f}
.spin{background:#ffb703;color:#1b1200}
.msg{text-align:center;color:#00e68a;font-size:13px;min-height:18px;margin-top:8px}
</style></head><body><div class="box">
<h2>Vong quay "Hom nay an gi?"</h2>
<div class="sub">Sua 8 lua chon roi bam Luu (khong dau cho dep tren man hinh)</div>
<div id="inputs"></div>
<button class="save" onclick="save()">LUU DANH SACH</button>
<button class="spin" onclick="fetch('/api/spin')">QUAY NGAY!</button>
<div class="msg" id="msg"></div>
</div><script>
const wrap=document.getElementById('inputs');
for(let i=0;i<8;i++){
  const el=document.createElement('input');
  el.id='w'+i; el.maxLength=10; el.placeholder='Lua chon '+(i+1);
  wrap.appendChild(el);
}
fetch('/api/get').then(r=>r.json()).then(d=>{
  for(let i=0;i<8;i++) document.getElementById('w'+i).value=d[i]||'';
});
function save(){
  let q=[];
  for(let i=0;i<8;i++) q.push('w'+i+'='+encodeURIComponent(document.getElementById('w'+i).value.trim()||('MON '+(i+1))));
  fetch('/api/save?'+q.join('&')).then(()=>{
    document.getElementById('msg').innerText='Da luu 8 lua chon!';
    setTimeout(()=>document.getElementById('msg').innerText='',2000);
  });
}
</script></body></html>
)rawliteral";

static void setupWebServer() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  server.on("/", []() { server.send_P(200, "text/html", kWebHtml); });
  server.on("/api/get", []() {
    String j = "[";
    for (int i = 0; i < kWheelSlices; i++) {
      if (i > 0) j += ",";
      j += "\"" + gItems[i] + "\"";
    }
    j += "]";
    server.send(200, "application/json", j);
  });
  server.on("/api/save", []() {
    for (int i = 0; i < kWheelSlices; i++) {
      String k = "w" + String(i);
      if (server.hasArg(k)) {
        gItems[i] = server.arg(k).substring(0, 10);
        prefs.putString(k.c_str(), gItems[i]);
      }
    }
    showToast("DA CAP NHAT!");
    server.send(200, "text/plain", "OK");
  });
  server.on("/api/spin", []() {
    gAppMode = 0;
    spinWheel();
    server.send(200, "text/plain", "OK");
  });
  server.begin();
}

// =======================================================
// RENDER LUCKY WHEEL
// =======================================================
static void updateAndRenderWheel(unsigned long now) {
  if (gWheelSpinning) {
    gWheelAngle = fmodf(gWheelAngle + gWheelVel + 360.0f, 360.0f);
    gWheelVel *= 0.982f;
    if (fabsf(gWheelVel) < 0.08f) {
      gWheelVel = 0.0f;
      gWheelSpinning = false;
      // Kim chi o dinh 12h = 270 deg
      float rel = fmodf(270.0f - gWheelAngle + 720.0f, 360.0f);
      gWinnerIdx = ((int)(rel / (360.0f / kWheelSlices))) % kWheelSlices;
      gWinnerShowUntil = now + 4000;
    }
  }

  canvas.fillScreen(TFT_BLACK);
  const float sliceDeg = 360.0f / kWheelSlices;

  // Ve 8 mieng banh mau sac
  for (int i = 0; i < kWheelSlices; i++) {
    float a0 = gWheelAngle + i * sliceDeg;
    float a1 = a0 + sliceDeg;
    canvas.fillArc(120, 120, 114, 22, a0, a1, sliceColor(i));

    // Duong chia mieng
    float rad = a0 * DEG_TO_RAD;
    canvas.drawLine(120 + (int)(cosf(rad) * 22), 120 + (int)(sinf(rad) * 22),
                    120 + (int)(cosf(rad) * 114), 120 + (int)(sinf(rad) * 114),
                    TFT_WHITE);

    // Ten mon o giua mieng
    float mid = (a0 + sliceDeg * 0.5f) * DEG_TO_RAD;
    int tx = 120 + (int)(cosf(mid) * 74);
    int ty = 120 + (int)(sinf(mid) * 74);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(1);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gItems[i].substring(0, 7), tx, ty);
  }

  // Vien ngoai + nut SPIN o giua
  canvas.drawCircle(120, 120, 115, TFT_WHITE);
  canvas.drawCircle(120, 120, 116, canvas.color565(255, 200, 40));
  canvas.fillCircle(120, 120, 24, canvas.color565(18, 24, 38));
  canvas.drawCircle(120, 120, 24, TFT_WHITE);
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString("GO", 120, 120);

  // Kim tam giac do o dinh 12h
  canvas.fillTriangle(120, 26, 110, 4, 130, 4, TFT_RED);
  canvas.drawTriangle(120, 26, 110, 4, 130, 4, TFT_WHITE);

  // Banner ket qua khi dung quay
  if (gWinnerIdx >= 0 && now < gWinnerShowUntil) {
    canvas.fillRoundRect(34, 92, 172, 56, 14, canvas.color565(14, 18, 30));
    canvas.drawRoundRect(34, 92, 172, 56, 14, TFT_YELLOW);
    canvas.drawRoundRect(35, 93, 170, 54, 13, TFT_YELLOW);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_CYAN);
    canvas.drawString("HOM NAY AN:", 120, 108);
    canvas.setTextFont(4);
    canvas.setTextColor(TFT_YELLOW);
    canvas.drawString(gItems[gWinnerIdx], 120, 130);
  }
}

// =======================================================
// RENDER CIRCULAR PONG 60FPS
// =======================================================
static void updateAndRenderPong() {
  if (!gGameOver) {
    for (int i = 7; i > 0; i--) {
      gTrailX[i] = gTrailX[i - 1];
      gTrailY[i] = gTrailY[i - 1];
    }
    gTrailX[0] = gBallX;
    gTrailY[0] = gBallY;

    gBallX += gBallVX;
    gBallY += gBallVY;

    float dx = gBallX - 120.0f;
    float dy = gBallY - 120.0f;
    float dist = sqrtf(dx * dx + dy * dy);

    if (dist >= kArenaR - 7.0f) {
      float ballDeg = atan2f(dy, dx) * RAD_TO_DEG;
      if (ballDeg < 0) ballDeg += 360.0f;
      float diff = fmodf(ballDeg - gPaddleDeg + 540.0f, 360.0f) - 180.0f;

      if (fabsf(diff) <= kPaddleHalfDeg + 5.0f) {
        // Do trung thanh truot -> phan xa vao trong + tang toc nhe
        float nx = dx / dist, ny = dy / dist;
        float dot = gBallVX * nx + gBallVY * ny;
        gBallVX -= 2.0f * dot * nx;
        gBallVY -= 2.0f * dot * ny;
        // Them goc lech theo vi tri cham tren thanh truot
        float spin = (diff / kPaddleHalfDeg) * 0.45f;
        float spd = min(5.8f, sqrtf(gBallVX * gBallVX + gBallVY * gBallVY) * 1.045f);
        float newAng = atan2f(gBallVY, gBallVX) + spin;
        gBallVX = cosf(newAng) * spd;
        gBallVY = sinf(newAng) * spd;
        gBallX = 120.0f + nx * (kArenaR - 8.5f);
        gBallY = 120.0f + ny * (kArenaR - 8.5f);
        gScore++;
        if (gScore > gBestScore) {
          gBestScore = gScore;
          prefs.putInt("best", gBestScore);
        }
      } else if (dist > kArenaR + 6.0f) {
        gGameOver = true;
      }
    }
  }

  canvas.fillScreen(canvas.color565(6, 10, 18));
  // Vong san dau
  canvas.drawCircle(120, 120, (int)kArenaR + 3, canvas.color565(35, 55, 85));
  canvas.drawCircle(120, 120, 28, canvas.color565(18, 28, 44));

  // Diem so lon mo o giua san
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(6);
  canvas.setTextColor(canvas.color565(45, 70, 105));
  canvas.drawString(String(gScore), 120, 120);

  // Thanh truot (paddle) neon cyan
  canvas.fillArc(120, 120, (int)kArenaR + 5, (int)kArenaR - 3,
                 gPaddleDeg - kPaddleHalfDeg, gPaddleDeg + kPaddleHalfDeg,
                 TFT_CYAN);

  // Duoi bong + qua bong
  for (int i = 7; i >= 0; i--) {
    int r = max(2, 6 - i / 2);
    canvas.fillCircle((int)gTrailX[i], (int)gTrailY[i], r,
                      canvas.color565(0, 120 - i * 12, 180 - i * 18));
  }
  canvas.fillCircle((int)gBallX, (int)gBallY, 7, TFT_YELLOW);
  canvas.fillCircle((int)gBallX - 2, (int)gBallY - 2, 2, TFT_WHITE);

  if (gGameOver) {
    canvas.fillRoundRect(46, 86, 148, 68, 12, canvas.color565(20, 14, 24));
    canvas.drawRoundRect(46, 86, 148, 68, 12, TFT_RED);
    canvas.setTextFont(4);
    canvas.setTextColor(TFT_RED);
    canvas.drawString("GAME OVER", 120, 104);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString("BEST: " + String(gBestScore) + " (Cham lai)", 120, 134);
  }
}

static void handleInputs(unsigned long now) {
  static unsigned long lastBtnMs = 0;

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_DOWN) == LOW) {
      gAppMode = (gAppMode + 1) % 2;
      if (gAppMode == 1) resetPong();
      showToast(gAppMode == 0 ? "LUCKY WHEEL" : "CIRCULAR PONG");
      lastBtnMs = now;
    } else if (digitalRead(SW_UP) == LOW) {
      if (gAppMode == 0) spinWheel();
      else resetPong();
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
    float dx = (float)tx - 120.0f;
    float dy = (float)ty - 120.0f;
    float ang = atan2f(dy, dx) * RAD_TO_DEG;
    if (ang < 0) ang += 360.0f;

    if (gAppMode == 0) {
      float dist = sqrtf(dx * dx + dy * dy);
      if (dist < 32.0f && !gWheelSpinning) {
        spinWheel();
      } else {
        if (!gWheelDragging) {
          gWheelDragging = true;
          gLastTouchAng = ang;
          gWheelSpinning = false;
          gWinnerIdx = -1;
        } else {
          float delta = fmodf(ang - gLastTouchAng + 540.0f, 360.0f) - 180.0f;
          gWheelAngle = fmodf(gWheelAngle + delta + 360.0f, 360.0f);
          gWheelVel = delta * 1.4f;
          gLastTouchAng = ang;
        }
      }
    } else {
      if (gGameOver) {
        resetPong();
      } else {
        // Thanh truot bam muot theo goc ngon tay cham
        float diff = fmodf(ang - gPaddleDeg + 540.0f, 360.0f) - 180.0f;
        gPaddleDeg = fmodf(gPaddleDeg + diff * 0.45f + 360.0f, 360.0f);
      }
    }
  } else {
    if (gWheelDragging) {
      gWheelDragging = false;
      if (fabsf(gWheelVel) > 2.5f) {
        spinWheel(gWheelVel * 1.8f);
      }
    }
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

  loadWheelItems();
  gBestScore = prefs.getInt("best", 0);
  resetPong();
  setupWebServer();

  Serial.println("JXL+ ESP32-S3 Lucky Wheel & Circular Pong (proj_9_game) READY");
  showToast("LUCKY WHEEL", 1400);
}

void loop() {
  unsigned long now = millis();
  server.handleClient();
  handleInputs(now);

  if (gAppMode == 0) {
    updateAndRenderWheel(now);
  } else {
    updateAndRenderPong();
  }

  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(52, 198, 136, 24, 10, canvas.color565(16, 20, 32));
    canvas.drawRoundRect(52, 198, 136, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 210);
  }

  canvas.pushSprite(0, 0);
  unsigned long elapsed = millis() - now;
  if (elapsed < 16) delay(16 - elapsed);
}
