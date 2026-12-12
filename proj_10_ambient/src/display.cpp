#include "display.h"
#include "config.h"

LGFX tft;
LGFX_Sprite canvas(&tft);

LGFX::LGFX(void) {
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

void initDisplay(uint8_t initialBrightness) {
  tft.init();
  tft.setRotation(0);
  tft.setBrightness(initialBrightness);

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  canvas.createSprite(240, 240);
}
