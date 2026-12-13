/*
 * Setting up Wi-Fi with a phone. The clock opens a hotspot "SmartBell-XXXX"
 * with a random 8-digit password shown on the display (and as a QR code).
 * Every name the phone looks up resolves to the clock, so the phone opens the
 * setup page by itself (captive portal). The page lists the networks nearby;
 * what the phone sends is stored like any other profile (wifi.c, encrypted).
 *
 * The hotspot only runs while its screen is open on the clock.
 */
#include <stdio.h>
#include <string.h>

#include "board_io.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "sb_hal.h"

static const char *TAG = "phone";

#define AP_IP "192.168.4.1"
#define BODY_MAX 512
#define APPLY_AFTER_MS 2000 /* let the page answer before the clock switches networks */

static esp_netif_t *ap_netif;
static httpd_handle_t http;
static TaskHandle_t dns_task;
static volatile bool dns_run;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static volatile sb_phone_t state = SB_PHONE_OFF;
static sb_locale_t lang;
static char pending_name[SB_WIFI_NAME_LEN], pending_pass[SB_WIFI_PASS_LEN];
static volatile bool pending;
static int64_t pending_at;

/* ---- DNS: every A question gets the clock's address, everything else an empty answer */

static void dns_loop(void *arg) {
    (void)arg;
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "DNS socket failed");
        if (sock >= 0) close(sock);
        dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    const struct timeval tv = {.tv_sec = 0, .tv_usec = 300000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    uint8_t buf[512];
    while (dns_run) {
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        const int n = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&from, &from_len);
        if (n < 12) continue;
        if ((buf[2] & 0x80) || buf[4] != 0 || buf[5] != 1) continue; /* only questions with one entry */
        int q = 12; /* skip the name */
        while (q < n && buf[q] != 0) q += buf[q] + 1;
        if (q + 5 > n) continue;
        const uint16_t qtype = (uint16_t)(buf[q + 1] << 8 | buf[q + 2]);
        int len = q + 5;
        buf[2] = 0x81; /* response, recursion desired */
        buf[3] = 0x80; /* recursion available, no error */
        buf[6] = 0;
        buf[7] = qtype == 1 ? 1 : 0; /* one answer for A */
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        if (qtype == 1) {
            const uint8_t answer[] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
            memcpy(buf + len, answer, sizeof(answer));
            len += sizeof(answer);
        }
        sendto(sock, buf, len, 0, (struct sockaddr *)&from, from_len);
    }
    close(sock);
    dns_task = NULL;
    vTaskDelete(NULL);
}

/* ---- The page */

static const char *T(const char *de, const char *en) { return lang == SB_LOCALE_EN ? en : de; }

static void html_escape(const char *in, char *out, size_t size) {
    size_t o = 0;
    for (; *in && o + 7 < size; in++) {
        const char *r = *in == '<' ? "&lt;" : *in == '>' ? "&gt;" : *in == '&' ? "&amp;" : *in == '"' ? "&quot;" : NULL;
        if (r) {
            o += (size_t)snprintf(out + o, size - o, "%s", r);
        } else {
            out[o++] = *in;
        }
    }
    out[o] = '\0';
}

static const char *STYLE =
    "<meta name=viewport content='width=device-width,initial-scale=1'><style>"
    "body{font-family:-apple-system,system-ui,sans-serif;background:#141a3a;color:#eef1fb;margin:0;padding:24px;max-width:420px}"
    "h1{font-size:24px}label{display:block;margin:18px 0 6px;color:#9aa3c7}"
    "select,input{width:100%;box-sizing:border-box;font-size:18px;padding:12px;border-radius:12px;border:1px solid #2e3870;"
    "background:#1e2652;color:#eef1fb}button{margin-top:24px;width:100%;font-size:18px;padding:14px;border:0;"
    "border-radius:999px;background:#ffb547;color:#2b1a00;font-weight:600}p{color:#9aa3c7}</style>";

static esp_err_t send_page(httpd_req_t *req, const char *body) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(req, "<!doctype html><html><head><meta charset=utf-8><title>SmartBell</title>");
    httpd_resp_sendstr_chunk(req, STYLE);
    httpd_resp_sendstr_chunk(req, "</head><body>");
    httpd_resp_sendstr_chunk(req, body);
    httpd_resp_sendstr_chunk(req, "</body></html>");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t on_root(httpd_req_t *req) {
    if (state == SB_PHONE_WAITING) state = SB_PHONE_JOINED;
    sb_wifi_net_t nets[SB_MAX_NETS];
    const int n = sb_hal_wifi_scan_results(nets, SB_MAX_NETS);
    static char body[3072];
    size_t o = (size_t)snprintf(body, sizeof(body),
                                "<h1>%s</h1><form method=post action=/join><label for=s>%s</label><select id=s name=ssid>",
                                T("WLAN für den Wecker", "Wi-Fi for the clock"), T("Netz", "Network"));
    for (int i = 0; i < n && o < sizeof(body) - 200; i++) {
        char name[SB_WIFI_NAME_LEN * 6];
        html_escape(nets[i].name, name, sizeof(name));
        o += (size_t)snprintf(body + o, sizeof(body) - o, "<option value=\"%s\">%s</option>", name, name);
    }
    o += (size_t)snprintf(body + o, sizeof(body) - o,
                          "<option value=''>%s</option></select>"
                          "<label for=o>%s</label><input id=o name=other maxlength=32 autocapitalize=off autocomplete=off>"
                          "<label for=p>%s</label><input id=p name=password type=password maxlength=64 autocomplete=off>"
                          "<button>%s</button></form><p>%s</p>",
                          T("Anderes Netz …", "Other network …"), T("Anderes Netz (Name)", "Other network (name)"),
                          T("Passwort", "Password"), T("Verbinden", "Connect"),
                          n < 0 ? T("Der Wecker sucht noch Netze. Seite gleich neu laden.",
                                    "The clock is still looking for networks. Reload the page in a moment.")
                                : T("Der Wecker kann nur 2,4-GHz-WLAN.", "The clock works with 2.4 GHz Wi-Fi only."));
    return send_page(req, body);
}

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Reads one field of a form body (application/x-www-form-urlencoded) into out. */
static bool form_field(const char *body, const char *key, char *out, size_t size) {
    const size_t klen = strlen(key);
    for (const char *p = body; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
        if (strncmp(p, key, klen) != 0 || p[klen] != '=') continue;
        size_t o = 0;
        for (const char *v = p + klen + 1; *v && *v != '&'; v++) {
            if (o + 1 >= size) return false;
            if (*v == '+') {
                out[o++] = ' ';
            } else if (*v == '%' && hex(v[1]) >= 0 && hex(v[2]) >= 0) {
                out[o++] = (char)(hex(v[1]) << 4 | hex(v[2]));
                v += 2;
            } else {
                out[o++] = *v;
            }
        }
        out[o] = '\0';
        return true;
    }
    out[0] = '\0';
    return true;
}

static esp_err_t on_join(httpd_req_t *req) {
    char body[BODY_MAX + 1];
    if (req->content_len > BODY_MAX) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "too long");
    int got = 0;
    while (got < (int)req->content_len) {
        const int r = httpd_req_recv(req, body + got, req->content_len - got);
        if (r <= 0) return ESP_FAIL;
        got += r;
    }
    body[got] = '\0';
    char ssid[SB_WIFI_NAME_LEN], other[SB_WIFI_NAME_LEN], pass[SB_WIFI_PASS_LEN];
    const bool ok = form_field(body, "ssid", ssid, sizeof(ssid)) && form_field(body, "other", other, sizeof(other)) &&
                    form_field(body, "password", pass, sizeof(pass));
    memset(body, 0, sizeof(body));
    const char *name = other[0] ? other : ssid;
    const size_t plen = strlen(pass);
    if (!ok || !name[0] || (plen > 0 && plen < 8)) {
        memset(pass, 0, sizeof(pass));
        return send_page(req, lang == SB_LOCALE_EN
                                  ? "<h1>Please check</h1><p>Choose a network. The password needs at least 8 characters, "
                                    "or none for an open network.</p><p><a href=/ style='color:#ffb547'>Back</a></p>"
                                  : "<h1>Bitte prüfen</h1><p>Wähle ein Netz. Das Passwort braucht mindestens 8 Zeichen, "
                                    "bei einem offenen Netz keins.</p><p><a href=/ style='color:#ffb547'>Zurück</a></p>");
    }
    taskENTER_CRITICAL(&lock);
    snprintf(pending_name, sizeof(pending_name), "%s", name);
    snprintf(pending_pass, sizeof(pending_pass), "%s", pass);
    pending = true;
    pending_at = esp_log_timestamp();
    taskEXIT_CRITICAL(&lock);
    memset(pass, 0, sizeof(pass));
    char safe[SB_WIFI_NAME_LEN * 6], page[400];
    html_escape(name, safe, sizeof(safe));
    snprintf(page, sizeof(page),
             lang == SB_LOCALE_EN ? "<h1>Saved</h1><p>The clock now connects to <b>%s</b>. You can close this page.</p>"
                                  : "<h1>Gespeichert</h1><p>Der Wecker verbindet sich jetzt mit <b>%s</b>. Du kannst "
                                    "diese Seite schließen.</p>",
             safe);
    return send_page(req, page);
}

/* Everything else (also the phone's captive portal checks) goes to the page. */
static esp_err_t on_other(httpd_req_t *req, httpd_err_code_t err) {
    (void)err;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" AP_IP "/");
    return httpd_resp_sendstr(req, "SmartBell"); /* iOS wants a body to show the page */
}

static void on_ap_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)base;
    (void)data;
    if (id == WIFI_EVENT_AP_STACONNECTED && state == SB_PHONE_WAITING) state = SB_PHONE_JOINED;
}

/* ---- HAL */

bool sb_hal_wifi_phone_start(sb_locale_t locale, char name[SB_WIFI_NAME_LEN], char code[SB_PHONE_CODE_LEN]) {
    if (state != SB_PHONE_OFF) sb_hal_wifi_phone_stop();
    lang = locale;
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(name, SB_WIFI_NAME_LEN, "SmartBell-%02X%02X", mac[4], mac[5]);
    snprintf(code, SB_PHONE_CODE_LEN, "%08lu", (unsigned long)(esp_random() % 100000000UL));

    if (!ap_netif) {
        ap_netif = esp_netif_create_default_wifi_ap();
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED, on_ap_event, NULL);
    }
    wifi_config_t ap = {.ap = {.max_connection = 2, .authmode = WIFI_AUTH_WPA2_PSK, .channel = 1}};
    snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", name);
    ap.ap.ssid_len = (uint8_t)strlen(name);
    snprintf((char *)ap.ap.password, sizeof(ap.ap.password), "%s", code);
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK || esp_wifi_set_config(WIFI_IF_AP, &ap) != ESP_OK) {
        ESP_LOGE(TAG, "hotspot did not start");
        esp_wifi_set_mode(WIFI_MODE_STA);
        return false;
    }
    sb_hal_wifi_scan(); /* the page lists the networks nearby */

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_open_sockets = 4;
    cfg.lru_purge_enable = true;
    cfg.stack_size = 6144;
    if (httpd_start(&http, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "web server did not start");
        esp_wifi_set_mode(WIFI_MODE_STA);
        return false;
    }
    static const httpd_uri_t root = {.uri = "/", .method = HTTP_GET, .handler = on_root};
    static const httpd_uri_t join = {.uri = "/join", .method = HTTP_POST, .handler = on_join};
    httpd_register_uri_handler(http, &root);
    httpd_register_uri_handler(http, &join);
    httpd_register_err_handler(http, HTTPD_404_NOT_FOUND, on_other);
    esp_log_level_set("httpd_uri", ESP_LOG_ERROR);
    esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
    esp_log_level_set("httpd_parse", ESP_LOG_ERROR);

    dns_run = true;
    xTaskCreate(dns_loop, "dns", 3072, NULL, 4, &dns_task);
    pending = false;
    state = SB_PHONE_WAITING;
    ESP_LOGI(TAG, "hotspot %s open", name);
    return true;
}

void sb_hal_wifi_phone_stop(void) {
    dns_run = false;
    if (http) {
        httpd_stop(http);
        http = NULL;
    }
    for (int i = 0; i < 10 && dns_task; i++) vTaskDelay(pdMS_TO_TICKS(100));
    if (state != SB_PHONE_OFF) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        ESP_LOGI(TAG, "hotspot closed");
    }
    taskENTER_CRITICAL(&lock);
    memset(pending_pass, 0, sizeof(pending_pass));
    pending = false;
    taskEXIT_CRITICAL(&lock);
    state = SB_PHONE_OFF;
}

sb_phone_t sb_hal_wifi_phone_poll(char saved[SB_WIFI_NAME_LEN]) {
    if (state == SB_PHONE_OFF || !pending || esp_log_timestamp() - pending_at < APPLY_AFTER_MS) return state;
    char name[SB_WIFI_NAME_LEN], pass[SB_WIFI_PASS_LEN];
    taskENTER_CRITICAL(&lock);
    memcpy(name, pending_name, sizeof(name));
    memcpy(pass, pending_pass, sizeof(pass));
    memset(pending_pass, 0, sizeof(pending_pass));
    pending = false;
    taskEXIT_CRITICAL(&lock);
    const bool ok = sb_hal_wifi_save(name, pass) && sb_hal_wifi_use(name);
    memset(pass, 0, sizeof(pass));
    if (!ok) return state; /* the list is full: the phone can try again after deleting one on the clock */
    snprintf(saved, SB_WIFI_NAME_LEN, "%s", name);
    state = SB_PHONE_SAVED;
    return state;
}
