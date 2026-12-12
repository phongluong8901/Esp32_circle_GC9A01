#include <Arduino.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <LovyanGFX.hpp>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>

// =======================================================
// WI-FI HOTSPOT & BLE GATT CONFIG
// =======================================================
static const char *AP_SSID = "Ambient-3D";
static const char *AP_PASS = "12345678";
static const char *BLE_NAME = "Ambient-3D";
static const char *BLE_SERVICE_UUID = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
static const char *BLE_CHAR_UUID    = "beb5483e-36e1-4688-b7f5-ea07361b26a8";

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
static BLECharacteristic *gBleChar = nullptr;
static bool gBleConnected = false;

enum AmbientScene {
  SCENE_KOI = 0,
  SCENE_FIRE,
  SCENE_LAVA,
  SCENE_COUNT
};

static const char *kSceneNames[SCENE_COUNT] = {
    "HO CA KOI", "LO SUOI", "DEN LAVA"};

static volatile int gScene = SCENE_KOI;
static const uint8_t kBrightnessLevels[] = {70, 135, 200, 255};
static volatile int gBrightnessIdx = 2;
static volatile bool gAutoCycle = false;
static unsigned long gLastAutoMs = 0;
static constexpr unsigned long kAutoIntervalMs = 20000;

static String gToastText = "";
static unsigned long gToastUntil = 0;
static volatile bool gApplyBrightness = false;

static bool gTouching = false;
static float gTouchX = 120.0f, gTouchY = 120.0f;
static unsigned long gLastTouchMs = 0;

static void showToast(const String &msg, unsigned long ms = 1200) {
  gToastText = msg;
  gToastUntil = millis() + ms;
}

static String stateJson() {
  return String("{\"scene\":") + String((int)gScene) +
         ",\"bright\":" + String((int)gBrightnessIdx) +
         ",\"auto\":" + (gAutoCycle ? "1" : "0") +
         ",\"ble\":" + (gBleConnected ? "1" : "0") + "}";
}

static void notifyBleState() {
  if (gBleChar) {
    String j = stateJson();
    gBleChar->setValue(j.c_str());
    if (gBleConnected) {
      gBleChar->notify();
    }
  }
}

static void setScene(int s) {
  gScene = (s + SCENE_COUNT) % SCENE_COUNT;
  gLastAutoMs = millis();
  showToast(kSceneNames[gScene]);
  notifyBleState();
}

static void setBrightnessIndex(int idx) {
  gBrightnessIdx = (idx + 4) % 4;
  gApplyBrightness = true;
  int pct = (kBrightnessLevels[gBrightnessIdx] * 100) / 255;
  showToast("BRIGHT " + String(pct) + "%");
  notifyBleState();
}

static void processCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd == "S0") setScene(0);
  else if (cmd == "S1") setScene(1);
  else if (cmd == "S2") setScene(2);
  else if (cmd == "NEXT") setScene(gScene + 1);
  else if (cmd == "PREV") setScene(gScene - 1);
  else if (cmd == "B0") setBrightnessIndex(0);
  else if (cmd == "B1") setBrightnessIndex(1);
  else if (cmd == "B2") setBrightnessIndex(2);
  else if (cmd == "B3") setBrightnessIndex(3);
  else if (cmd == "A1") { gAutoCycle = true; gLastAutoMs = millis(); showToast("AUTO: ON"); notifyBleState(); }
  else if (cmd == "A0") { gAutoCycle = false; showToast("AUTO: OFF"); notifyBleState(); }
}

// =======================================================
// BLE SERVER CALLBACKS (HO TRO WEB BLUETOOTH TREN PC CHROME/EDGE)
// =======================================================
class MyBleServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pServer) override {
    gBleConnected = true;
    showToast("BLE CONNECTED");
  }
  void onDisconnect(BLEServer *pServer) override {
    gBleConnected = false;
    showToast("BLE DISCONNECTED");
    pServer->getAdvertising()->start();
  }
};

class MyBleCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) override {
    String val = pChar->getValue();
    if (val.length() > 0) {
      Serial.printf("[BLE RX] %s\n", val.c_str());
      processCommand(val);
    }
  }
};

static void setupBle() {
  BLEDevice::init(BLE_NAME);
  BLEServer *pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyBleServerCallbacks());

  BLEService *pService = pServer->createService(BLE_SERVICE_UUID);
  gBleChar = pService->createCharacteristic(
      BLE_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
          BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_NOTIFY);
  gBleChar->addDescriptor(new BLE2902());
  gBleChar->setCallbacks(new MyBleCharCallbacks());
  gBleChar->setValue(stateJson().c_str());

  pService->start();
  BLEAdvertising *pAdv = BLEDevice::getAdvertising();
  pAdv->addServiceUUID(BLE_SERVICE_UUID);
  pAdv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("[BLE] Advertising as '%s'\n", BLE_NAME);
}

// =======================================================
// WI-FI WEB UI (http://192.168.4.1)
// =======================================================
static const char kWebHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Ambient 3D Control</title>
<style>
body{margin:0;font-family:-apple-system,system-ui,sans-serif;background:#0d111a;color:#fff;padding:18px}
.box{max-width:420px;margin:0 auto}
h2{text-align:center;margin:0 0 6px}
.sub{text-align:center;color:#8e99b3;font-size:12px;margin-bottom:16px}
.grid{display:grid;grid-template-columns:1fr;gap:10px}
.row{display:grid;grid-template-columns:repeat(4,1fr);gap:8px;margin-top:10px}
.card{background:#181e2e;border:2px solid #273049;border-radius:14px;padding:16px;cursor:pointer;text-align:center;font-weight:700;transition:.18s}
.card.act{background:#153142;border-color:#00d4ff;color:#7ce8ff;box-shadow:0 0 16px rgba(0,212,255,.25)}
.sec{font-size:12px;color:#7aa2f7;margin:16px 0 6px;font-weight:700}
</style></head><body><div class="box">
<h2>Ambient 3D Desk Toy</h2>
<div class="sub">Chon canh & do sang qua Wi-Fi (hoac ble_control.html qua BLE)</div>
<div class="sec">CHON CANH</div>
<div class="grid">
  <div class="card" id="s0" onclick="cmd('S0')">Ho ca Koi tuong tac</div>
  <div class="card" id="s1" onclick="cmd('S1')">Lo suoi am ap</div>
  <div class="card" id="s2" onclick="cmd('S2')">Den Lava thu gian</div>
</div>
<div class="sec">DO SANG</div>
<div class="row">
  <div class="card" id="b0" onclick="cmd('B0')">25%</div>
  <div class="card" id="b1" onclick="cmd('B1')">50%</div>
  <div class="card" id="b2" onclick="cmd('B2')">75%</div>
  <div class="card" id="b3" onclick="cmd('B3')">100%</div>
</div>
<div class="sec">TU DONG DOI CANH (20s)</div>
<div class="card" id="auto" onclick="toggleAuto()">AUTO: OFF</div>
</div><script>
let st={scene:0,bright:2,auto:0};
function render(d){
  st=d;
  for(let i=0;i<3;i++) document.getElementById('s'+i).className='card'+(d.scene==i?' act':'');
  for(let i=0;i<4;i++) document.getElementById('b'+i).className='card'+(d.bright==i?' act':'');
  const a=document.getElementById('auto');
  a.className='card'+(d.auto?' act':'');
  a.innerText=d.auto?'AUTO: ON (20s)':'AUTO: OFF';
}
function sync(){fetch('/api/state').then(r=>r.json()).then(render).catch(()=>{});}
function cmd(c){fetch('/api/cmd?c='+c).then(r=>r.json()).then(render);}
function toggleAuto(){cmd(st.auto?'A0':'A1');}
sync(); setInterval(sync, 1500);
</script></body></html>
)rawliteral";

static void setupWebServer() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("[WiFi AP] SSID: %s | PASS: %s | URL: http://%s\n", AP_SSID,
                AP_PASS, WiFi.softAPIP().toString().c_str());
  server.on("/", []() { server.send_P(200, "text/html", kWebHtml); });
  server.on("/api/state", []() { server.send(200, "application/json", stateJson()); });
  server.on("/api/cmd", []() {
    if (server.hasArg("c")) processCommand(server.arg("c"));
    server.send(200, "application/json", stateJson());
  });
  server.begin();
}

// =======================================================
// SCENE 0: HO CA KOI TUONG TAC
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
      canvas.color565(255, 95, 25),   canvas.color565(255, 240, 225),
      canvas.color565(255, 195, 25),  canvas.color565(245, 55, 45),
      canvas.color565(255, 135, 35)};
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
      rp.x = x; rp.y = y; rp.r = 4.0f; rp.active = true;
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

  canvas.fillCircle(72, 165, 14, canvas.color565(8, 34, 50));
  canvas.fillCircle(172, 150, 11, canvas.color565(8, 34, 50));
  canvas.fillCircle(128, 70, 16, canvas.color565(8, 34, 50));

  bool attract = (now - gLastTouchMs < 3500);

  for (auto &f : gFish) {
    f.phase += 0.20f * f.speed;
    float desiredAng = f.ang;
    if (attract) {
      float dx = gTouchX - f.x, dy = gTouchY - f.y;
      desiredAng = (dx * dx + dy * dy > 400.0f) ? atan2f(dy, dx) : (f.ang + 0.04f);
    } else {
      float dx = f.x - 120.0f, dy = f.y - 120.0f;
      desiredAng = (dx * dx + dy * dy > 86.0f * 86.0f)
                       ? atan2f(-dy, -dx)
                       : (f.ang + sinf(t * 0.9f + f.phase * 0.1f) * 0.03f);
    }

    float diff = fmodf(desiredAng - f.ang + 3.0f * PI, 2.0f * PI) - PI;
    f.ang += constrain(diff, -0.07f, 0.07f);
    float spd = attract ? f.speed * 1.45f : f.speed;
    f.x += cosf(f.ang) * spd;
    f.y += sinf(f.ang) * spd;

    float backX = -cosf(f.ang), backY = -sinf(f.ang);
    float perpX = -backY, perpY = backX;
    for (int s = 0; s < 6; s++) {
      float sway = sinf(f.phase - s * 0.65f) * (1.2f + s * 1.15f);
      float sx = f.x + backX * (s * 5.2f * f.size) + perpX * sway;
      float sy = f.y + backY * (s * 5.2f * f.size) + perpY * sway;
      int sr = max(2, (int)((6.5f - s * 0.85f) * f.size));
      canvas.fillCircle((int)sx + 4, (int)sy + 6, sr, canvas.color565(2, 14, 24));
    }

    float finSwing = sinf(f.phase) * 3.0f;
    canvas.fillCircle((int)(f.x + backX * 4 + perpX * (8 * f.size + finSwing)),
                      (int)(f.y + backY * 4 + perpY * (8 * f.size + finSwing)),
                      max(2, (int)(3.5f * f.size)), f.spotCol);
    canvas.fillCircle((int)(f.x + backX * 4 - perpX * (8 * f.size - finSwing)),
                      (int)(f.y + backY * 4 - perpY * (8 * f.size - finSwing)),
                      max(2, (int)(3.5f * f.size)), f.spotCol);

    for (int s = 0; s < 6; s++) {
      float sway = sinf(f.phase - s * 0.65f) * (1.2f + s * 1.15f);
      float sx = f.x + backX * (s * 5.2f * f.size) + perpX * sway;
      float sy = f.y + backY * (s * 5.2f * f.size) + perpY * sway;
      int sr = max(2, (int)((6.5f - s * 0.85f) * f.size));
      uint16_t col = (s == 2 || s == 5) ? f.spotCol : f.bodyCol;
      canvas.fillCircle((int)sx, (int)sy, sr, col);
    }
  }

  for (auto &rp : gRipples) {
    if (!rp.active) continue;
    rp.r += 1.6f;
    if (rp.r > 64.0f) { rp.active = false; continue; }
    float fade = 1.0f - (rp.r / 64.0f);
    canvas.drawCircle((int)rp.x, (int)rp.y, (int)rp.r,
                      canvas.color565((uint8_t)(40 * fade), (uint8_t)(210 * fade),
                                      (uint8_t)(245 * fade)));
  }

  int lBob = (int)(sinf(t * 1.3f) * 2.0f);
  drawLilyPad(48, 72 + lBob, 22, 30.0f + sinf(t) * 6.0f, true);
  drawLilyPad(188, 178 - lBob, 25, 210.0f + cosf(t) * 5.0f, false);
  drawLilyPad(196, 76 + lBob, 15, 130.0f, false);
}

// =======================================================
// SCENE 1: LO SUOI AM AP
// =======================================================
struct Ember { float x, y, vx, vy; int life; };
static constexpr int kEmberCount = 24;
static Ember gEmbers[kEmberCount];

static void renderFireplace(float t) {
  canvas.fillScreen(canvas.color565(12, 4, 2));
  float boost = gTouching ? 1.35f : 1.0f;

  canvas.fillCircle(120, 150, 96, canvas.color565(42, 12, 4));
  canvas.drawCircle(120, 120, 118, canvas.color565(130, 40, 10));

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

  canvas.fillRoundRect(58, 178, 124, 18, 8, canvas.color565(65, 26, 12));
  canvas.fillRoundRect(74, 184, 92, 10, 5, canvas.color565(255, 100, 20));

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
// SCENE 2: DEN LAVA
// =======================================================
struct LavaBlob { float x, y, vx, vy, r; uint16_t col; };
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
  }
}

static void renderLavaLamp(float t) {
  canvas.fillScreen(canvas.color565(12, 4, 24));
  canvas.drawCircle(120, 120, 118, canvas.color565(130, 45, 195));

  for (auto &b : gBlobs) {
    b.x += b.vx + sinf(t * 0.8f + b.r) * 0.25f;
    b.y += b.vy + cosf(t * 0.7f + b.x * 0.02f) * 0.35f;

    if (gTouching) {
      float dx = gTouchX - b.x, dy = gTouchY - b.y;
      float d2 = dx * dx + dy * dy + 100.0f;
      b.vx = constrain(b.vx + (dx / d2) * 8.0f, -2.5f, 2.5f);
      b.vy = constrain(b.vy + (dy / d2) * 8.0f, -2.5f, 2.5f);
    }

    float dx = b.x - 120.0f, dy = b.y - 120.0f;
    float dist = sqrtf(dx * dx + dy * dy);
    if (dist > 112.0f - b.r) {
      float nx = dx / max(1.0f, dist), ny = dy / max(1.0f, dist);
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
  setupWebServer();
  setupBle();

  gLastAutoMs = millis();
  Serial.println("JXL+ ESP32-S3 Ambient Desk Toy (WiFi + BLE) READY");
  showToast("HO CA KOI", 1400);
}

void loop() {
  unsigned long now = millis();
  server.handleClient();
  handleInputs(now);

  if (gApplyBrightness) {
    gApplyBrightness = false;
    tft.setBrightness(kBrightnessLevels[gBrightnessIdx]);
  }

  if (gAutoCycle && (now - gLastAutoMs >= kAutoIntervalMs)) {
    setScene(gScene + 1);
  }

  float t = now * 0.001f;
  switch (gScene) {
  case SCENE_KOI:  renderKoiPond(t, now); break;
  case SCENE_FIRE: renderFireplace(t); break;
  default:         renderLavaLamp(t); break;
  }

  // Cham nho o mep duoi bao trang thai BLE (xanh duong = dang ket noi BLE)
  if (gBleConnected) {
    canvas.fillCircle(120, 226, 3, canvas.color565(60, 170, 255));
  }

  if (now < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(52, 18, 136, 24, 10, canvas.color565(14, 20, 30));
    canvas.drawRoundRect(52, 18, 136, 24, 10, TFT_CYAN);
    canvas.setTextDatum(middle_center);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 30);
  }

  canvas.pushSprite(0, 0);
  unsigned long elapsed = millis() - now;
  if (elapsed < 18) delay(18 - elapsed);
}
