#pragma once

#include <Arduino.h>
#include <LovyanGFX.hpp>

using HubCommandFn = void (*)(const String &cmd);

// Screen 3: Touch-friendly Wi-Fi AP Web Remote + BLE UART Hub
class ConnectHub {
public:
  explicit ConnectHub(LGFX_Sprite &canvas);

  void begin(HubCommandFn onCmd);
  void update(float dt);
  void render();

  // Returns true if tap hit either the Wi-Fi or BLE toggle card
  bool handleTap(int tx, int ty, String &toastOut);

  void toggleWifi();
  void toggleBle();

  bool wifiEnabled() const { return wifiOn_; }
  bool bleEnabled() const { return bleOn_; }
  bool bleConnected() const { return bleConnected_; }

private:
  LGFX_Sprite &canvas_;
  HubCommandFn onCmd_ = nullptr;

  bool wifiOn_ = false;
  bool bleOn_ = false;
  bool bleInited_ = false;
  volatile bool bleConnected_ = false;
  float animTime_ = 0.0f;

  // Thread-safe pending command from BLE write callback
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  String pendingBleCmd_;
  bool hasPendingBleCmd_ = false;

  void startWifiAP();
  void stopWifiAP();
  void startBle();
  void stopBle();

  void drawWifiIcon(int cx, int cy, uint16_t col, bool active);
  void drawBleIcon(int cx, int cy, uint16_t col);
  void drawToggleSwitch(int rx, int cy, bool on, uint16_t activeCol);
  void drawCard(int y, const char *title, const String &sub, bool on,
                bool isWifi, uint16_t activeCol);

  friend class HubBleServerCallbacks;
  friend class HubBleRxCallbacks;
};
