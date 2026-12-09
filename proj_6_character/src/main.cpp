#include <Arduino.h>
#include <LovyanGFX.hpp>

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
    lgfx::Panel_GC9A01  _panel_instance;
    lgfx::Bus_SPI       _bus_instance;
    lgfx::Light_PWM     _light_instance;
    lgfx::Touch_CST816S _touch_instance;

public:
    LGFX(void) {
        // 1. Cau hinh SPI cho man hinh GC9A01
        {
            auto cfg = _bus_instance.config();
            cfg.spi_host    = SPI2_HOST;
            cfg.spi_mode    = 0;
            cfg.freq_write  = 80000000;
            cfg.freq_read   = 20000000;
            cfg.spi_3wire   = true;
            cfg.use_lock    = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk    = LCD_SCLK;
            cfg.pin_mosi    = LCD_MOSI;
            cfg.pin_miso    = LCD_MISO;
            cfg.pin_dc      = LCD_DC;
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }

        // 2. Cau hinh Panel 240x240
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs          = LCD_CS;
            cfg.pin_rst         = LCD_RST;
            cfg.pin_busy        = -1;
            cfg.panel_width     = 240;
            cfg.panel_height    = 240;
            cfg.offset_x        = 0;
            cfg.offset_y        = 0;
            cfg.offset_rotation = 0;
            cfg.readable        = false;
            cfg.invert          = true;
            cfg.rgb_order       = false;
            cfg.dlen_16bit      = false;
            cfg.bus_shared      = false;
            _panel_instance.config(cfg);
        }

        // 3. Cau hinh den nen (GPIO 42)
        {
            auto cfg = _light_instance.config();
            cfg.pin_bl      = LCD_BL;
            cfg.invert      = false;
            cfg.freq        = 5000;
            cfg.pwm_channel = 1;
            _light_instance.config(cfg);
            _panel_instance.setLight(&_light_instance);
        }

        // 4. Cau hinh cam ung CST816S (I2C SDA=8, SCL=9)
        {
            auto cfg = _touch_instance.config();
            cfg.x_min      = 0;
            cfg.x_max      = 239;
            cfg.y_min      = 0;
            cfg.y_max      = 239;
            cfg.pin_int    = TP_INT;
            cfg.pin_rst    = TP_RST;
            cfg.bus_shared = false;
            cfg.i2c_port   = 0;
            cfg.i2c_addr   = 0x15;
            cfg.pin_sda    = TP_SDA;
            cfg.pin_scl    = TP_SCL;
            cfg.freq       = 400000;
            _touch_instance.config(cfg);
            _panel_instance.setTouch(&_touch_instance);
        }

        setPanel(&_panel_instance);
    }
};

LGFX tft;

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(SW_UP, INPUT_PULLUP);
    pinMode(SW_PW, INPUT_PULLUP);
    pinMode(SW_DOWN, INPUT_PULLUP);

    Serial.printf("PSRAM: %d / %d bytes\n", ESP.getFreePsram(), ESP.getPsramSize());

    tft.init();
    tft.setRotation(0);
    tft.setBrightness(220);

    tft.fillScreen(TFT_BLACK);
    tft.drawCircle(120, 120, 118, TFT_CYAN);
    tft.setTextDatum(middle_center);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString("JXL ESP32-S3", 120, 95);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.drawString("SCREEN OK!", 120, 125);
    tft.setTextSize(1);
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString("Cham hoac bam nut ben hong", 120, 155);
}

void loop() {
    uint16_t x, y;
    if (tft.getTouch(&x, &y)) {
        tft.fillCircle(x, y, 4, TFT_MAGENTA);
        Serial.printf("Touch: %d, %d\n", x, y);
    }

    if (digitalRead(SW_UP) == LOW) {
        tft.fillCircle(120, 40, 10, TFT_RED);
        Serial.println("SW_UP pressed");
        delay(200);
    }
    if (digitalRead(SW_PW) == LOW) {
        tft.fillCircle(120, 195, 10, TFT_BLUE);
        Serial.println("SW_PW pressed");
        delay(200);
    }
    if (digitalRead(SW_DOWN) == LOW) {
        tft.fillScreen(TFT_BLACK);
        tft.drawCircle(120, 120, 118, TFT_CYAN);
        Serial.println("SW_DOWN pressed (Clear)");
        delay(200);
    }
    delay(10);
}