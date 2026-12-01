/*
 * Wi-Fi, network time and the WebSocket to the SmartBell server.
 * Callbacks run on other tasks, so everything goes through a queue and is
 * handed to the core from the main loop (net_poll).
 */
#include <stdlib.h>
#include <string.h>

#include "board_io.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "sb_core.h"

static const char *TAG = "net";

typedef enum { EV_CONNECTED, EV_DISCONNECTED, EV_MESSAGE } ev_type_t;
typedef struct {
    ev_type_t type;
    char *text; /* malloc'd, for EV_MESSAGE */
} net_event_t;

static QueueHandle_t queue;
static esp_websocket_client_handle_t ws;
static char *rx_buf;
static size_t rx_len;

#define RX_MAX (24 * 1024) /* config or one app (16 KB code) */

static void post(ev_type_t type, char *text) {
    net_event_t ev = {type, text};
    if (xQueueSend(queue, &ev, 0) != pdTRUE) free(text);
}

static void on_ws(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)base;
    esp_websocket_event_data_t *d = data;
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
        post(EV_CONNECTED, NULL);
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
        post(EV_DISCONNECTED, NULL);
        break;
    case WEBSOCKET_EVENT_DATA:
        if (d->op_code != 0x1 && d->op_code != 0x0) break; /* text and continuation only */
        if (d->payload_offset == 0) rx_len = 0;
        if (d->payload_len >= RX_MAX || rx_len + d->data_len >= RX_MAX) break;
        memcpy(rx_buf + rx_len, d->data_ptr, d->data_len);
        rx_len += d->data_len;
        if (d->payload_offset + d->data_len >= d->payload_len) {
            rx_buf[rx_len] = '\0';
            if (strcmp(rx_buf, "pong") != 0) post(EV_MESSAGE, strdup(rx_buf));
            rx_len = 0;
        }
        break;
    default:
        break;
    }
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        esp_wifi_connect(); /* keep trying; the clock works offline meanwhile */
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "online");
        if (ws && !esp_websocket_client_is_connected(ws)) esp_websocket_client_start(ws);
    }
}

void net_init(const char *device_id) {
    queue = xQueueCreate(16, sizeof(net_event_t));
    rx_buf = heap_caps_malloc(RX_MAX, MALLOC_CAP_SPIRAM);

    setenv("TZ", CONFIG_SMARTBELL_TZ, 1);
    tzset();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL));
    wifi_config_t wifi = {0};
    strncpy((char *)wifi.sta.ssid, CONFIG_SMARTBELL_WIFI_SSID, sizeof(wifi.sta.ssid) - 1);
    strncpy((char *)wifi.sta.password, CONFIG_SMARTBELL_WIFI_PASSWORD, sizeof(wifi.sta.password) - 1);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi));

    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_netif_sntp_init(&sntp);

    static char uri[200];
    snprintf(uri, sizeof(uri), "wss://%s/api/device/ws?id=%s", CONFIG_SMARTBELL_SERVER, device_id);
    const esp_websocket_client_config_t cfg = {
        .uri = uri,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .reconnect_timeout_ms = 5000,
        .network_timeout_ms = 15000,
        .ping_interval_sec = 25,
        .buffer_size = 2048,
        .task_stack = 6144,
    };
    ws = esp_websocket_client_init(&cfg);
    esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, on_ws, NULL);

    ESP_ERROR_CHECK(esp_wifi_start());
}

void net_send(const char *json) {
    if (ws && esp_websocket_client_is_connected(ws)) {
        esp_websocket_client_send_text(ws, json, (int)strlen(json), pdMS_TO_TICKS(1000));
    }
}

void net_poll(void) {
    net_event_t ev;
    while (xQueueReceive(queue, &ev, 0) == pdTRUE) {
        if (ev.type == EV_MESSAGE) {
            sb_core_net_message(ev.text);
            free(ev.text);
        } else {
            sb_core_net_state(ev.type == EV_CONNECTED);
        }
    }
}
