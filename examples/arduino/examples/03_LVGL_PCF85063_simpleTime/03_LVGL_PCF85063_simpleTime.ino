
#include <Wire.h>
#include <Arduino.h>
#include "pin_config.h"
#include <lvgl.h>

#include "Arduino_GFX_Library.h"
#include "Arduino_DriveBus_Library.h"
#include "lv_conf.h"
#include <demos/lv_demos.h>
#include "SensorPCF85063.hpp"
#include "HWCDC.h"

HWCDC USBSerial;

// BOOT button
#define BOOT_BUTTON_PIN 0

int buttonLastReading = HIGH;
int buttonStableState = HIGH;
uint32_t buttonLastChange = 0;
bool launcherVisible = false;

uint32_t screenWidth;
uint32_t screenHeight;
uint32_t bufSize;

lv_display_t *disp;
lv_color_t *disp_draw_buf;
lv_obj_t *label;

lv_obj_t *clockScreen;
lv_obj_t *menuScreen;
lv_obj_t *appScreen = NULL;

SensorPCF85063 rtc;
uint32_t lastMillis;

#define DIRECT_RENDER_MODE

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1,
  LCD_SDIO2, LCD_SDIO3
);

Arduino_GFX *gfx = new Arduino_CO5300(
  bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT,
  22, 0, 0, 0
);

std::shared_ptr<Arduino_IIC_DriveBus> IIC_Bus =
  std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);

void Arduino_IIC_Touch_Interrupt(void);

std::unique_ptr<Arduino_IIC> FT3168(
  new Arduino_FT3x68(
    IIC_Bus,
    FT3168_DEVICE_ADDRESS,
    DRIVEBUS_DEFAULT_VALUE,
    TP_INT,
    Arduino_IIC_Touch_Interrupt
  )
);

void Arduino_IIC_Touch_Interrupt(void) {
  FT3168->IIC_Interrupt_Flag = true;
}

#if LV_USE_LOG != 0
void my_print(lv_log_level_t level, const char *buf) {
  LV_UNUSED(level);
  USBSerial.println(buf);
  USBSerial.flush();
}
#endif

uint32_t millis_cb(void) {
  return millis();
}

void my_disp_flush(
  lv_display_t *disp,
  const lv_area_t *area,
  uint8_t *px_map
) {
#ifndef DIRECT_RENDER_MODE
  uint32_t w = lv_area_get_width(area);
  uint32_t h = lv_area_get_height(area);

  gfx->draw16bitRGBBitmap(
    area->x1, area->y1, (uint16_t *)px_map, w, h
  );
#endif

  lv_disp_flush_ready(disp);
}

void my_touchpad_read(
  lv_indev_t *indev,
  lv_indev_data_t *data
) {
  int32_t touchX = FT3168->IIC_Read_Device_Value(
    FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X
  );

  int32_t touchY = FT3168->IIC_Read_Device_Value(
    FT3168->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y
  );

  if (FT3168->IIC_Interrupt_Flag == true) {
    FT3168->IIC_Interrupt_Flag = false;
    data->state = LV_INDEV_STATE_PR;
    data->point.x = touchX;
    data->point.y = touchY;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

void rounder_event_cb(lv_event_t *e) {
  lv_area_t *area = (lv_area_t *)lv_event_get_param(e);

  uint16_t x1 = area->x1;
  uint16_t x2 = area->x2;
  uint16_t y1 = area->y1;
  uint16_t y2 = area->y2;

  area->x1 = (x1 >> 1) << 1;
  area->y1 = (y1 >> 1) << 1;
  area->x2 = ((x2 >> 1) << 1) + 1;
  area->y2 = ((y2 >> 1) << 1) + 1;
}

// Return to the app menu
void backToMenu(lv_event_t *e) {
  if (menuScreen != NULL) {
    lv_scr_load(menuScreen);
  }

  if (appScreen != NULL) {
    lv_obj_del(appScreen);
    appScreen = NULL;
  }
}

// Temporary app screen
void openApp(lv_event_t *e) {
  const char *appName =
    (const char *)lv_event_get_user_data(e);

  appScreen = lv_obj_create(NULL);

  lv_obj_set_style_bg_color(
    appScreen, lv_color_hex(0x050816), LV_PART_MAIN
  );

  lv_obj_t *title = lv_label_create(appScreen);
  lv_label_set_text(title, appName);
  lv_obj_set_style_text_color(
    title, lv_color_hex(0x00E5FF), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    title, &lv_font_montserrat_28, LV_PART_MAIN
  );
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -40);

  lv_obj_t *message = lv_label_create(appScreen);
  lv_label_set_text(message, "Coming soon");
  lv_obj_set_style_text_color(
    message, lv_color_hex(0xFFFFFF), LV_PART_MAIN
  );
  lv_obj_align(message, LV_ALIGN_CENTER, 0, 10);

  lv_obj_t *backButton = lv_button_create(appScreen);
  lv_obj_set_size(backButton, 130, 55);
  lv_obj_align(backButton, LV_ALIGN_BOTTOM_MID, 0, -35);

  lv_obj_t *backLabel = lv_label_create(backButton);
  lv_label_set_text(backLabel, "BACK");
  lv_obj_center(backLabel);

  lv_obj_add_event_cb(
    backButton, backToMenu, LV_EVENT_CLICKED, NULL
  );

  lv_scr_load(appScreen);
}

// Create an app menu button
void createAppButton(
  const char *name,
  int x,
  int y
) {
  lv_obj_t *btn = lv_button_create(menuScreen);

  lv_obj_set_size(btn, 170, 65);
  lv_obj_set_pos(btn, x, y);

  lv_obj_set_style_bg_color(
    btn, lv_color_hex(0x142044), LV_PART_MAIN
  );

  lv_obj_set_style_border_color(
    btn, lv_color_hex(0x00DFFF), LV_PART_MAIN
  );

  lv_obj_set_style_border_width(btn, 2, LV_PART_MAIN);

  lv_obj_t *txt = lv_label_create(btn);
  lv_label_set_text(txt, name);
  lv_obj_center(txt);

  lv_obj_add_event_cb(
    btn, openApp, LV_EVENT_CLICKED, (void *)name
  );
}

// Build the Pro13 app menu
void createMenu() {
  menuScreen = lv_obj_create(NULL);

  lv_obj_set_style_bg_color(
    menuScreen, lv_color_hex(0x050816), LV_PART_MAIN
  );

  lv_obj_t *heading = lv_label_create(menuScreen);
  lv_label_set_text(heading, "PRO13");
  lv_obj_set_style_text_color(
    heading, lv_color_hex(0x00E5FF), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    heading, &lv_font_montserrat_32, LV_PART_MAIN
  );
  lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 25);

  createAppButton("Weather", 20, 100);
  createAppButton("Notes", 215, 100);
  createAppButton("Timer", 20, 185);
  createAppButton("Calculator", 215, 185);
  createAppButton("Calendar", 20, 270);
  createAppButton("Settings", 215, 270);

  lv_obj_t *hint = lv_label_create(menuScreen);
  lv_label_set_text(hint, "Press BOOT to return");
  lv_obj_set_style_text_color(
    hint, lv_color_hex(0x8995B5), LV_PART_MAIN
  );
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -20);
}

void setup() {
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  buttonLastReading = digitalRead(BOOT_BUTTON_PIN);
  buttonStableState = buttonLastReading;

#ifdef DEV_DEVICE_INIT
  DEV_DEVICE_INIT();
#endif

  USBSerial.begin(115200);
  USBSerial.println("Starting Pro13");

  if (!gfx->begin()) {
    USBSerial.println("Display initialization failed!");
  }

  gfx->fillScreen(RGB565_BLACK);

  Wire.begin(IIC_SDA, IIC_SCL);

  while (FT3168->begin() == false) {
    USBSerial.println("Touch initialization failed");
    delay(2000);
  }

  FT3168->IIC_Write_Device_State(
    FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
    FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR
  );

  if (!rtc.begin(Wire, IIC_SDA, IIC_SCL)) {
    USBSerial.println("RTC initialization failed!");
    while (1) {
      delay(1000);
    }
  }

  // Original RTC starting date and time
  uint16_t year = 2025;
  uint8_t month = 7;
  uint8_t day = 21;
  uint8_t hour = 11;
  uint8_t minute = 9;
  uint8_t second = 41;

  rtc.setDateTime(
    year, month, day, hour, minute, second
  );

  lv_init();
  lv_tick_set_cb(millis_cb);

#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif

  screenWidth = gfx->width();
  screenHeight = gfx->height();

#ifdef DIRECT_RENDER_MODE
  bufSize = screenWidth * screenHeight;
#else
  bufSize = screenWidth * 50;
#endif

#ifdef ESP32
  disp_draw_buf = (lv_color_t *)heap_caps_malloc(
    bufSize * 2,
    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
  );

  if (!disp_draw_buf) {
    disp_draw_buf = (lv_color_t *)heap_caps_malloc(
      bufSize * 2, MALLOC_CAP_8BIT
    );
  }
#else
  disp_draw_buf = (lv_color_t *)malloc(bufSize * 2);
#endif

  if (!disp_draw_buf) {
    USBSerial.println("Display buffer allocation failed!");
    while (1) delay(1000);
  }

  disp = lv_display_create(screenWidth, screenHeight);
  lv_display_set_flush_cb(disp, my_disp_flush);

#ifdef DIRECT_RENDER_MODE
  lv_display_set_buffers(
    disp,
    disp_draw_buf,
    NULL,
    bufSize * 2,
    LV_DISPLAY_RENDER_MODE_DIRECT
  );
#else
  lv_display_set_buffers(
    disp,
    disp_draw_buf,
    NULL,
    bufSize * 2,
    LV_DISPLAY_RENDER_MODE_PARTIAL
  );
#endif

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, my_touchpad_read);

  lv_display_add_event_cb(
    disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL
  );

  // Clock screen
  clockScreen = lv_scr_act();

  label = lv_label_create(clockScreen);
  lv_label_set_text(label, "Starting Pro13...");
  lv_obj_set_style_text_color(
    label, lv_color_hex(0x00E5FF), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    label, &lv_font_montserrat_40, LV_PART_MAIN
  );
  lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

  // Create app menu
  createMenu();

  USBSerial.println("Pro13 setup complete");
}

void loop() {
  lv_task_handler();

#ifdef DIRECT_RENDER_MODE
#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
  gfx->flush();
#else
  gfx->draw16bitRGBBitmap(
    0, 0,
    (uint16_t *)disp_draw_buf,
    screenWidth,
    screenHeight
  );
#endif
#else
#ifdef CANVAS
  gfx->flush();
#endif
#endif

  delay(5);

  // Check BOOT button with debounce
  int reading = digitalRead(BOOT_BUTTON_PIN);

  if (reading != buttonLastReading) {
    buttonLastChange = millis();
    buttonLastReading = reading;
  }

  if (
    millis() - buttonLastChange > 40 &&
    reading != buttonStableState
  ) {
    buttonStableState = reading;

    if (buttonStableState == LOW) {
      launcherVisible = !launcherVisible;

      if (launcherVisible) {
        lv_scr_load(menuScreen);
      } else {
        lv_scr_load(clockScreen);
      }
    }
  }

  // Update clock once per second
  if (millis() - lastMillis > 1000) {
    lastMillis = millis();

    RTC_DateTime datetime = rtc.getDateTime();

    char buf[32];

    snprintf(
      buf,
      sizeof(buf),
      "%02d:%02d:%02d\n%02d-%02d-%04d",
      datetime.getHour(),
      datetime.getMinute(),
      datetime.getSecond(),
      datetime.getDay(),
      datetime.getMonth(),
      datetime.getYear()
    );

    lv_label_set_text(label, buf);
  }
}
