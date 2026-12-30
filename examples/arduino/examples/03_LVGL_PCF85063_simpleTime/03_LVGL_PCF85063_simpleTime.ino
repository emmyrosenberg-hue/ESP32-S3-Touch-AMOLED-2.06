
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

#define BOOT_BUTTON_PIN 0

int buttonLastReading = HIGH;
int buttonStableState = HIGH;
uint32_t buttonLastChange = 0;
bool launcherVisible = false;

uint32_t screenWidth, screenHeight, bufSize;
lv_display_t *disp;
lv_color_t *disp_draw_buf;

lv_obj_t *timeLabel;
lv_obj_t *dateLabel;
lv_obj_t *clockScreen;
lv_obj_t *menuScreen;
lv_obj_t *appScreen = NULL;

lv_obj_t *rings[3];
lv_obj_t *introScreen;
lv_obj_t *introRings[3];
lv_timer_t *introAnimationTimer = NULL;
uint8_t introAnimationPhase = 0;

SensorPCF85063 rtc;
uint32_t lastMillis = 0;
uint8_t animationPhase = 0;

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
  lv_display_t *display,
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
  lv_disp_flush_ready(display);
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

  if (FT3168->IIC_Interrupt_Flag) {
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

void addRing(
  lv_obj_t *parent,
  int size,
  int width,
  uint32_t color,
  int opacity
) {
  lv_obj_t *ring = lv_obj_create(parent);

  lv_obj_set_size(ring, size, size);
  lv_obj_center(ring);

  lv_obj_set_style_radius(
    ring, LV_RADIUS_CIRCLE, LV_PART_MAIN
  );

  lv_obj_set_style_bg_opa(
    ring, LV_OPA_TRANSP, LV_PART_MAIN
  );

  lv_obj_set_style_border_width(
    ring, width, LV_PART_MAIN
  );

  lv_obj_set_style_border_color(
    ring, lv_color_hex(color), LV_PART_MAIN
  );

  lv_obj_set_style_border_opa(
    ring, opacity, LV_PART_MAIN
  );

  lv_obj_set_style_pad_all(ring, 0, LV_PART_MAIN);
  lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
}

void addAccentBar(
  lv_obj_t *parent,
  int x,
  int y,
  int w,
  uint32_t color
) {
  lv_obj_t *bar = lv_obj_create(parent);

  lv_obj_set_size(bar, w, 3);
  lv_obj_set_pos(bar, x, y);

  lv_obj_set_style_radius(bar, 2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(
    bar, lv_color_hex(color), LV_PART_MAIN
  );
  lv_obj_set_style_bg_opa(
    bar, LV_OPA_80, LV_PART_MAIN
  );
  lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);

  lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
}

// Gentle pulsing animation for the neon rings
void animateRings(lv_timer_t *timer) {
  animationPhase++;

  int pulse = (animationPhase % 20) * 5;

  if (pulse > 50) {
    pulse = 100 - pulse;
  }

  lv_obj_set_style_border_opa(
    rings[0], 100 + pulse, LV_PART_MAIN
  );

  lv_obj_set_style_border_opa(
    rings[1], 150 + pulse, LV_PART_MAIN
  );

  lv_obj_set_style_border_opa(
    rings[2], 100 + pulse, LV_PART_MAIN
  );
}

// Startup animation rings pulse while the PRO13 logo is displayed.
void animateIntroRings(lv_timer_t *timer) {
  introAnimationPhase++;
  int pulse = (introAnimationPhase % 20) * 5;

  if (pulse > 50) {
    pulse = 100 - pulse;
  }

  lv_obj_set_style_border_opa(
    introRings[0], 110 + pulse, LV_PART_MAIN
  );
  lv_obj_set_style_border_opa(
    introRings[1], 150 + pulse, LV_PART_MAIN
  );
  lv_obj_set_style_border_opa(
    introRings[2], 110 + pulse, LV_PART_MAIN
  );
}

// Called automatically after the 10-second startup intro.
void finishIntro(lv_timer_t *timer) {
  lv_scr_load(clockScreen);
  lv_timer_del(timer);

  if (introAnimationTimer != NULL) {
    lv_timer_del(introAnimationTimer);
    introAnimationTimer = NULL;
  }
}

// Show the PRO13 logo and creator credit for 10 seconds.
void createIntro() {
  introScreen = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(
    introScreen, lv_color_hex(0x02040D), LV_PART_MAIN
  );

  introRings[0] = lv_obj_create(introScreen);
  introRings[1] = lv_obj_create(introScreen);
  introRings[2] = lv_obj_create(introScreen);

  int sizes[3] = {340, 280, 220};
  uint32_t colors[3] = {0x164D78, 0x245BFF, 0x8A62FF};

  for (int i = 0; i < 3; i++) {
    lv_obj_set_size(introRings[i], sizes[i], sizes[i]);
    lv_obj_center(introRings[i]);
    lv_obj_set_style_radius(
      introRings[i], LV_RADIUS_CIRCLE, LV_PART_MAIN
    );
    lv_obj_set_style_bg_opa(
      introRings[i], LV_OPA_TRANSP, LV_PART_MAIN
    );
    lv_obj_set_style_border_width(
      introRings[i], 3, LV_PART_MAIN
    );
    lv_obj_set_style_border_color(
      introRings[i], lv_color_hex(colors[i]), LV_PART_MAIN
    );
    lv_obj_set_style_border_opa(
      introRings[i], 150, LV_PART_MAIN
    );
    lv_obj_set_style_pad_all(
      introRings[i], 0, LV_PART_MAIN
    );
    lv_obj_clear_flag(
      introRings[i], LV_OBJ_FLAG_CLICKABLE
    );
  }

  lv_obj_t *logo = lv_label_create(introScreen);
  lv_label_set_text(logo, "PRO13");
  lv_obj_set_style_text_color(
    logo, lv_color_hex(0x39F2FF), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    logo, &lv_font_montserrat_32, LV_PART_MAIN
  );
  lv_obj_align(logo, LV_ALIGN_CENTER, 0, -18);

  lv_obj_t *tagline = lv_label_create(introScreen);
  lv_label_set_text(tagline, "NEON COMMAND CENTER");
  lv_obj_set_style_text_color(
    tagline, lv_color_hex(0xA18BFF), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    tagline, &lv_font_montserrat_20, LV_PART_MAIN
  );
  lv_obj_align(tagline, LV_ALIGN_CENTER, 0, 30);

  lv_obj_t *credit = lv_label_create(introScreen);
  lv_label_set_text(credit, "MADE BY AVI ROSENBERG");
  lv_obj_set_style_text_color(
    credit, lv_color_hex(0xC0C8E8), LV_PART_MAIN
  );
  lv_obj_set_style_text_font(
    credit, &lv_font_montserrat_20, LV_PART_MAIN
  );
  lv_obj_align(credit, LV_ALIGN_BOTTOM_MID, 0, -65);

  introAnimationTimer = lv_timer_create(
    animateIntroRings, 100, NULL
  );

  lv_timer_create(finishIntro, 10000, NULL);
}

void backToMenu(lv_event_t *e) {
  if (menuScreen != NULL) {
    lv_scr_load(menuScreen);
  }

  if (appScreen != NULL) {
    lv_obj_del(appScreen);
    appScreen = NULL;
  }
}

void openApp(lv_event_t *e) {
  const char *appName =
    (const char *)lv_event_get_user_data(e);

  appScreen = lv_obj_create(NULL);

  lv_obj_set_style_bg_color(
    appScreen, lv_color_hex(0x030611), LV_PART_MAIN
  );

  lv_obj_t *brand = lv_label_create(appScreen);
  lv_label_set_text(brand, "P R O 1 3");

  lv_obj_set_style_text_color(
    brand, lv_color_hex(0x987BFF), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    brand, &lv_font_montserrat_20, LV_PART_MAIN
  );

  lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, 75);

  lv_obj_t *title = lv_label_create(appScreen);
  lv_label_set_text(title, appName);

  lv_obj_set_style_text_color(
    title, lv_color_hex(0x21E8FF), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    title, &lv_font_montserrat_28, LV_PART_MAIN
  );

  lv_obj_align(title, LV_ALIGN_CENTER, 0, -35);

  lv_obj_t *message = lv_label_create(appScreen);
  lv_label_set_text(message, "COMING SOON");

  lv_obj_set_style_text_color(
    message, lv_color_hex(0xA8B4D6), LV_PART_MAIN
  );

  lv_obj_align(message, LV_ALIGN_CENTER, 0, 25);

  lv_obj_t *backButton = lv_button_create(appScreen);
  lv_obj_set_size(backButton, 150, 60);
  lv_obj_align(backButton, LV_ALIGN_BOTTOM_MID, 0, -45);

  lv_obj_set_style_bg_color(
    backButton, lv_color_hex(0x111B35), LV_PART_MAIN
  );

  lv_obj_set_style_border_color(
    backButton, lv_color_hex(0x19DFFF), LV_PART_MAIN
  );

  lv_obj_set_style_border_width(
    backButton, 2, LV_PART_MAIN
  );

  lv_obj_set_style_radius(
    backButton, 18, LV_PART_MAIN
  );

  lv_obj_t *backLabel = lv_label_create(backButton);
  lv_label_set_text(backLabel, "BACK");
  lv_obj_set_style_text_color(
    backLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN
  );
  lv_obj_center(backLabel);

  lv_obj_add_event_cb(
    backButton, backToMenu, LV_EVENT_CLICKED, NULL
  );

  lv_scr_load(appScreen);
}

void createAppButton(const char *name, int x, int y) {
  lv_obj_t *btn = lv_button_create(menuScreen);

  lv_obj_set_size(btn, 170, 65);
  lv_obj_set_pos(btn, x, y);

  lv_obj_set_style_bg_color(
    btn, lv_color_hex(0x101A32), LV_PART_MAIN
  );

  lv_obj_set_style_border_color(
    btn, lv_color_hex(0x19DFFF), LV_PART_MAIN
  );

  lv_obj_set_style_border_width(
    btn, 2, LV_PART_MAIN
  );

  lv_obj_set_style_radius(
    btn, 18, LV_PART_MAIN
  );

  lv_obj_set_style_text_color(
    btn, lv_color_hex(0xFFFFFF), LV_PART_MAIN
  );

  lv_obj_set_style_shadow_color(
    btn, lv_color_hex(0x245BFF), LV_PART_MAIN
  );

  lv_obj_set_style_shadow_width(
    btn, 10, LV_PART_MAIN
  );

  lv_obj_set_style_shadow_opa(
    btn, LV_OPA_30, LV_PART_MAIN
  );

  lv_obj_t *txt = lv_label_create(btn);
  lv_label_set_text(txt, name);
  lv_obj_center(txt);

  lv_obj_add_event_cb(
    btn, openApp, LV_EVENT_CLICKED, (void *)name
  );
}

void createMenu() {
  menuScreen = lv_obj_create(NULL);

  lv_obj_set_style_bg_color(
    menuScreen, lv_color_hex(0x030611), LV_PART_MAIN
  );

  lv_obj_t *heading = lv_label_create(menuScreen);
  lv_label_set_text(heading, "PRO13");

  lv_obj_set_style_text_color(
    heading, lv_color_hex(0x21E8FF), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    heading, &lv_font_montserrat_32, LV_PART_MAIN
  );

  lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 24);

  lv_obj_t *subtitle = lv_label_create(menuScreen);
  lv_label_set_text(subtitle, "NEON COMMAND CENTER");

  lv_obj_set_style_text_color(
    subtitle, lv_color_hex(0xA18BFF), LV_PART_MAIN
  );

  lv_obj_align(subtitle, LV_ALIGN_TOP_MID, 0, 67);

  createAppButton("WEATHER", 20, 115);
  createAppButton("NOTES", 215, 115);
  createAppButton("TIMER", 20, 200);
  createAppButton("CALCULATOR", 215, 200);
  createAppButton("CALENDAR", 20, 285);
  createAppButton("SETTINGS", 215, 285);

  lv_obj_t *hint = lv_label_create(menuScreen);
  lv_label_set_text(hint, "PRESS BOOT TO RETURN");

  lv_obj_set_style_text_color(
    hint, lv_color_hex(0x7F8BAA), LV_PART_MAIN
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
  USBSerial.println("Starting Pro13 2.0");

  if (!gfx->begin()) {
    USBSerial.println("Display initialization failed!");
  }

  gfx->fillScreen(RGB565_BLACK);

  Wire.begin(IIC_SDA, IIC_SCL);

  while (!FT3168->begin()) {
    USBSerial.println("Touch initialization failed");
    delay(2000);
  }

  FT3168->IIC_Write_Device_State(
    FT3168->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
    FT3168->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR
  );

  if (!rtc.begin(Wire, IIC_SDA, IIC_SCL)) {
    USBSerial.println("RTC initialization failed!");
    while (1) delay(1000);
  }

  // Existing clock starting time retained
  rtc.setDateTime(2025, 7, 21, 11, 9, 41);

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
    disp, disp_draw_buf, NULL, bufSize * 2,
    LV_DISPLAY_RENDER_MODE_DIRECT
  );
#else
  lv_display_set_buffers(
    disp, disp_draw_buf, NULL, bufSize * 2,
    LV_DISPLAY_RENDER_MODE_PARTIAL
  );
#endif

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, my_touchpad_read);

  lv_display_add_event_cb(
    disp, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL
  );

  clockScreen = lv_scr_act();

  lv_obj_set_style_bg_color(
    clockScreen, lv_color_hex(0x030611), LV_PART_MAIN
  );

  rings[0] = lv_obj_create(clockScreen);
  rings[1] = lv_obj_create(clockScreen);
  rings[2] = lv_obj_create(clockScreen);

  lv_obj_t *ringList[3] = {
    rings[0], rings[1], rings[2]
  };

  int ringSizes[3] = {350, 300, 250};
  uint32_t ringColors[3] = {
    0x172B59, 0x164D78, 0x6B4DFF
  };

  for (int i = 0; i < 3; i++) {
    lv_obj_set_size(ringList[i], ringSizes[i], ringSizes[i]);
    lv_obj_center(ringList[i]);

    lv_obj_set_style_radius(
      ringList[i], LV_RADIUS_CIRCLE, LV_PART_MAIN
    );

    lv_obj_set_style_bg_opa(
      ringList[i], LV_OPA_TRANSP, LV_PART_MAIN
    );

    lv_obj_set_style_border_width(
      ringList[i], 2, LV_PART_MAIN
    );

    lv_obj_set_style_border_color(
      ringList[i], lv_color_hex(ringColors[i]), LV_PART_MAIN
    );

    lv_obj_set_style_border_opa(
      ringList[i], 130, LV_PART_MAIN
    );

    lv_obj_set_style_pad_all(
      ringList[i], 0, LV_PART_MAIN
    );

    lv_obj_clear_flag(
      ringList[i], LV_OBJ_FLAG_CLICKABLE
    );
  }

  addAccentBar(clockScreen, 45, 150, 65, 0x19DFFF);
  addAccentBar(clockScreen, 300, 150, 65, 0x8A62FF);
  addAccentBar(clockScreen, 65, 355, 45, 0x8A62FF);
  addAccentBar(clockScreen, 300, 355, 65, 0x19DFFF);

  lv_obj_t *brand = lv_label_create(clockScreen);
  lv_label_set_text(brand, "P R O 1 3");

  lv_obj_set_style_text_color(
    brand, lv_color_hex(0xA18BFF), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    brand, &lv_font_montserrat_20, LV_PART_MAIN
  );

  lv_obj_align(brand, LV_ALIGN_TOP_MID, 0, 115);

  timeLabel = lv_label_create(clockScreen);
  lv_label_set_text(timeLabel, "11:09:41");

  lv_obj_set_style_text_color(
    timeLabel, lv_color_hex(0x39F2FF), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    timeLabel, &lv_font_montserrat_40, LV_PART_MAIN
  );

  lv_obj_align(timeLabel, LV_ALIGN_CENTER, 0, -10);

  dateLabel = lv_label_create(clockScreen);
  lv_label_set_text(dateLabel, "21 / 07 / 2025");

  lv_obj_set_style_text_color(
    dateLabel, lv_color_hex(0xC0C8E8), LV_PART_MAIN
  );

  lv_obj_set_style_text_font(
    dateLabel, &lv_font_montserrat_20, LV_PART_MAIN
  );

  lv_obj_align(dateLabel, LV_ALIGN_CENTER, 0, 55);

  // Pulse animation: changes ring brightness
  lv_timer_create(animateRings, 100, NULL);

  createMenu();

  // Show the 10-second startup intro before the clock.
  createIntro();
  lv_scr_load(introScreen);

  USBSerial.println("Pro13 startup intro ready");
}

void loop() {
  lv_task_handler();

#ifdef DIRECT_RENDER_MODE
#if defined(CANVAS) || defined(RGB_PANEL) || defined(DSI_PANEL)
  gfx->flush();
#else
  gfx->draw16bitRGBBitmap(
    0, 0, (uint16_t *)disp_draw_buf,
    screenWidth, screenHeight
  );
#endif
#else
#ifdef CANVAS
  gfx->flush();
#endif
#endif

  delay(5);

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

  if (millis() - lastMillis > 1000) {
    lastMillis = millis();

    RTC_DateTime datetime = rtc.getDateTime();

    char timeBuf[16];
    char dateBuf[24];

    snprintf(
      timeBuf, sizeof(timeBuf),
      "%02d:%02d:%02d",
      datetime.getHour(),
      datetime.getMinute(),
      datetime.getSecond()
    );

    snprintf(
      dateBuf, sizeof(dateBuf),
      "%02d / %02d / %04d",
      datetime.getDay(),
      datetime.getMonth(),
      datetime.getYear()
    );

    lv_label_set_text(timeLabel, timeBuf);
    lv_label_set_text(dateLabel, dateBuf);
  }
}
