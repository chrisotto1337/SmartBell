/* Battery voltage through the on-board divider on GPIO 4 (ADC1 channel 3). */
#include "board.h"
#include "board_io.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "battery";
static adc_oneshot_unit_handle_t unit;
static adc_cali_handle_t cali;
static bool ready;

static void battery_init(void) {
    ready = true;
    const adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_new_unit(&unit_cfg, &unit) != ESP_OK) {
        unit = NULL;
        return;
    }
    const adc_oneshot_chan_cfg_t chan = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_oneshot_config_channel(unit, ADC_CHANNEL_3, &chan);
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_3, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &cali) != ESP_OK) cali = NULL;
    const gpio_config_t stat = {.pin_bit_mask = 1ULL << PIN_BAT_STAT, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&stat);
    ESP_LOGI(TAG, "battery ADC ready");
}

static int battery_millivolts(void) {
    if (!ready) battery_init();
    if (!unit) return 0;
    int sum = 0;
    for (int i = 0; i < 8; i++) {
        int raw = 0, mv = 0;
        if (adc_oneshot_read(unit, ADC_CHANNEL_3, &raw) != ESP_OK) return 0;
        if (cali && adc_cali_raw_to_voltage(cali, raw, &mv) == ESP_OK) {
            sum += mv;
        } else {
            sum += raw * 3100 / 4095;
        }
    }
    return sum / 8 * BAT_DIVIDER;
}

/* A LiPo cell from 3.3 V (empty for the clock) to 4.15 V (full). */
bool board_battery(int *percent, bool *charging) {
    const int mv = battery_millivolts();
    if (mv < 2500) return false; /* no battery */
    const int p = (mv - 3300) * 100 / (4150 - 3300);
    *percent = p < 0 ? 0 : p > 100 ? 100 : p;
    *charging = gpio_get_level(PIN_BAT_STAT) == 0;
    return true;
}

/* The 1.43C has no power chip; Waveshare's examples only read its BOOT key (GPIO 0). */
int board_power_button(void) { return 0; }
bool board_power_off(void) { return false; }

/* No power chip to ask: charging means a cable; a full cell (above 4.15 V) on the cable
 * stops charging, so that counts too. Without a battery the clock runs on the cable. */
bool board_on_power(void) {
    static int64_t next;
    static bool cached = true;
    const int64_t now = esp_timer_get_time();
    if (now < next) return cached;
    next = now + 5000000; /* every 5 s, the ADC takes a moment */
    const int mv = battery_millivolts();
    cached = mv < 2500 || gpio_get_level(PIN_BAT_STAT) == 0 || mv >= 4150;
    return cached;
}
