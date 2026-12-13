/*
 * SmartBell on Waveshare ESP32-S3 round AMOLED boards (shared code, pins in board.h).
 *
 * One task runs everything that touches the core and LVGL. Network events
 * arrive through a queue, so the core never runs on two threads.
 */
#include "board.h"
#include "board_io.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sb_core.h"
#include "sb_ui.h"

static const char *TAG = "smartbell";

i2c_master_bus_handle_t board_i2c;

static void i2c_init(void) {
    const i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &board_i2c));
}

/**
 * After an update the new firmware has to prove itself: if it keeps running
 * for a minute, it is marked valid. Otherwise the bootloader rolls back.
 */
static void confirm_update_later(void) {
    static bool confirmed = false;
    if (confirmed || esp_timer_get_time() < 60LL * 1000 * 1000) return;
    confirmed = true;
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "update works, keeping it");
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

/* LVGL time from esp_timer, which keeps counting through light sleep. */
static uint32_t tick_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* Display dark, Wi-Fi off, nothing to do (power mode "Sleep"): the chip naps for up to a
 * second. A touch wakes it at once; the power key and alarms are checked after each nap,
 * so an alarm rings at most a second late. */
static void light_sleep(void) {
    gpio_wakeup_enable(PIN_TOUCH_INT, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup(1000 * 1000);
    esp_light_sleep_start();
    gpio_wakeup_disable(PIN_TOUCH_INT);
}

void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    i2c_init();
    lv_init();
    lv_tick_set_cb(tick_ms);
    display_init();
    touch_init();
    audio_init();

    sb_core_init(); /* loads stored alarms: the clock works before Wi-Fi is up */
    sb_ui_init();
    sb_ui_render(sb_core_view());
    net_init(sb_core_device_id());

    ESP_LOGI(TAG, "SmartBell %s running", SB_FIRMWARE_VERSION);
    ESP_LOGI(TAG, "memory: internal %u free (largest block %u), PSRAM %u free",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    const gpio_config_t touch_int = {.pin_bit_mask = 1ULL << PIN_TOUCH_INT, .mode = GPIO_MODE_INPUT,
                                     .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&touch_int);
    for (;;) {
        net_poll();
        voice_poll();
        sb_core_tick();
        sb_ui_render(sb_core_view());
        const uint32_t wait = lv_timer_handler();
        confirm_update_later();
        if (sb_core_can_sleep()) {
            light_sleep();
        } else {
            vTaskDelay(pdMS_TO_TICKS(wait < 5 ? 5 : wait > 20 ? 20 : wait));
        }
    }
}
