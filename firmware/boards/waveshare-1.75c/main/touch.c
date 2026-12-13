/*
 * CST9217 capacitive touch on I2C, read by LVGL as a pointer. Protocol as in
 * Waveshare's SensorLib (TouchDrvCST92xx): read 15 bytes after command 0xD000,
 * then acknowledge with 0xAB. Waveshare mirrors both axes for this panel.
 */
#include "board.h"
#include "board_io.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sb_core.h"

static const char *TAG = "touch";
static i2c_master_dev_handle_t dev;

#define ACK 0xAB

/* True with the first finger's position if the screen is touched. */
static bool read_point(int32_t *x, int32_t *y) {
    const uint8_t cmd[2] = {0xD0, 0x00};
    uint8_t buf[15] = {0};
    if (i2c_master_transmit_receive(dev, cmd, sizeof(cmd), buf, sizeof(buf), 20) != ESP_OK) return false;
    const uint8_t ack[3] = {0xD0, 0x00, ACK};
    i2c_master_transmit(dev, ack, sizeof(ack), 20);
    if (buf[6] != ACK) return false;
    const uint8_t points = buf[5] & 0x7F;
    if (points == 0 || points > 2) return false;
    if ((buf[0] & 0x0F) != 0x06) return false; /* 6 = finger down */
    const int32_t raw_x = (buf[1] << 4) | (buf[3] >> 4);
    const int32_t raw_y = (buf[2] << 4) | (buf[3] & 0x0F);
    *x = LCD_WIDTH - 1 - (raw_x < LCD_WIDTH ? raw_x : LCD_WIDTH - 1);
    *y = LCD_HEIGHT - 1 - (raw_y < LCD_HEIGHT ? raw_y : LCD_HEIGHT - 1);
    return true;
}

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    static int32_t last_x, last_y;
    static bool was_pressed;
    if (read_point(&last_x, &last_y)) {
        /* lights the screen up at night; does nothing while it is switched off */
        data->state = sb_core_touch() ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        /* One line per tap, to check position and direction on a new board. */
        if (!was_pressed) ESP_LOGI(TAG, "tap at %ld,%ld", (long)last_x, (long)last_y);
        was_pressed = true;
    } else {
        was_pressed = false;
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point.x = last_x;
    data->point.y = last_y;
}

void touch_init(void) {
    gpio_config_t rst = {.pin_bit_mask = 1ULL << PIN_TOUCH_RST, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&rst);
    gpio_set_level(PIN_TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(100));

    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = TOUCH_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(board_i2c, &cfg, &dev));
    /* The CST9217 now and then refuses a read while it scans (about one in a hundred
     * polls on the first board). The next poll 30 ms later works, so the driver's
     * error lines are only noise. Every I2C caller here checks its own result. */
    esp_log_level_set("i2c.master", ESP_LOG_NONE);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_touch);
    ESP_LOGI(TAG, "CST9217 touch ready");
}
