#include "scenes.h"
#include "app_state.h"
#include "config.h"
#include "display.h"
#include <math.h>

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

void spawnRipple(float x, float y) {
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

void renderKoiPond(float t, unsigned long now) {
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
    if (rp.r > 64.0f) {
      rp.active = false;
      continue;
    }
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
struct Ember {
  float x, y, vx, vy;
  int life;
};
static constexpr int kEmberCount = 24;
static Ember gEmbers[kEmberCount];

void renderFireplace(float t) {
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
struct LavaBlob {
  float x, y, vx, vy, r;
  uint16_t col;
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
  }
}

void renderLavaLamp(float t) {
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

// =======================================================
// SCENE 3: MAN HINH BAT / TAT WI-FI (AP / NHA / TAT) & BLE
// =======================================================
static void drawToggleCard(int y, const char *title, const char *sub, bool on,
                           uint16_t onCol) {
  uint16_t bg = on ? canvas.color565(18, 34, 48) : canvas.color565(20, 24, 34);
  uint16_t border = on ? onCol : canvas.color565(55, 65, 85);
  canvas.fillRoundRect(30, y, 180, 56, 16, bg);
  canvas.drawRoundRect(30, y, 180, 56, 16, border);

  canvas.setTextDatum(middle_left);
  canvas.setTextFont(2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(title, 44, y + 20);

  canvas.setTextFont(1);
  canvas.setTextColor(on ? onCol : canvas.color565(135, 145, 165));
  canvas.drawString(sub, 44, y + 40);

  int sx = 152, sy = y + 15;
  canvas.fillRoundRect(sx, sy, 46, 26, 13,
                       on ? onCol : canvas.color565(60, 68, 86));
  int knobX = on ? (sx + 33) : (sx + 13);
  canvas.fillCircle(knobX, sy + 13, 10, TFT_WHITE);
}

void renderRadioCtrl() {
  canvas.fillScreen(canvas.color565(9, 13, 22));
  canvas.drawCircle(120, 120, 118, canvas.color565(35, 65, 95));

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString("KET NOI", 120, 34);

  String wifiTitle = "Wi-Fi: TAT";
  String wifiSub = "Cham: AP / Nha / Tat";
  bool wifiOn = (gWifiMode != NET_OFF);
  uint16_t wifiCol = canvas.color565(40, 215, 125);
  if (gWifiMode == NET_AP) {
    wifiTitle = "Wi-Fi: AP";
    wifiSub = "Ambient-3D (4.1)";
    wifiCol = canvas.color565(40, 215, 125);
  } else if (gWifiMode == NET_STA) {
    wifiTitle = "Wi-Fi: NHA";
    wifiSub = gStaConnected ? ("IP: " + gStaIp) : "Dang vao Gosu...";
    wifiCol = canvas.color565(255, 185, 40);
  }
  drawToggleCard(60, wifiTitle.c_str(), wifiSub.c_str(), wifiOn, wifiCol);

  const char *bleSub = !gBleEnabled
                           ? "Da tat BLE"
                           : (gBleConnected ? "Da ket noi" : "San sang (ON)");
  drawToggleCard(128, "Bluetooth", bleSub, gBleEnabled,
                 canvas.color565(45, 165, 255));

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(1);
  canvas.setTextColor(canvas.color565(135, 150, 175));
  canvas.drawString("CHAM WIFI: AP -> GOSU -> TAT", 120, 206);
  canvas.drawString("UP/DN: DOI MAN HINH", 120, 219);
}

// =======================================================
// SCENE 4: MAN HINH KET NOI WI-FI / BLE + MA QR SANG
// =======================================================
void renderQrConnect() {
  canvas.fillScreen(canvas.color565(8, 12, 20));
  canvas.drawCircle(120, 120, 118, canvas.color565(0, 185, 235));

  String title = "";
  String payload = "";
  String footer = "";
  bool hasQr = true;
  uint16_t accent = TFT_CYAN;

  if (gQrTab == 0) {
    if (gWifiMode == NET_STA) {
      title = "QR: WEB (GOSU)";
      accent = canvas.color565(255, 195, 45);
      if (gStaConnected && gStaIp.length() > 0) {
        payload = "http://" + gStaIp;
        footer = payload;
      } else {
        hasQr = false;
        footer = "Dang ket noi WiFi Gosu...";
      }
    } else if (gWifiMode == NET_AP) {
      title = "QR: WEB (AP)";
      payload = "http://192.168.4.1";
      footer = "http://192.168.4.1";
      accent = canvas.color565(40, 220, 140);
    } else {
      title = "WIFI DANG TAT";
      hasQr = false;
      footer = "Bat Wi-Fi o man hinh truoc";
      accent = canvas.color565(255, 110, 110);
    }
  } else if (gQrTab == 1) {
    if (gWifiMode == NET_STA) {
      title = "QR: WIFI NHA";
      payload = String("WIFI:T:WPA;S:") + STA_SSID + ";P:" + STA_PASS + ";;";
      footer = String(STA_SSID) + " / " + STA_PASS;
      accent = canvas.color565(255, 195, 45);
    } else {
      title = "QR: WIFI AP";
      payload = String("WIFI:T:WPA;S:") + AP_SSID + ";P:" + AP_PASS + ";;";
      footer = String(AP_SSID) + " / " + AP_PASS;
      accent = canvas.color565(40, 220, 140);
    }
  } else {
    title = "QR: BLE WEB";
    payload = BLE_WEB_URL;
    footer = "BLE: Ambient-3D (Bluefy)";
    accent = canvas.color565(65, 175, 255);
  }

  canvas.setTextDatum(middle_center);
  canvas.setTextFont(2);
  canvas.setTextColor(accent);
  canvas.drawString(title, 120, 30);

  if (hasQr) {
    canvas.fillRoundRect(56, 52, 128, 128, 10, TFT_WHITE);
    canvas.qrcode(payload.c_str(), 64, 60, 112, 4);
  } else {
    canvas.fillRoundRect(56, 52, 128, 128, 12, canvas.color565(20, 26, 38));
    canvas.drawRoundRect(56, 52, 128, 128, 12, accent);
    canvas.setTextFont(2);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(gWifiMode == NET_STA ? "DANG KET NOI" : "WIFI: OFF", 120, 106);
    canvas.setTextFont(1);
    canvas.setTextColor(accent);
    canvas.drawString(gWifiMode == NET_STA ? STA_SSID : "Vao man KET NOI", 120, 128);
  }

  canvas.setTextFont(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(footer, 120, 194);

  const char *wStr = (gWifiMode == NET_AP)
                         ? "AP"
                         : (gWifiMode == NET_STA
                                ? (gStaConnected ? "GOSU" : "WAIT")
                                : "OFF");
  String st = String("W:") + wStr + "  B:" +
              (gBleEnabled ? (gBleConnected ? "CONN" : "ON") : "OFF") +
              " | CHAM DOI QR";
  canvas.setTextColor(canvas.color565(155, 175, 200));
  canvas.drawString(st, 120, 208);

  for (int i = 0; i < 3; i++) {
    int dx = 108 + i * 12;
    canvas.fillCircle(dx, 222, (i == gQrTab) ? 3 : 2,
                      (i == gQrTab) ? accent : canvas.color565(70, 80, 100));
  }
}

void initScenes() {
  initKoi();
  initLava();
}
