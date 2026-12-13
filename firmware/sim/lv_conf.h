/* LVGL configuration for the browser simulator. Everything not set here uses LVGL's defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 33
#define LV_DPI_DEF 160

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/* Only what the device UI uses. */
#define LV_USE_ARC 1
#define LV_USE_BUTTON 1
#define LV_USE_LABEL 1
#define LV_USE_LINE 1
#define LV_USE_CANVAS 1
#define LV_USE_SPINNER 1
#define LV_USE_THEME_DEFAULT 1
#define LV_USE_QRCODE 1
#define LV_THEME_DEFAULT_DARK 1

#endif
