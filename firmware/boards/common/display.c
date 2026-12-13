/* CO5300 AMOLED over QSPI, driven with the SH8601 driver (same command set). */
#include <stdlib.h>
#include "board.h"
#include "board_io.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_sh8601.h"
#include "esp_log.h"

static const char *TAG = "display";
static esp_lcd_panel_handle_t panel;
static esp_lcd_panel_io_handle_t panel_io;

#define BUF_LINES 40
#ifndef BOARD_ROTATE_180
#define BOARD_ROTATE_180 0
#endif

static const sh8601_lcd_init_cmd_t INIT_CMDS[] = {
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0}, /* RGB565 */
    {0x35, (uint8_t[]){0x00}, 1, 10},
    {0x53, (uint8_t[]){0x20}, 1, 10},
    {0x51, (uint8_t[]){0xFF}, 1, 10}, /* brightness */
    {0x63, (uint8_t[]){0xFF}, 1, 10},
    {0x11, (uint8_t[]){0x00}, 0, 80}, /* sleep out */
    {0x29, (uint8_t[]){0x00}, 0, 10}, /* display on */
};

static bool on_flush_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata, void *ctx) {
    (void)io;
    (void)edata;
    lv_display_flush_ready((lv_display_t *)ctx);
    return false;
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
    (void)disp;
    const uint32_t count = lv_area_get_size(area);
    lv_draw_sw_rgb565_swap(px, count); /* the panel wants big-endian */
#if BOARD_ROTATE_180
    /* Turned by 180 degrees: the area moves to the opposite corner and its pixels
     * run backwards. In place, so no second buffer in the scarce internal RAM. */
    uint16_t *p = (uint16_t *)px;
    for (uint32_t i = 0, j = count - 1; i < j; i++, j--) {
        const uint16_t t = p[i];
        p[i] = p[j];
        p[j] = t;
    }
    esp_lcd_panel_draw_bitmap(panel, LCD_WIDTH - 1 - area->x2, LCD_HEIGHT - 1 - area->y2, LCD_WIDTH - area->x1,
                              LCD_HEIGHT - area->y1, px);
#else
    esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px);
#endif
}

/* The CO5300 only accepts windows that start on even and end on odd pixels.
 * 466 - 1 is odd, so the 180 degree turn keeps that. */
static void round_area(lv_event_t *e) {
    lv_area_t *a = lv_event_get_invalidated_area(e);
    a->x1 &= ~1;
    a->y1 &= ~1;
    a->x2 |= 1;
    a->y2 |= 1;
}

lv_display_t *display_init(void) {
    const spi_bus_config_t bus = SH8601_PANEL_BUS_QSPI_CONFIG(PIN_LCD_CLK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2,
                                                               PIN_LCD_D3, LCD_WIDTH * BUF_LINES * 2);
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    lv_display_t *disp = lv_display_create(LCD_WIDTH, LCD_HEIGHT);

    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_io_spi_config_t io_cfg = SH8601_PANEL_IO_QSPI_CONFIG(PIN_LCD_CS, on_flush_done, disp);
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io));

    sh8601_vendor_config_t vendor = {
        .init_cmds = INIT_CMDS,
        .init_cmds_size = sizeof(INIT_CMDS) / sizeof(INIT_CMDS[0]),
        .flags = {.use_qspi_interface = 1},
    };
    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_sh8601(io, &panel_cfg, &panel));
    panel_io = io;
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel, LCD_X_GAP, LCD_Y_GAP));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

    const size_t size = LCD_WIDTH * BUF_LINES * sizeof(uint16_t);
    void *buf1 = heap_caps_malloc(size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *buf2 = heap_caps_malloc(size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(buf1 && buf2);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, buf1, buf2, size, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush);
    lv_display_add_event_cb(disp, round_area, LV_EVENT_INVALIDATE_AREA, NULL);
    ESP_LOGI(TAG, "display ready");
    return disp;
}

/* Brightness is register 0x51. Over QSPI the command goes out as opcode 0x02 with
 * the register in bits 8..15, like the SH8601 driver does for its own commands. */
void display_brightness(int percent) {
    if (!panel_io) return;
    static bool off;
    if (percent <= 0) { /* switched off with the power key */
        if (!off) esp_lcd_panel_disp_on_off(panel, false);
        off = true;
        return;
    }
    if (off) {
        esp_lcd_panel_disp_on_off(panel, true);
        off = false;
    }
    if (percent > 100) percent = 100;
    const uint8_t value = (uint8_t)(percent * 255 / 100);
    esp_lcd_panel_io_tx_param(panel_io, (0x02 << 24) | (0x51 << 8), &value, 1);
}

/* LVGL objects live in PSRAM. Through plain malloc they took the internal RAM that the
 * Wi-Fi driver needs for its DMA buffers, and with the battery screen it ran out
 * (esp_wifi_init: ESP_ERR_NO_MEM). Display buffers stay internal (display_init).
 * Selected with CONFIG_LV_USE_CUSTOM_MALLOC; LVGL calls these functions. */
void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes) {
    (void)mem;
    (void)bytes;
    return NULL;
}
void lv_mem_remove_pool(lv_mem_pool_t pool) { (void)pool; }
void *lv_malloc_core(size_t size) {
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(size);
}
void *lv_realloc_core(void *p, size_t new_size) {
    void *q = heap_caps_realloc(p, new_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return q ? q : realloc(p, new_size);
}
void lv_free_core(void *p) { free(p); }
void lv_mem_monitor_core(lv_mem_monitor_t *mon) { (void)mon; }
lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }
