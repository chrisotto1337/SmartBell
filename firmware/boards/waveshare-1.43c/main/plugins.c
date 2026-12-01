/*
 * Plugins on the board: downloaded over https into the "plugins" flash
 * partition (four slots), checked against the maintainer's public key, and
 * run with Espressif's ELF loader from PSRAM.
 *
 * The signature covers "smartbell-plugin-v1\n<name>\n<version>\n<arch>\n<sha256>",
 * so a valid file cannot be passed off as another plugin or another version.
 * It is checked twice: before a download is stored and before it is loaded.
 */
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_elf.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/bignum.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/sha256.h"
#include "sb_hal.h"
#include "sb_plugin.h"

#ifndef SB_PLUGIN_PUBLIC_KEY
#define SB_PLUGIN_PUBLIC_KEY ""
#endif

#define ARCH "xtensa"
#define SLOTS 4
#define SLOT_SIZE 0x1C000
#define HEADER_SIZE 0x1000
#define MAX_PLUGIN (SLOT_SIZE - HEADER_SIZE)
#define MAGIC 0x53425031u /* "SBP1" */

static const char *TAG = "plugins";

typedef struct {
    uint32_t magic;
    uint32_t size;
    char name[SB_PLUGIN_NAME_LEN];
    char version[SB_PLUGIN_VERSION_LEN];
    char sha256[SB_PLUGIN_SHA_LEN];
    char signature[SB_PLUGIN_SIG_LEN];
} slot_header_t;

static const esp_partition_t *part;
static SemaphoreHandle_t lock;
static TaskHandle_t worker;
static sb_plugin_ref_t wanted[SB_MAX_PLUGINS];
static int wanted_count;
static struct {
    char name[SB_PLUGIN_NAME_LEN];
    esp_elf_t elf;
    bool used;
} loaded[SB_MAX_PLUGINS];

/* ---- Signature */

static int hex_value(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static bool from_hex(const char *hex, uint8_t *out, size_t len) {
    if (strlen(hex) != len * 2) return false;
    for (size_t i = 0; i < len; i++) {
        const int hi = hex_value(hex[i * 2]), lo = hex_value(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

static void to_hex(const uint8_t *in, size_t len, char *out) {
    static const char HEX[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out[i * 2] = HEX[in[i] >> 4];
        out[i * 2 + 1] = HEX[in[i] & 15];
    }
    out[len * 2] = '\0';
}

static bool signature_ok(const char *name, const char *version, const char *sha256, const char *signature) {
    uint8_t key[65], sig[64], hash[32];
    if (!from_hex(SB_PLUGIN_PUBLIC_KEY, key, sizeof(key)) || !from_hex(signature, sig, sizeof(sig))) return false;
    char message[200];
    const int n = snprintf(message, sizeof(message), "smartbell-plugin-v1\n%s\n%s\n%s\n%s", name, version, ARCH, sha256);
    if (n <= 0 || n >= (int)sizeof(message)) return false;
    mbedtls_sha256((const uint8_t *)message, (size_t)n, hash, 0);

    mbedtls_ecp_group group;
    mbedtls_ecp_point q;
    mbedtls_mpi r, s;
    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    const bool ok = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
                    mbedtls_ecp_point_read_binary(&group, &q, key, sizeof(key)) == 0 &&
                    mbedtls_mpi_read_binary(&r, sig, 32) == 0 && mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0 &&
                    mbedtls_ecdsa_verify(&group, hash, sizeof(hash), &q, &r, &s) == 0;
    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    mbedtls_ecp_point_free(&q);
    mbedtls_ecp_group_free(&group);
    return ok;
}

/* ---- Slots in flash */

static bool read_header(int slot, slot_header_t *h) {
    return esp_partition_read(part, (size_t)slot * SLOT_SIZE, h, sizeof(*h)) == ESP_OK && h->magic == MAGIC &&
           h->size > 0 && h->size <= MAX_PLUGIN && memchr(h->name, 0, sizeof(h->name)) &&
           memchr(h->version, 0, sizeof(h->version)) && memchr(h->sha256, 0, sizeof(h->sha256)) &&
           memchr(h->signature, 0, sizeof(h->signature));
}

static int find_slot(const sb_plugin_ref_t *ref, slot_header_t *h) {
    for (int i = 0; i < SLOTS; i++) {
        if (read_header(i, h) && strcmp(h->name, ref->name) == 0 && strcmp(h->version, ref->version) == 0 &&
            strcmp(h->sha256, ref->sha256) == 0) {
            return i;
        }
    }
    return -1;
}

static bool slot_sha(int slot, uint32_t size, char out[65]) {
    static uint8_t chunk[1024];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    bool ok = true;
    for (uint32_t off = 0; ok && off < size; off += sizeof(chunk)) {
        const uint32_t n = size - off < sizeof(chunk) ? size - off : sizeof(chunk);
        ok = esp_partition_read(part, (size_t)slot * SLOT_SIZE + HEADER_SIZE + off, chunk, n) == ESP_OK;
        if (ok) mbedtls_sha256_update(&ctx, chunk, n);
    }
    uint8_t hash[32];
    mbedtls_sha256_finish(&ctx, hash);
    mbedtls_sha256_free(&ctx);
    to_hex(hash, sizeof(hash), out);
    return ok;
}

/* ---- Downloads */

static uint8_t *download(const char *url, uint32_t *size) {
    uint8_t *buf = heap_caps_malloc(MAX_PLUGIN, MALLOC_CAP_SPIRAM);
    if (!buf) return NULL;
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 20000,
        .max_redirection_count = 5, /* GitHub release files redirect */
    };
    esp_http_client_handle_t http = esp_http_client_init(&cfg);
    int total = 0;
    bool ok = false;
    for (int redirects = 0; redirects < 5; redirects++) {
        if (esp_http_client_open(http, 0) != ESP_OK) break;
        esp_http_client_fetch_headers(http);
        const int status = esp_http_client_get_status_code(http);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            esp_http_client_set_redirection(http);
            esp_http_client_close(http);
            continue;
        }
        if (status != 200) break;
        for (;;) {
            const int n = esp_http_client_read(http, (char *)buf + total, MAX_PLUGIN - total);
            if (n < 0) break;
            if (n == 0) {
                ok = esp_http_client_is_complete_data_received(http);
                break;
            }
            total += n;
            if (total >= MAX_PLUGIN) break; /* too big */
        }
        break;
    }
    esp_http_client_cleanup(http);
    if (!ok || total == 0 || total >= MAX_PLUGIN) {
        heap_caps_free(buf);
        return NULL;
    }
    *size = (uint32_t)total;
    return buf;
}

static bool is_wanted(const slot_header_t *h) {
    for (int i = 0; i < wanted_count; i++) {
        if (strcmp(h->name, wanted[i].name) == 0 && strcmp(h->version, wanted[i].version) == 0 &&
            strcmp(h->sha256, wanted[i].sha256) == 0) {
            return true;
        }
    }
    return false;
}

static void store(const sb_plugin_ref_t *ref, const uint8_t *data, uint32_t size) {
    int slot = -1;
    slot_header_t h;
    for (int i = 0; i < SLOTS && slot < 0; i++) {
        if (!read_header(i, &h) || !is_wanted(&h)) slot = i;
    }
    if (slot < 0) {
        ESP_LOGW(TAG, "no free slot for %s", ref->name);
        return;
    }
    const size_t base = (size_t)slot * SLOT_SIZE;
    if (esp_partition_erase_range(part, base, SLOT_SIZE) != ESP_OK ||
        esp_partition_write(part, base + HEADER_SIZE, data, size) != ESP_OK) {
        return;
    }
    slot_header_t header = {.magic = MAGIC, .size = size};
    snprintf(header.name, sizeof(header.name), "%s", ref->name);
    snprintf(header.version, sizeof(header.version), "%s", ref->version);
    snprintf(header.sha256, sizeof(header.sha256), "%s", ref->sha256);
    snprintf(header.signature, sizeof(header.signature), "%s", ref->signature);
    esp_partition_write(part, base, &header, sizeof(header)); /* the header last: a half write stays invalid */
    ESP_LOGI(TAG, "stored %s %s in slot %d", ref->name, ref->version, slot);
}

static void sync_task(void *arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10 * 60 * 1000)); /* also retry failed downloads now and then */
        xSemaphoreTake(lock, portMAX_DELAY);
        sb_plugin_ref_t list[SB_MAX_PLUGINS];
        const int count = wanted_count;
        memcpy(list, wanted, sizeof(list));
        slot_header_t h;
        for (int i = 0; i < SLOTS; i++) { /* forget plugins that are no longer approved */
            if (read_header(i, &h) && !is_wanted(&h)) esp_partition_erase_range(part, (size_t)i * SLOT_SIZE, HEADER_SIZE);
        }
        xSemaphoreGive(lock);

        for (int i = 0; i < count; i++) {
            xSemaphoreTake(lock, portMAX_DELAY);
            const bool present = find_slot(&list[i], &h) >= 0;
            xSemaphoreGive(lock);
            if (present) continue;
            if (!signature_ok(list[i].name, list[i].version, list[i].sha256, list[i].signature)) {
                ESP_LOGW(TAG, "%s: signature does not match, not downloading", list[i].name);
                continue;
            }
            uint32_t size = 0;
            uint8_t *data = download(list[i].url, &size);
            if (!data) {
                ESP_LOGW(TAG, "%s: download failed", list[i].name);
                continue;
            }
            uint8_t hash[32];
            char hex[65];
            mbedtls_sha256(data, size, hash, 0);
            to_hex(hash, sizeof(hash), hex);
            if (strcmp(hex, list[i].sha256) == 0) {
                xSemaphoreTake(lock, portMAX_DELAY);
                store(&list[i], data, size);
                xSemaphoreGive(lock);
            } else {
                ESP_LOGW(TAG, "%s: file does not match its checksum", list[i].name);
            }
            heap_caps_free(data);
        }
    }
}

/* ---- HAL */

static bool ready(void) {
    if (part) return true;
    part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "plugins");
    if (!part) return false;
    lock = xSemaphoreCreateMutex();
    xTaskCreate(sync_task, "plugins", 8192, NULL, 2, &worker);
    return true;
}

void sb_hal_plugins_sync(const sb_plugin_ref_t *refs, int count) {
    if (SB_PLUGIN_PUBLIC_KEY[0] == '\0' || !ready()) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    wanted_count = count < SB_MAX_PLUGINS ? count : SB_MAX_PLUGINS;
    memcpy(wanted, refs, sizeof(sb_plugin_ref_t) * (size_t)wanted_count);
    xSemaphoreGive(lock);
    xTaskNotifyGive(worker);
}

typedef struct {
    int slot;
    uint32_t size;
} slot_source_t;

static size_t src_size(void *ctx) {
    return ((slot_source_t *)ctx)->size;
}

static int src_read(void *ctx, size_t off, void *buf, size_t len) {
    const slot_source_t *s = ctx;
    if (off + len > s->size) return -1;
    return esp_partition_read(part, (size_t)s->slot * SLOT_SIZE + HEADER_SIZE + off, buf, len) == ESP_OK ? 0 : -1;
}

bool sb_hal_plugin_load(const sb_plugin_ref_t *ref, const struct sb_plugin_api *api, char *err, size_t len) {
    if (SB_PLUGIN_PUBLIC_KEY[0] == '\0') {
        snprintf(err, len, "no plugin key in this firmware");
        return false;
    }
    if (!ready()) {
        snprintf(err, len, "no plugin partition");
        return false;
    }
    int free_entry = -1;
    for (int i = 0; i < SB_MAX_PLUGINS; i++) {
        if (loaded[i].used && strcmp(loaded[i].name, ref->name) == 0) {
            snprintf(err, len, "already loaded");
            return false;
        }
        if (!loaded[i].used && free_entry < 0) free_entry = i;
    }
    if (free_entry < 0) {
        snprintf(err, len, "too many plugins");
        return false;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    slot_header_t h;
    const int slot = find_slot(ref, &h);
    char sha[65];
    bool ok = slot >= 0 && slot_sha(slot, h.size, sha) && strcmp(sha, h.sha256) == 0 &&
              signature_ok(h.name, h.version, h.sha256, h.signature);
    if (!ok) {
        xSemaphoreGive(lock);
        snprintf(err, len, slot < 0 ? "not downloaded yet" : "signature check failed");
        return false;
    }
    esp_elf_t *elf = &loaded[free_entry].elf;
    slot_source_t ctx = {slot, h.size};
    const elf_source_t src = {.size = src_size, .read = src_read, .close = NULL, .ctx = &ctx};
    esp_elf_init(elf);
    const int rc = esp_elf_relocate_source(elf, &src);
    xSemaphoreGive(lock);
    if (rc != 0) {
        esp_elf_deinit(elf);
        snprintf(err, len, "ELF does not load (%d)", rc);
        return false;
    }
    loaded[free_entry].used = true;
    snprintf(loaded[free_entry].name, sizeof(loaded[free_entry].name), "%s", ref->name);
    char *argv[] = {(char *)api, NULL};
    ESP_LOGI(TAG, "starting %s %s", ref->name, ref->version);
    esp_elf_request(elf, 0, 1, argv);
    return true;
}

void sb_hal_plugin_unload(const char *name) {
    for (int i = 0; i < SB_MAX_PLUGINS; i++) {
        if (loaded[i].used && strcmp(loaded[i].name, name) == 0) {
            esp_elf_deinit(&loaded[i].elf);
            loaded[i].used = false;
        }
    }
}
