#include "net_control.h"
#include "config.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <WebServer.h>
#include <WiFi.h>

static WebServer server(80);
static BLEServer *gBleServer = nullptr;
static BLECharacteristic *gBleChar = nullptr;

// =======================================================
// WI-FI WEB UI (http://192.168.4.1 hoac IP LAN Gosu)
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

// =======================================================
// BLE SERVER CALLBACKS (PC + MOBILE)
// =======================================================
class MyBleServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pServer) override {
    gBleConnected = true;
    gQrDirty = true;
    showToast("BLE CONNECTED");
  }
  void onDisconnect(BLEServer *pServer) override {
    gBleConnected = false;
    gQrDirty = true;
    showToast("BLE DISCONNECTED");
    if (gBleEnabled) {
      pServer->getAdvertising()->start();
    }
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

void notifyBleState() {
  if (gBleChar && gBleEnabled) {
    String j = stateJson();
    gBleChar->setValue(j.c_str());
    if (gBleConnected) {
      gBleChar->notify();
    }
  }
}

void setWifiMode(WifiModeType mode) {
  if (gWifiMode == mode) return;
  gWifiMode = mode;
  gStaConnected = false;
  gStaIp = "";
  server.stop();

  if (mode == NET_AP) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    server.begin();
    Serial.printf("[WiFi AP] ON -> http://%s\n", WiFi.softAPIP().toString().c_str());
    showToast("WIFI: AP (192.168.4.1)");
  } else if (mode == NET_STA) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.begin(STA_SSID, STA_PASS);
    Serial.printf("[WiFi STA] Connecting to '%s'...\n", STA_SSID);
    showToast("DANG VAO: Gosu");
  } else {
    WiFi.disconnect(true);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.println("[WiFi] OFF");
    showToast("WIFI: OFF");
  }
  gQrDirty = true;
  notifyBleState();
}

void setBleEnabled(bool en) {
  if (gBleEnabled == en) return;
  gBleEnabled = en;
  if (en) {
    BLEDevice::startAdvertising();
    Serial.println("[BLE] ON (Advertising)");
    showToast("BLE: ON");
  } else {
    if (gBleServer && gBleConnected) {
      gBleServer->disconnect(gBleServer->getConnId());
    }
    BLEDevice::stopAdvertising();
    gBleConnected = false;
    Serial.println("[BLE] OFF");
    showToast("BLE: OFF");
  }
  gQrDirty = true;
}

void setupWebServer() {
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

void setupBle() {
  BLEDevice::init(BLE_NAME);
  gBleServer = BLEDevice::createServer();
  gBleServer->setCallbacks(new MyBleServerCallbacks());

  BLEService *pService = gBleServer->createService(BLE_SERVICE_UUID);
  gBleChar = pService->createCharacteristic(
      BLE_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
          BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_NOTIFY);
  gBleChar->setCallbacks(new MyBleCharCallbacks());
  gBleChar->setValue(stateJson().c_str());

  pService->start();
  BLEAdvertising *pAdv = BLEDevice::getAdvertising();
  pAdv->addServiceUUID(BLE_SERVICE_UUID);
  pAdv->setScanResponse(true);
  pAdv->setMinPreferred(0x06);
  pAdv->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  Serial.printf("[BLE] Advertising as '%s' (PC + Mobile ready)\n", BLE_NAME);
}

void handleNetworkLoop() {
  if (gWifiMode == NET_STA) {
    bool connectedNow = (WiFi.status() == WL_CONNECTED);
    if (connectedNow && !gStaConnected) {
      gStaConnected = true;
      gStaIp = WiFi.localIP().toString();
      server.begin();
      gQrDirty = true;
      Serial.printf("[WiFi STA] Connected '%s' -> http://%s\n", STA_SSID,
                    gStaIp.c_str());
      showToast("IP: " + gStaIp, 2000);
      notifyBleState();
    } else if (!connectedNow && gStaConnected) {
      gStaConnected = false;
      gStaIp = "";
      server.stop();
      gQrDirty = true;
      showToast("MAT WIFI GOSU");
    }
  }

  if (gWifiMode == NET_AP || (gWifiMode == NET_STA && gStaConnected)) {
    server.handleClient();
  }
}
