#pragma once
/*
 * Waveshare ESP32-S3-Touch-AMOLED-1.43C. Pins as in Waveshare's own examples
 * (waveshareteam/ESP32-S3-Touch-AMOLED-1.43C, bsp_config.h).
 */
#define BOARD_NAME "waveshare-esp32-s3-touch-amoled-1.43c"

#define LCD_WIDTH 466
#define LCD_HEIGHT 466
#define LCD_X_GAP 6 /* CO5300 466 px panels start at column 6 */
#define LCD_Y_GAP 0
/* The panel sits upside down in this board's case: everything is turned by 180 degrees. */
#define BOARD_ROTATE_180 1

#define PIN_LCD_CS 15
#define PIN_LCD_CLK 14
#define PIN_LCD_D0 9
#define PIN_LCD_D1 10
#define PIN_LCD_D2 11
#define PIN_LCD_D3 12
#define PIN_LCD_RST 13
#define PIN_LCD_TE 8

#define PIN_I2C_SDA 47
#define PIN_I2C_SCL 48
#define TOUCH_ADDR 0x15 /* CST820 */
#define PIN_TOUCH_RST 16
#define PIN_TOUCH_INT 17

#define PIN_I2S_MCLK 38
#define PIN_I2S_BCLK 39
#define PIN_I2S_LRCK 40
#define PIN_I2S_DOUT 41 /* to ES8311 */
#define PIN_I2S_DIN 42  /* from ES7210 */
#define PIN_CODEC_EN 18
#define PIN_PA_EN 46

#define PIN_BAT_ADC 4 /* ADC1 channel 3 */
#define BAT_DIVIDER 2 /* Waveshare's example doubles the ADC voltage */
#define PIN_BAT_STAT 7 /* ETA6098 charger status: low while charging */
