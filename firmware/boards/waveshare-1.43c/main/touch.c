/* CST820 capacitive touch on I2C, read by LVGL as a pointer. */
#include "board.h"
#ifndef BOARD_ROTATE_180
#define BOARD_ROTATE_180 0
#endif
#include "board_io.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sb_core.h"

static const char *TAG = "touch";
static i2c_master_dev_handle_t dev;

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    static int32_t last_x, last_y;
    uint8_t reg = 0x02, buf[5] = {0};
    if (i2c_master_transmit_receive(dev, &reg, 1, buf, sizeof(buf), 20) == ESP_OK && (buf[0] & 0x0F) > 0) {
        last_x = ((buf[1] & 0x0F) << 8) | buf[2];
        last_y = ((buf[3] & 0x0F) << 8) | buf[4];
        if (last_x >= LCD_WIDTH) last_x = LCD_WIDTH - 1;
        if (last_y >= LCD_HEIGHT) last_y = LCD_HEIGHT - 1;
        /* lights the screen up at night; does nothing while it is switched off */
        data->state = sb_core_touch() ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
#if BOARD_ROTATE_180
    data->point.x = LCD_WIDTH - 1 - last_x;
    data->point.y = LCD_HEIGHT - 1 - last_y;
#else
    data->point.x = last_x;
    data->point.y = last_y;
#endif
}

void touch_init(void) {
    gpio_config_t rst = {.pin_bit_mask = 1ULL << PIN_TOUCH_RST, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&rst);
    gpio_set_level(PIN_TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = TOUCH_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(board_i2c, &cfg, &dev));

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_touch);
    ESP_LOGI(TAG, "touch ready");
}
