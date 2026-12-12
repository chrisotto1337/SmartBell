#pragma once
/*
 * Waveshare ESP32-S3-Touch-AMOLED-1.75C. Pins from Waveshare's own board
 * configuration for the 1.75C (examples/arduino/libraries/board_config/pin_config.h
 * in waveshareteam/ESP32-S3-Touch-AMOLED-1.75C). Not the standard 1.75: display
 * reset, touch reset and the audio master clock differ there.
 */
#define BOARD_NAME "waveshare-esp32-s3-touch-amoled-1.75c"

#define LCD_WIDTH 466
#define LCD_HEIGHT 466
#define LCD_X_GAP 6 /* Waveshare's example uses column offset 6 as well */
#define LCD_Y_GAP 0

#define PIN_LCD_CS 12
#define PIN_LCD_CLK 38
#define PIN_LCD_D0 4
#define PIN_LCD_D1 5
#define PIN_LCD_D2 6
#define PIN_LCD_D3 7
#define PIN_LCD_RST 1

#define PIN_I2C_SDA 15
#define PIN_I2C_SCL 14
#define TOUCH_ADDR 0x5A /* CST9217 */
#define PIN_TOUCH_RST 2
#define PIN_TOUCH_INT 11

#define PIN_I2S_MCLK 16
#define PIN_I2S_BCLK 9
#define PIN_I2S_LRCK 45
#define PIN_I2S_DOUT 8  /* to ES8311 */
#define PIN_I2S_DIN 10  /* from ES7210 */
#define PIN_PA_EN 46    /* speaker amplifier */

#define PMU_ADDR 0x34 /* AXP2101: battery, charging */
