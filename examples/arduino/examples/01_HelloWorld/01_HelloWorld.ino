
#include <Arduino.h>
#include "Arduino_GFX_Library.h"
#include "pin_config.h"
#include <Wire.h>
#include "HWCDC.h"

HWCDC USBSerial;

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1,
  LCD_SDIO2, LCD_SDIO3
);

Arduino_GFX *gfx = new Arduino_CO5300(
  bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT,
  22, 0, 0, 0
);

void setup() {
  USBSerial.begin(115200);

#ifdef GFX_EXTRA_PRE_INIT
  GFX_EXTRA_PRE_INIT();
#endif

  if (!gfx->begin()) {
    USBSerial.println("Display initialization failed!");
    while (true) delay(1000);
  }

  gfx->fillScreen(BLACK);

  gfx->setTextSize(4);
  gfx->setTextColor(CYAN);
  gfx->setCursor(gfx->width() / 2 - 60,
                 gfx->height() / 2 - 16);
  gfx->println("Pro13");

  USBSerial.println("Welcome to Pro13!");
}

void loop() {
  delay(100);
}
