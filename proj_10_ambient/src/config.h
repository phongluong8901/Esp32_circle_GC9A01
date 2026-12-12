#pragma once
#include <Arduino.h>

// =======================================================
// WI-FI HOTSPOT, HOME WI-FI (STA) & BLE GATT CONFIG
// =======================================================
static constexpr const char *AP_SSID          = "Ambient-3D";
static constexpr const char *AP_PASS          = "12345678";
static constexpr const char *STA_SSID         = "Gosu";
static constexpr const char *STA_PASS         = "123456789";
static constexpr const char *BLE_NAME         = "Ambient-3D";
static constexpr const char *BLE_SERVICE_UUID = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
static constexpr const char *BLE_CHAR_UUID    = "beb5483e-36e1-4688-b7f5-ea07361b26a8";
static constexpr const char *BLE_WEB_URL      = "http://192.168.1.10:8080/ble_control.html";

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

// =======================================================
// DISPLAY & TIMING CONSTANTS
// =======================================================
static constexpr uint8_t kBrightnessLevels[4] = {70, 135, 200, 255};
static constexpr unsigned long kAutoIntervalMs = 20000;
