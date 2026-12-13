/*
 * Wi-Fi profiles on the clock: up to SB_MAX_WIFI names and passwords, and the
 * one that was chosen last. The clock never switches by itself.
 *
 * The list is stored in NVS encrypted with AES-256-GCM. The key never sits in
 * flash: it is computed by the chip's HMAC unit from a secret in eFuse that no
 * program can read. On the first start the clock writes a random secret into a
 * free eFuse key block (once, permanently). A copy of the flash alone is useless.
 */
#include <string.h>

#include "board_io.h"
#include "esp_efuse.h"
#include "esp_event.h"
#include "esp_hmac.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "mbedtls/gcm.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include "sb_hal.h"
#include "sdkconfig.h"

static const char *TAG = "wifi";

#define NS "sbwifi"
#define KEY_BLOB "list"
#define MAGIC 0x53425731u /* "SBW1" */
#define NONCE_LEN 12
#define TAG_LEN 16

typedef struct {
    uint32_t magic;
    int32_t active;
    int32_t count;
    char names[SB_MAX_WIFI][SB_WIFI_NAME_LEN];
    char pass[SB_MAX_WIFI][SB_WIFI_PASS_LEN];
} store_t;

static store_t W;
static uint8_t key[32];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static volatile sb_wifi_link_t link_state = SB_WIFI_OFF;
static volatile bool scanning;
static volatile bool radio_off; /* switched off to save power */
static sb_wifi_net_t found[SB_MAX_NETS];
static int found_count;

/* ---- Key: HMAC of a fixed label with the eFuse secret */

static bool key_from_efuse(void) {
#if CONFIG_SMARTBELL_WIFI_EFUSE
    esp_efuse_block_t block;
    if (!esp_efuse_find_purpose(ESP_EFUSE_KEY_PURPOSE_HMAC_UP, &block)) {
        block = esp_efuse_find_unused_key_block();
        if (block == EFUSE_BLK_KEY_MAX) {
            ESP_LOGE(TAG, "no free eFuse key block");
            return false;
        }
        uint8_t secret[32];
        esp_fill_random(secret, sizeof(secret));
        const esp_err_t err = esp_efuse_write_key(block, ESP_EFUSE_KEY_PURPOSE_HMAC_UP, secret, sizeof(secret));
        memset(secret, 0, sizeof(secret));
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "writing the eFuse key failed: %s", esp_err_to_name(err));
            return false;
        }
        ESP_LOGW(TAG, "wrote the Wi-Fi key into eFuse block %d (once, permanently)", (int)block);
    }
    static const char label[] = "smartbell-wifi-v1";
    return esp_hmac_calculate((hmac_key_id_t)(block - EFUSE_BLK_KEY0), label, sizeof(label) - 1, key) == ESP_OK;
#else
    return false;
#endif
}

/* Without eFuse the passwords are only obscured: the key comes from the chip's MAC. */
static void key_from_mac(void) {
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    mbedtls_sha256_update(&sha, (const unsigned char *)"smartbell-wifi-weak", 19);
    mbedtls_sha256_update(&sha, mac, sizeof(mac));
    mbedtls_sha256_finish(&sha, key);
    mbedtls_sha256_free(&sha);
}

/* ---- Storage */

static void save(void) {
    static uint8_t blob[NONCE_LEN + sizeof(store_t) + TAG_LEN];
    W.magic = MAGIC;
    esp_fill_random(blob, NONCE_LEN);
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (rc == 0) {
        rc = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, sizeof(store_t), blob, NONCE_LEN, NULL, 0,
                                       (const unsigned char *)&W, blob + NONCE_LEN, TAG_LEN,
                                       blob + NONCE_LEN + sizeof(store_t));
    }
    mbedtls_gcm_free(&gcm);
    nvs_handle_t h;
    if (rc != 0 || nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "cannot store the Wi-Fi list");
        return;
    }
    nvs_set_blob(h, KEY_BLOB, blob, sizeof(blob));
    nvs_commit(h);
    nvs_close(h);
}

static void load(void) {
    static uint8_t blob[NONCE_LEN + sizeof(store_t) + TAG_LEN];
    memset(&W, 0, sizeof(W));
    W.active = -1;
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = sizeof(blob);
    const esp_err_t err = nvs_get_blob(h, KEY_BLOB, blob, &len);
    nvs_close(h);
    if (err != ESP_OK || len != sizeof(blob)) return;
    store_t plain;
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (rc == 0) {
        rc = mbedtls_gcm_auth_decrypt(&gcm, sizeof(store_t), blob, NONCE_LEN, NULL, 0,
                                      blob + NONCE_LEN + sizeof(store_t), TAG_LEN, blob + NONCE_LEN,
                                      (unsigned char *)&plain);
    }
    mbedtls_gcm_free(&gcm);
    if (rc != 0 || plain.magic != MAGIC || plain.count < 0 || plain.count > SB_MAX_WIFI ||
        plain.active < -1 || plain.active >= plain.count) {
        ESP_LOGW(TAG, "stored Wi-Fi list unreadable, starting empty");
        memset(&plain, 0, sizeof(plain));
        return;
    }
    W = plain;
    memset(&plain, 0, sizeof(plain));
    for (int i = 0; i < W.count; i++) {
        W.names[i][SB_WIFI_NAME_LEN - 1] = '\0';
        W.pass[i][SB_WIFI_PASS_LEN - 1] = '\0';
    }
}

static int find(const char *name) {
    for (int i = 0; i < W.count; i++) if (strcmp(W.names[i], name) == 0) return i;
    return -1;
}

static bool put(const char *name, const char *password) {
    const size_t n = strlen(name), p = strlen(password);
    if (n == 0 || n >= SB_WIFI_NAME_LEN || p >= SB_WIFI_PASS_LEN) return false;
    int i = find(name);
    if (i < 0) {
        if (W.count >= SB_MAX_WIFI) return false;
        i = W.count++;
        strcpy(W.names[i], name);
    }
    strcpy(W.pass[i], password);
    return true;
}

/* Older firmware kept one Wi-Fi in plain text (namespace "sbnet"): move it over and erase it. */
static bool migrate_plain(void) {
    nvs_handle_t h;
    if (nvs_open("sbnet", NVS_READWRITE, &h) != ESP_OK) return false;
    char ssid[SB_WIFI_NAME_LEN] = "", pass[SB_WIFI_PASS_LEN] = "";
    size_t a = sizeof(ssid), b = sizeof(pass);
    bool moved = false;
    if (nvs_get_str(h, "ssid", ssid, &a) == ESP_OK && ssid[0]) {
        if (nvs_get_str(h, "pass", pass, &b) != ESP_OK) pass[0] = '\0';
        if (put(ssid, pass) && W.active < 0) W.active = find(ssid);
        moved = true;
    }
    nvs_erase_key(h, "ssid");
    nvs_erase_key(h, "pass");
    nvs_commit(h);
    nvs_close(h);
    memset(pass, 0, sizeof(pass));
    return moved;
}

/* ---- Connecting */

static void apply_active(void) {
    wifi_config_t cfg = {0};
    if (W.active >= 0) {
        strncpy((char *)cfg.sta.ssid, W.names[W.active], sizeof(cfg.sta.ssid));
        strncpy((char *)cfg.sta.password, W.pass[W.active], sizeof(cfg.sta.password) - 1);
    }
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    memset(&cfg, 0, sizeof(cfg));
}

static void collect_scan(void) {
    uint16_t n = 20;
    static wifi_ap_record_t recs[20];
    if (esp_wifi_scan_get_ap_records(&n, recs) != ESP_OK) n = 0;
    sb_wifi_net_t out[SB_MAX_NETS];
    int count = 0;
    for (int i = 0; i < n && count < SB_MAX_NETS; i++) { /* records come strongest first */
        const char *name = (const char *)recs[i].ssid;
        if (!name[0]) continue; /* hidden network */
        bool dup = false;
        for (int j = 0; j < count; j++) dup |= strcmp(out[j].name, name) == 0;
        if (dup) continue;
        strncpy(out[count].name, name, SB_WIFI_NAME_LEN - 1);
        out[count].name[SB_WIFI_NAME_LEN - 1] = '\0';
        out[count].rssi = recs[i].rssi;
        out[count].locked = recs[i].authmode != WIFI_AUTH_OPEN;
        count++;
    }
    taskENTER_CRITICAL(&lock);
    memcpy(found, out, sizeof(found));
    found_count = count;
    scanning = false;
    taskEXIT_CRITICAL(&lock);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        collect_scan();
        if (W.active >= 0 && link_state != SB_WIFI_CONNECTED) esp_wifi_connect();
    } else if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        link_state = W.active >= 0 && !radio_off ? SB_WIFI_CONNECTING : SB_WIFI_OFF;
        /* Keep trying; the clock works offline meanwhile. A scan pauses the attempts. */
        if (W.active >= 0 && !scanning && !radio_off) esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        link_state = SB_WIFI_CONNECTED;
    }
}

void wifi_board_start(void) {
    if (!key_from_efuse()) {
        ESP_LOGW(TAG, "no eFuse key: Wi-Fi passwords are only obscured on this clock");
        key_from_mac();
    }
    load();
    bool changed = migrate_plain();
    /* A USB build with a Wi-Fi in it (sdkconfig) adds it and uses it. */
    if (CONFIG_SMARTBELL_WIFI_SSID[0] && put(CONFIG_SMARTBELL_WIFI_SSID, CONFIG_SMARTBELL_WIFI_PASSWORD)) {
        W.active = find(CONFIG_SMARTBELL_WIFI_SSID);
        changed = true;
    }
    if (changed) save();
    ESP_LOGI(TAG, "%d Wi-Fi profiles, using '%s'", (int)W.count, W.active >= 0 ? W.names[W.active] : "(none)");

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    apply_active();
    ESP_ERROR_CHECK(esp_wifi_start());
}

/* ---- HAL, called from the main loop */

void sb_hal_wifi_list(sb_wifi_list_t *out) {
    out->count = (int)W.count;
    out->active = (int)W.active;
    out->link = W.active >= 0 ? link_state : SB_WIFI_OFF;
    memcpy(out->names, W.names, sizeof(out->names));
}

bool sb_hal_wifi_save(const char *name, const char *password) {
    if (!put(name, password)) return false;
    save();
    return true;
}

bool sb_hal_wifi_remove(const char *name) {
    const int i = find(name);
    if (i < 0) return false;
    const bool was_active = W.active == i;
    if (was_active) W.active = -1;
    else if (W.active > i) W.active--;
    for (int j = i; j < W.count - 1; j++) {
        memcpy(W.names[j], W.names[j + 1], SB_WIFI_NAME_LEN);
        memcpy(W.pass[j], W.pass[j + 1], SB_WIFI_PASS_LEN);
    }
    W.count--;
    memset(W.names[W.count], 0, SB_WIFI_NAME_LEN);
    memset(W.pass[W.count], 0, SB_WIFI_PASS_LEN);
    save();
    if (was_active) {
        esp_wifi_disconnect();
        apply_active();
        link_state = SB_WIFI_OFF;
    }
    return true;
}

bool sb_hal_wifi_use(const char *name) {
    const int i = find(name);
    if (i < 0) return false;
    W.active = i;
    save();
    esp_wifi_disconnect();
    apply_active();
    link_state = SB_WIFI_CONNECTING;
    if (!scanning) esp_wifi_connect();
    return true;
}

void sb_hal_wifi_scan(void) {
    taskENTER_CRITICAL(&lock);
    scanning = true;
    found_count = 0;
    taskEXIT_CRITICAL(&lock);
    /* A scan cannot run while the station is busy connecting. */
    if (link_state != SB_WIFI_CONNECTED) esp_wifi_disconnect();
    if (esp_wifi_scan_start(NULL, false) != ESP_OK) {
        ESP_LOGW(TAG, "scan did not start");
        taskENTER_CRITICAL(&lock);
        scanning = false;
        taskEXIT_CRITICAL(&lock);
        if (W.active >= 0 && link_state != SB_WIFI_CONNECTED) esp_wifi_connect();
    }
}

int sb_hal_wifi_scan_results(sb_wifi_net_t *out, int max) {
    taskENTER_CRITICAL(&lock);
    const bool busy = scanning;
    const int n = found_count < max ? found_count : max;
    if (!busy) memcpy(out, found, sizeof(sb_wifi_net_t) * (size_t)n);
    taskEXIT_CRITICAL(&lock);
    return busy ? -1 : n;
}

/* Power modes switch the radio off between syncs. Starting it again connects to the chosen profile. */
void wifi_board_power(bool on) {
    if (on == !radio_off) return;
    radio_off = !on;
    if (on) {
        ESP_LOGI(TAG, "radio on");
        esp_wifi_start();
    } else {
        ESP_LOGI(TAG, "radio off to save power");
        esp_wifi_stop();
        link_state = SB_WIFI_OFF;
    }
}
