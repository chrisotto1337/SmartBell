/* The core's hardware abstraction (sb_hal.h) for this board. */
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "board.h"
#include "board_io.h"
#include "esp_crt_bundle.h"
#include "esp_https_ota.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sb_hal.h"

static const char *TAG = "hal";

uint64_t sb_hal_millis(void) {
    return (uint64_t)(esp_timer_get_time() / 1000);
}

/* No RTC on this board: the time is known once network time arrived. */
bool sb_hal_local_time(sb_time_t *out) {
    time_t now = time(NULL);
    if (now < 1735689600) return false; /* before 2025: not synced yet */
    struct tm tm;
    localtime_r(&now, &tm);
    *out = (sb_time_t){tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_wday == 0 ? 7 : tm.tm_wday,
                       tm.tm_hour,        tm.tm_min,     tm.tm_sec};
    return true;
}

void sb_hal_time_zone(const char *rule) {
    setenv("TZ", rule[0] ? rule : CONFIG_SMARTBELL_TZ, 1);
    tzset();
}

void sb_hal_random(uint8_t *buf, size_t len) {
    esp_fill_random(buf, len);
}

void sb_hal_audio_start(const char *sound) {
    audio_start(sound);
}

void sb_hal_audio_stop(void) {
    audio_stop();
}

/* Values can be larger than NVS strings allow (apps are up to 16 KB), so they are blobs. */
bool sb_hal_storage_read(const char *key, char *buf, size_t len) {
    nvs_handle_t h;
    if (nvs_open("smartbell", NVS_READONLY, &h) != ESP_OK) return false;
    size_t size = len;
    const esp_err_t err = nvs_get_blob(h, key, buf, &size);
    nvs_close(h);
    if (err != ESP_OK || size == 0 || size > len) return false;
    buf[size - 1] = '\0';
    return true;
}

bool sb_hal_storage_write(const char *key, const char *value) {
    nvs_handle_t h;
    if (nvs_open("smartbell", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, key, value, strlen(value) + 1);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) ESP_LOGW(TAG, "storage write %s failed: %s", key, esp_err_to_name(err));
    return err == ESP_OK;
}

void sb_hal_storage_erase(const char *key) {
    nvs_handle_t h;
    if (nvs_open("smartbell", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_erase_key(h, key);
    nvs_commit(h);
    nvs_close(h);
}

void sb_hal_net_send(const char *json) {
    net_send(json);
}

sb_locale_t sb_hal_default_locale(void) {
    return SB_LOCALE_DE;
}

const char *sb_hal_capabilities_json(void) {
    return "{\"board\":\"" BOARD_NAME "\",\"arch\":\"xtensa\",\"display\":{\"shape\":\"round\",\"width\":466,"
           "\"height\":466},\"touch\":true,\"audioOut\":true,\"mic\":true,\"imu\":false,\"rtc\":false,"
           "\"battery\":true,\"psramMB\":8,\"plugins\":true,\"timeZone\":true,\"appLimit\":true}";
}

void sb_hal_display_brightness(int percent) {
    display_brightness(percent);
}

bool sb_hal_battery(int *percent, bool *charging) {
    return board_battery(percent, charging);
}

void sb_hal_log(const char *message) {
    ESP_LOGI("core", "%s", message);
}

static void ota_task(void *arg) {
    char *url = arg;
    esp_http_client_config_t http = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 30000,
        .max_redirection_count = 5, /* GitHub release downloads redirect */
        .keep_alive_enable = true,
    };
    esp_https_ota_config_t cfg = {.http_config = &http};
    ESP_LOGI(TAG, "update from %s", url);
    const esp_err_t err = esp_https_ota(&cfg);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "update installed, restarting");
        esp_restart();
    }
    ESP_LOGE(TAG, "update failed: %s", esp_err_to_name(err));
    vTaskDelete(NULL);
}

void sb_hal_ota_start(const char *url) {
    static char copy[200];
    strncpy(copy, url, sizeof(copy) - 1);
    xTaskCreate(ota_task, "ota", 8192, copy, 3, NULL);
}

void ota_start(const char *url) {
    sb_hal_ota_start(url);
}

bool sb_hal_memory(int *internal_kb, int *psram_kb) {
    *internal_kb = (int)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    *psram_kb = (int)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    return true;
}

sb_button_t sb_hal_power_button(void) { return (sb_button_t)board_power_button(); }
bool sb_hal_power_off(void) { return board_power_off(); }

bool sb_hal_on_power(void) { return board_on_power(); }
void sb_hal_wifi_power(bool on) { wifi_board_power(on); }
