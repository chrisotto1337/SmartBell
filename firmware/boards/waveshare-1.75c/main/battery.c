/*
 * Battery and PWR key through the AXP2101 power chip on I2C (registers as in
 * XPowersLib): 0x00 bit 3 battery present, 0x01 bits 6..5 = 01 charging, 0xA4
 * charge in percent from its fuel gauge. Only the gauge and battery detection
 * are switched on; the power rails stay as the board sets them.
 *
 * PWR key: the chip reports a short press and a long press (held 2.5 s, its
 * longest setting) in 0x49 bits 3 and 2. Held 10 s it cuts the power by itself,
 * a way out if the firmware hangs. Switching off is 0x10 bit 0; the key switches
 * the clock on again.
 */
#include "board.h"
#include "board_io.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "battery";
static i2c_master_dev_handle_t pmu;
static bool tried;

static int read_reg(uint8_t reg) {
    uint8_t v = 0;
    return i2c_master_transmit_receive(pmu, &reg, 1, &v, 1, 20) == ESP_OK ? v : -1;
}

static void write_reg(uint8_t reg, uint8_t value) {
    const uint8_t w[2] = {reg, value};
    i2c_master_transmit(pmu, w, sizeof(w), 20);
}

static void set_bit(uint8_t reg, uint8_t bit) {
    const int v = read_reg(reg);
    if (v < 0 || (v & (1 << bit))) return;
    const uint8_t w[2] = {reg, (uint8_t)(v | (1 << bit))};
    i2c_master_transmit(pmu, w, sizeof(w), 20);
}

static bool ready(void) {
    if (tried) return pmu != NULL;
    tried = true;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = PMU_ADDR,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(board_i2c, &cfg, &pmu) != ESP_OK || read_reg(0x00) < 0) {
        ESP_LOGW(TAG, "AXP2101 not found");
        pmu = NULL;
        return false;
    }
    set_bit(0x68, 0); /* battery detection */
    set_bit(0x18, 3); /* fuel gauge */
    /* PWR key: long press at 2.5 s (bits 5..4 = 11), hard off at 10 s (bits 3..2 = 11),
     * switch on as before (bits 1..0 kept). */
    const int levels = read_reg(0x27);
    if (levels >= 0) write_reg(0x27, (uint8_t)((levels & 0x03) | (0x3 << 4) | (0x3 << 2)));
    const int off = read_reg(0x22);
    if (off >= 0) write_reg(0x22, (uint8_t)((off | 0x02) & ~0x01)); /* long press switches off, not restarts */
    set_bit(0x41, 2); /* report long press */
    set_bit(0x41, 3); /* report short press */
    write_reg(0x49, 0xFF); /* clear what happened before */
    ESP_LOGI(TAG, "AXP2101 ready");
    return true;
}

bool board_battery(int *percent, bool *charging) {
    if (!ready()) return false;
    const int status1 = read_reg(0x00);
    if (status1 < 0 || !(status1 & (1 << 3))) return false; /* no battery */
    const int p = read_reg(0xA4);
    if (p < 0 || p > 100) return false;
    const int status2 = read_reg(0x01);
    *percent = p;
    *charging = status2 >= 0 && ((status2 >> 5) & 0x03) == 0x01;
    return true;
}

int board_power_button(void) {
    static int64_t next;
    const int64_t now = esp_timer_get_time();
    if (now < next || !ready()) return 0;
    next = now + 100000; /* every 100 ms is plenty for a key */
    const int irq = read_reg(0x49);
    if (irq <= 0) return 0;
    write_reg(0x49, (uint8_t)(irq & 0x0C)); /* clear only the key bits we handle */
    if (irq & 0x04) return 2; /* long */
    if (irq & 0x08) return 1; /* short */
    return 0;
}

bool board_power_off(void) {
    if (!ready()) return false;
    ESP_LOGI(TAG, "switching off");
    vTaskDelay(pdMS_TO_TICKS(50)); /* let the log out */
    set_bit(0x10, 0);
    return true;
}

/* 0x00 bit 5: VBUS good, a cable delivers power. */
bool board_on_power(void) {
    static int64_t next;
    static bool cached = true;
    const int64_t now = esp_timer_get_time();
    if (now < next || !ready()) return cached;
    next = now + 2000000; /* every 2 s */
    const int status1 = read_reg(0x00);
    if (status1 >= 0) cached = (status1 & (1 << 5)) != 0;
    return cached;
}
