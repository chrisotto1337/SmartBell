/*
 * Battery through the AXP2101 power chip on I2C (registers as in XPowersLib):
 * 0x00 bit 3 battery present, 0x01 bits 6..5 = 01 charging, 0xA4 charge in
 * percent from its fuel gauge. Only the gauge and battery detection are
 * switched on; the power rails stay as the board sets them.
 */
#include "board.h"
#include "board_io.h"
#include "esp_log.h"

static const char *TAG = "battery";
static i2c_master_dev_handle_t pmu;
static bool tried;

static int read_reg(uint8_t reg) {
    uint8_t v = 0;
    return i2c_master_transmit_receive(pmu, &reg, 1, &v, 1, 20) == ESP_OK ? v : -1;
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
