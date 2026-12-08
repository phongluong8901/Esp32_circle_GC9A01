#include "connect_hub.h"
#include "eye_types.h"
#include "naruto_eye.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>

namespace {
constexpr const char *kWifiSsid = "RobotEyes-S3";
constexpr const char *kBleName = "RobotEyes-BLE";

// Standard Nordic UART Service (works with Serial Bluetooth Terminal / nRF Connect)
constexpr const char *kNusServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char *kNusRxUuid = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char *kNusTxUuid = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

WebServer gWebServer(80);
BLEServer *gBleServer = nullptr;
BLECharacteristic *gBleTxChar = nullptr;
ConnectHub *gHubInst = nullptr;

String buildWebPage() {
  String h;
  h.reserve(3200);
  h += F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'>"
         "<title>RobotEyes-S3</title><style>"
         "body{background:#0b0e14;color:#e8f4ff;font-family:sans-serif;margin:0;padding:14px;text-align:center}"
         "h2{margin:6px 0 12px;color:#69e4ff}h3{margin:14px 0 8px;color:#9ab0c8;font-size:14px}"
         ".row{display:flex;flex-wrap:wrap;gap:8px;justify-content:center;margin-bottom:8px}"
         "button{background:#172133;color:#e8f4ff;border:1px solid #2b4263;border-radius:10px;"
         "padding:9px 12px;font-size:13px;cursor:pointer;min-width:86px}"
         "button:active{background:#00b4d8;color:#000}"
         ".accent{border-color:#00d4ff;color:#7ceeff}"
         ".red{border-color:#ff4d5a;color:#ff8a93}"
         "</style></head><body><h2>RobotEyes-S3 Remote</h2>"
         "<div class='row'>"
         "<button class='accent' onclick=\"c('s1')\">Man 1: 2D</button>"
         "<button class='red' onclick=\"c('s2')\">Man 2: Naruto</button>"
         "<button onclick=\"c('s3')\">Man 3: Hub</button>"
         "</div><div class='row'>"
         "<button onclick=\"c('auto')\">Auto ON/OFF</button>"
         "<button onclick=\"c('style')\">Eilik/Vector</button>"
         "<button onclick=\"c('color')\">Doi mau</button>"
         "<button onclick=\"c('bright-')\">Sang -</button>"
         "<button onclick=\"c('bright+')\">Sang +</button>"
         "</div><h3>Man 1 - 28 Bieu cam 2D</h3><div class='row'>");

  for (int i = 0; i < (int)EyeMood::COUNT; ++i) {
    h += "<button onclick=\"c('m1:" + String(i) + "')\">" +
         String(moodName((EyeMood)i)) + "</button>";
  }

  h += F("</div><h3>Man 2 - 15 Mat Naruto</h3><div class='row'>");
  for (int i = 0; i < (int)NarutoEyeType::COUNT; ++i) {
    h += "<button class='red' onclick=\"c('m2:" + String(i) + "')\">" +
         String(narutoEyeName((NarutoEyeType)i)) + "</button>";
  }

  h += F("</div><script>function c(v){fetch('/cmd?v='+encodeURIComponent(v));}</script>"
         "</body></html>");
  return h;
}
} // namespace

class HubBleServerCallbacks : public BLEServerCallbacks {
public:
  explicit HubBleServerCallbacks(ConnectHub *hub) : hub_(hub) {}
  void onConnect(BLEServer *) override { hub_->bleConnected_ = true; }
  void onDisconnect(BLEServer *srv) override {
    hub_->bleConnected_ = false;
    if (hub_->bleOn_) {
      srv->getAdvertising()->start();
    }
  }

private:
  ConnectHub *hub_;
};

class HubBleRxCallbacks : public BLECharacteristicCallbacks {
public:
  explicit HubBleRxCallbacks(ConnectHub *hub) : hub_(hub) {}
  void onWrite(BLECharacteristic *ch) override {
    String rx = ch->getValue().c_str();
    rx.trim();
    if (rx.length() > 0) {
      portENTER_CRITICAL(&hub_->mux_);
      hub_->pendingBleCmd_ = rx;
      hub_->hasPendingBleCmd_ = true;
      portEXIT_CRITICAL(&hub_->mux_);
    }
  }

private:
  ConnectHub *hub_;
};

ConnectHub::ConnectHub(LGFX_Sprite &canvas) : canvas_(canvas) {}

void ConnectHub::begin(HubCommandFn onCmd) {
  onCmd_ = onCmd;
  gHubInst = this;
  wifiOn_ = false;
  bleOn_ = false;
  bleInited_ = false;
  bleConnected_ = false;
}

void ConnectHub::startWifiAP() {
  if (wifiOn_) return;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(kWifiSsid);
  gWebServer.on("/", HTTP_GET, []() {
    gWebServer.send(200, "text/html", buildWebPage());
  });
  gWebServer.on("/cmd", HTTP_GET, []() {
    if (gWebServer.hasArg("v") && gHubInst && gHubInst->onCmd_) {
      String cmd = gWebServer.arg("v");
      cmd.trim();
      gHubInst->onCmd_(cmd);
    }
    gWebServer.send(200, "text/plain", "OK");
  });
  gWebServer.begin();
  wifiOn_ = true;
  Serial.printf("[WiFi] AP '%s' started at http://%s\n", kWifiSsid,
                WiFi.softAPIP().toString().c_str());
}

void ConnectHub::stopWifiAP() {
  if (!wifiOn_) return;
  gWebServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiOn_ = false;
  Serial.println("[WiFi] AP stopped");
}

void ConnectHub::startBle() {
  if (bleOn_) return;
  if (!bleInited_) {
    BLEDevice::init(kBleName);
    gBleServer = BLEDevice::createServer();
    gBleServer->setCallbacks(new HubBleServerCallbacks(this));

    BLEService *svc = gBleServer->createService(kNusServiceUuid);
    gBleTxChar = svc->createCharacteristic(kNusTxUuid,
                                           BLECharacteristic::PROPERTY_NOTIFY);

    BLECharacteristic *rxChar = svc->createCharacteristic(
        kNusRxUuid, BLECharacteristic::PROPERTY_WRITE |
                        BLECharacteristic::PROPERTY_WRITE_NR);
    rxChar->setCallbacks(new HubBleRxCallbacks(this));

    svc->start();
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    adv->addServiceUUID(kNusServiceUuid);
    adv->setScanResponse(true);
    bleInited_ = true;
  }
  BLEDevice::startAdvertising();
  bleOn_ = true;
  Serial.printf("[BLE] Advertising as '%s' (Nordic UART)\n", kBleName);
}

void ConnectHub::stopBle() {
  if (!bleOn_) return;
  if (bleInited_) {
    BLEDevice::getAdvertising()->stop();
  }
  bleOn_ = false;
  bleConnected_ = false;
  Serial.println("[BLE] Advertising stopped");
}

void ConnectHub::toggleWifi() {
  if (wifiOn_) {
    stopWifiAP();
  } else {
    startWifiAP();
  }
}

void ConnectHub::toggleBle() {
  if (bleOn_) {
    stopBle();
  } else {
    startBle();
  }
}

bool ConnectHub::handleTap(int tx, int ty, String &toastOut) {
  // Wi-Fi card hit box: x in [24..216], y in [48..122]
  if (tx >= 24 && tx <= 216 && ty >= 48 && ty <= 122) {
    toggleWifi();
    toastOut = wifiOn_ ? "WiFi AP: ON" : "WiFi AP: OFF";
    return true;
  }
  // BLE card hit box: x in [24..216], y in [126..200]
  if (tx >= 24 && tx <= 216 && ty >= 126 && ty <= 200) {
    toggleBle();
    toastOut = bleOn_ ? "BLE: ON" : "BLE: OFF";
    return true;
  }
  return false;
}

void ConnectHub::update(float dt) {
  animTime_ += dt;
  if (wifiOn_) {
    gWebServer.handleClient();
  }
  if (hasPendingBleCmd_) {
    String cmd;
    portENTER_CRITICAL(&mux_);
    cmd = pendingBleCmd_;
    hasPendingBleCmd_ = false;
    portEXIT_CRITICAL(&mux_);
    if (onCmd_ && cmd.length() > 0) {
      Serial.printf("[BLE] Cmd: %s\n", cmd.c_str());
      onCmd_(cmd);
      if (bleConnected_ && gBleTxChar) {
        String ack = "OK:" + cmd + "\n";
        gBleTxChar->setValue(ack.c_str());
        gBleTxChar->notify();
      }
    }
  }
}

void ConnectHub::drawWifiIcon(int cx, int cy, uint16_t col, bool active) {
  canvas_.fillSmoothCircle(cx, cy + 8, 2, col);
  int phase = active ? (((int)(animTime_ * 3.0f)) % 3) : 2;
  uint16_t dim = canvas_.color565(45, 58, 72);
  canvas_.drawArc(cx, cy + 8, 8, 6, 225.0f, 315.0f,
                  (active && phase < 0) ? dim : col);
  canvas_.drawArc(cx, cy + 8, 14, 12, 225.0f, 315.0f,
                  (!active || phase >= 1) ? col : dim);
  canvas_.drawArc(cx, cy + 8, 20, 18, 225.0f, 315.0f,
                  (!active || phase >= 2) ? col : dim);
}

void ConnectHub::drawBleIcon(int cx, int cy, uint16_t col) {
  canvas_.drawWideLine(cx, cy - 11, cx, cy + 11, 1.3f, col);
  canvas_.drawWideLine(cx, cy - 11, cx + 7, cy - 5, 1.3f, col);
  canvas_.drawWideLine(cx + 7, cy - 5, cx - 6, cy + 6, 1.3f, col);
  canvas_.drawWideLine(cx - 6, cy - 6, cx + 7, cy + 5, 1.3f, col);
  canvas_.drawWideLine(cx + 7, cy + 5, cx, cy + 11, 1.3f, col);
}

void ConnectHub::drawToggleSwitch(int rx, int cy, bool on, uint16_t activeCol) {
  const int w = 38;
  const int h = 22;
  int x0 = rx - w;
  int y0 = cy - h / 2;
  uint16_t bg = on ? activeCol : canvas_.color565(38, 44, 56);
  canvas_.fillRoundRect(x0, y0, w, h, 11, bg);
  int knobX = on ? (rx - 11) : (x0 + 11);
  canvas_.fillSmoothCircle(knobX, cy, 8, TFT_WHITE);
}

void ConnectHub::drawCard(int y, const char *title, const String &sub, bool on,
                          bool isWifi, uint16_t activeCol) {
  const int x = 28;
  const int w = 184;
  const int h = 66;
  uint16_t bg = on ? canvas_.color565(14, 28, 40)
                   : canvas_.color565(14, 17, 24);
  uint16_t border = on ? activeCol : canvas_.color565(42, 50, 66);
  canvas_.fillRoundRect(x, y, w, h, 18, bg);
  canvas_.drawRoundRect(x, y, w, h, 18, border);

  uint16_t iconCol = on ? activeCol : canvas_.color565(95, 108, 128);
  if (isWifi) {
    drawWifiIcon(x + 24, y + h / 2 + 2, iconCol, on);
  } else {
    drawBleIcon(x + 24, y + h / 2, iconCol);
  }

  canvas_.setTextDatum(middle_left);
  canvas_.setTextFont(2);
  canvas_.setTextSize(1);
  canvas_.setTextColor(TFT_WHITE);
  canvas_.drawString(title, x + 46, y + 22);

  canvas_.setTextFont(1);
  canvas_.setTextColor(on ? activeCol : canvas_.color565(120, 130, 148));
  canvas_.drawString(sub, x + 46, y + 44);

  drawToggleSwitch(x + w - 12, y + h / 2, on, activeCol);
}

void ConnectHub::render() {
  canvas_.fillScreen(canvas_.color565(4, 6, 10));

  // Subtle round outer rim glow
  canvas_.drawCircle(120, 120, 118, canvas_.color565(22, 34, 52));

  // Header
  canvas_.setTextDatum(middle_center);
  canvas_.setTextFont(2);
  canvas_.setTextSize(1);
  canvas_.setTextColor(canvas_.color565(120, 225, 255));
  canvas_.drawString("KET NOI", 120, 30);

  // Wi-Fi AP card
  String wifiSub = "OFF (Cham de bat)";
  if (wifiOn_) {
    int n = WiFi.softAPgetStationNum();
    wifiSub = WiFi.softAPIP().toString() + " (" + String(n) + ")";
  }
  drawCard(52, "Wi-Fi Web", wifiSub, wifiOn_, true,
           canvas_.color565(0, 218, 255));

  // BLE UART card
  String bleSub = "OFF (Cham de bat)";
  if (bleOn_) {
    bleSub = bleConnected_ ? "DA KET NOI!" : String(kBleName);
  }
  drawCard(128, "BLE UART", bleSub, bleOn_, false,
           canvas_.color565(75, 155, 255));

  // Bottom hint
  canvas_.setTextDatum(middle_center);
  canvas_.setTextFont(1);
  canvas_.setTextColor(canvas_.color565(105, 118, 138));
  canvas_.drawString("AP: RobotEyes-S3", 120, 208);
}
