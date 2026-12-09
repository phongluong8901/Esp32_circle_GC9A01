#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

// =======================================================
// WI-FI HOTSPOT DE SUA MA QR BANG DIEN THOAI (http://192.168.4.1)
// =======================================================
static const char *AP_SSID = "QR-Round-Display";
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

static constexpr int kSlotCount = 4;
struct QrSlot {
  String title;
  String content;
  uint16_t accent;
};

static QrSlot gSlots[kSlotCount];
static int gCurSlot = 0;
static bool gDirty = true;

static const uint8_t kBrightnessLevels[] = {70, 130, 185, 245};
static int gBrightnessIdx = 2; // ~72% giam loa, camera quet cuc nhay
static String gToastText = "";
static unsigned long gToastUntil = 0;

static void showToast(const String &msg, unsigned long ms = 1100) {
  gToastText = msg;
  gToastUntil = millis() + ms;
  gDirty = true;
}

static void loadSlots() {
  static const char *kDefTitles[kSlotCount] = {
      "WIFI KHACH", "CHUYEN KHOAN", "FACEBOOK / WEB", "CAI DAT QR"};
  static const char *kDefContents[kSlotCount] = {
      "WIFI:T:WPA;S:QR-Round-Display;P:12345678;;",
      "https://vietqr.net",
      "https://github.com",
      "http://192.168.4.1"};

  uint16_t accents[kSlotCount] = {
      canvas.color565(0, 215, 255),   // Cyan: Wi-Fi
      canvas.color565(0, 230, 130),   // Xanh la: Bank/VietQR
      canvas.color565(180, 110, 255), // Tim: Social/Link
      canvas.color565(255, 195, 45)   // Vang: Config/Card
  };

  prefs.begin("qrslots", false);
  for (int i = 0; i < kSlotCount; i++) {
    String tk = "t" + String(i);
    String ck = "c" + String(i);
    gSlots[i].title = prefs.getString(tk.c_str(), kDefTitles[i]);
    gSlots[i].content = prefs.getString(ck.c_str(), kDefContents[i]);
    gSlots[i].accent = accents[i];
  }
}

static void saveSlot(int idx, const String &title, const String &content) {
  if (idx < 0 || idx >= kSlotCount) return;
  gSlots[idx].title = title.length() ? title.substring(0, 16) : ("QR " + String(idx + 1));
  gSlots[idx].content = content.length() ? content.substring(0, 220) : "https://example.com";
  prefs.putString(("t" + String(idx)).c_str(), gSlots[idx].title);
  prefs.putString(("c" + String(idx)).c_str(), gSlots[idx].content);
  gCurSlot = idx;
  showToast("DA LUU QR " + String(idx + 1));
}

// =======================================================
// WEB EDITOR TREN DIEN THOAI (http://192.168.4.1)
// =======================================================
static const char kWebHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>QR Round Display</title>
<style>
body{margin:0;font-family:-apple-system,system-ui,sans-serif;background:#0f131c;color:#fff;padding:16px}
.box{max-width:420px;margin:0 auto}
h2{text-align:center;margin:0 0 6px;font-size:20px}
.sub{text-align:center;color:#8e99b3;font-size:12px;margin-bottom:14px}
.tabs{display:grid;grid-template-columns:repeat(4,1fr);gap:8px;margin-bottom:14px}
.tab{background:#1b2030;border:2px solid #2a3147;border-radius:12px;padding:10px 4px;text-align:center;font-weight:700;font-size:13px;cursor:pointer}
.tab.act{background:#173242;border-color:#00d4ff;color:#7ce8ff}
label{display:block;font-size:12px;color:#9aa7c7;margin:10px 0 4px}
input,textarea{width:100%;box-sizing:border-box;background:#1b2030;border:1px solid #323c58;border-radius:10px;color:#fff;padding:10px;font-size:14px}
textarea{height:84px;resize:vertical}
button{width:100%;margin-top:12px;padding:12px;border:none;border-radius:12px;background:#00b4d8;color:#04121b;font-weight:700;font-size:15px;cursor:pointer}
.wifi{margin-top:16px;padding:12px;background:#161b29;border-radius:12px;border:1px solid #283149}
.msg{text-align:center;color:#00e68a;font-size:13px;min-height:18px;margin-top:8px}
</style></head><body><div class="box">
<h2>QR Round Display (proj_8)</h2>
<div class="sub">Chon 1 trong 4 o QR de sua & hien thi ngay len man hinh tron</div>
<div class="tabs">
  <div class="tab" id="tab0" onclick="sel(0)">QR 1</div>
  <div class="tab" id="tab1" onclick="sel(1)">QR 2</div>
  <div class="tab" id="tab2" onclick="sel(2)">QR 3</div>
  <div class="tab" id="tab3" onclick="sel(3)">QR 4</div>
</div>
<label>Tieu de (hien o tren man hinh):</label>
<input id="title" maxlength="16" placeholder="VD: BANK / WIFI / ZALO">
<label>Noi dung ma QR (Link, VietQR string, WiFi, text...):</label>
<textarea id="content" maxlength="220" placeholder="Dan link hoac chuoi QR vao day..."></textarea>
<button onclick="save()">LUU & HIEN THI NGAY</button>
<div class="msg" id="msg"></div>

<div class="wifi">
  <div style="font-weight:700;font-size:13px;margin-bottom:6px">Tao nhanh QR ket noi Wi-Fi:</div>
  <input id="wssid" placeholder="Ten Wi-Fi (SSID)" style="margin-bottom:6px">
  <input id="wpass" placeholder="Mat khau Wi-Fi">
  <button style="background:#00e68a" onclick="makeWifi()">DIEN VAO O QR HIEN TAI</button>
</div>
</div>
<script>
let cur=0, data=[];
function sel(i){
  cur=i;
  for(let k=0;k<4;k++) document.getElementById('tab'+k).className='tab'+(k==i?' act':'');
  if(data[i]){
    document.getElementById('title').value=data[i].t;
    document.getElementById('content').value=data[i].c;
  }
  fetch('/api/select?i='+i);
}
function load(){
  fetch('/api/get').then(r=>r.json()).then(d=>{
    data=d.slots; sel(d.cur);
  });
}
function save(){
  const t=encodeURIComponent(document.getElementById('title').value);
  const c=encodeURIComponent(document.getElementById('content').value);
  fetch('/api/save?i='+cur+'&t='+t+'&c='+c).then(r=>r.json()).then(d=>{
    data=d.slots;
    document.getElementById('msg').innerText='Da luu & cap nhat QR '+(cur+1)+'!';
    setTimeout(()=>document.getElementById('msg').innerText='',2000);
  });
}
function makeWifi(){
  const s=document.getElementById('wssid').value.trim();
  const p=document.getElementById('wpass').value;
  if(!s) return;
  document.getElementById('title').value='WIFI '+s.substring(0,10);
  document.getElementById('content').value='WIFI:T:WPA;S:'+s+';P:'+p+';;';
  save();
}
load();
</script></body></html>
)rawliteral";

static String escapeJson(const String &s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c != '\r') {
      out += c;
    }
  }
  return out;
}

static String buildJson() {
  String j = "{\"cur\":" + String(gCurSlot) + ",\"slots\":[";
  for (int i = 0; i < kSlotCount; i++) {
    if (i > 0) j += ",";
    j += "{\"t\":\"" + escapeJson(gSlots[i].title) + "\",\"c\":\"" +
         escapeJson(gSlots[i].content) + "\"}";
  }
  j += "]}";
  return j;
}

static void setupWebServer() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("[WiFi AP] SSID: %s | PASS: %s | URL: http://%s\n", AP_SSID,
                AP_PASS, WiFi.softAPIP().toString().c_str());

  server.on("/", []() { server.send_P(200, "text/html", kWebHtml); });
  server.on("/api/get", []() { server.send(200, "application/json", buildJson()); });
  server.on("/api/select", []() {
    if (server.hasArg("i")) {
      int idx = server.arg("i").toInt();
      if (idx >= 0 && idx < kSlotCount) {
        gCurSlot = idx;
        gDirty = true;
      }
    }
    server.send(200, "application/json", buildJson());
  });
  server.on("/api/save", []() {
    int idx = server.hasArg("i") ? server.arg("i").toInt() : gCurSlot;
    String t = server.hasArg("t") ? server.arg("t") : "";
    String c = server.hasArg("c") ? server.arg("c") : "";
    saveSlot(idx, t, c);
    server.send(200, "application/json", buildJson());
  });
  server.begin();
}

static void drawQrScreen() {
  const QrSlot &s = gSlots[gCurSlot];
  canvas.fillScreen(canvas.color565(8, 12, 20));

  // Vien tron phat sang theo mau cua tung slot QR
  canvas.drawCircle(120, 120, 118, s.accent);
  canvas.drawCircle(120, 120, 117, s.accent);

  // Tieu de nho o dinh man hinh
  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(s.accent);
  canvas.drawString(s.title, 120, 26);

  // Nen trang tinh khiet + quiet zone rong de camera quet cuc nhanh (<0.3s)
  const int cardSize = 154;
  const int cardX = (240 - cardSize) / 2;
  const int cardY = 44;
  canvas.fillRoundRect(cardX, cardY, cardSize, cardSize, 10, TFT_WHITE);

  // Ve ma QR den tren nen trang (138x138 -> moi ben du 8px vien trang an toan)
  const int qrSize = 138;
  const int qrX = (240 - qrSize) / 2;
  const int qrY = cardY + (cardSize - qrSize) / 2;
  canvas.qrcode(s.content.c_str(), qrX, qrY, qrSize);

  // 4 cham trang thai trang o day
  for (int i = 0; i < kSlotCount; i++) {
    int dx = 96 + i * 16;
    if (i == gCurSlot) {
      canvas.fillCircle(dx, 214, 5, s.accent);
    } else {
      canvas.fillCircle(dx, 214, 3, canvas.color565(65, 75, 95));
    }
  }

  if (millis() < gToastUntil && !gToastText.isEmpty()) {
    canvas.fillRoundRect(52, 198, 136, 22, 9, canvas.color565(16, 20, 30));
    canvas.drawRoundRect(52, 198, 136, 22, 9, s.accent);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gToastText, 120, 209);
  }

  canvas.pushSprite(0, 0);
}

static void handleInputs() {
  static unsigned long lastBtnMs = 0;
  static bool touchDown = false;
  unsigned long now = millis();

  if (now - lastBtnMs > 220) {
    if (digitalRead(SW_UP) == LOW) {
      gCurSlot = (gCurSlot + 1) % kSlotCount;
      gDirty = true;
      lastBtnMs = now;
    } else if (digitalRead(SW_DOWN) == LOW) {
      gCurSlot = (gCurSlot + kSlotCount - 1) % kSlotCount;
      gDirty = true;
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
      gCurSlot = (gCurSlot + 1) % kSlotCount;
      gDirty = true;
    } else if (tx < 85) {
      gCurSlot = (gCurSlot + kSlotCount - 1) % kSlotCount;
      gDirty = true;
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

  loadSlots();
  setupWebServer();

  Serial.println("===========================================");
  Serial.println("JXL+ ESP32-S3 Smart QR Display (proj_8) OK");
  Serial.println("===========================================");
  drawQrScreen();
}

void loop() {
  server.handleClient();
  handleInputs();

  static bool wasToast = false;
  bool hasToast = (millis() < gToastUntil);
  if (wasToast && !hasToast) gDirty = true;
  wasToast = hasToast;

  if (gDirty) {
    gDirty = false;
    drawQrScreen();
  }
  delay(20);
}
