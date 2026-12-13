/*
 * Talking to Claude on the board: records while the button is held, sends a
 * WAV file to the server, shows the answer and plays it if the server sent
 * speech (16 kHz WAV). Runs in its own task, so the clock never waits; the
 * result reaches the core from the main loop through voice_poll().
 */
#include <string.h>

#include "board_io.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "sb_core.h"
#include "sb_hal.h"

#define RATE 16000
#define MAX_SAMPLES (RATE * SB_VOICE_MAX_MS / 1000)
#define MAX_REPLY (512 * 1024) /* JSON with up to ~15 s of speech */

static const char *TAG = "voice";

enum { V_IDLE, V_RECORD, V_SEND, V_PLAY };
static volatile int state;
static volatile bool cancelled;
static TaskHandle_t task;
static int16_t *samples;
static int recorded;
static sb_voice_request_t request;
static char req_device[40], req_secret[72];

/* The finished answer, handed over in voice_poll(). */
static SemaphoreHandle_t lock;
static bool result_ready;
static uint32_t result_id;
static bool result_ok;
static char result_heard[160], result_reply[SB_TALK_TEXT_LEN];
static int16_t *speech;
static size_t speech_samples;
static int16_t *playing_pcm; /* owned by the voice task while it speaks */
static size_t playing_samples;

static void put_le(uint8_t *p, uint32_t v, int n) {
    for (int i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

/* A WAV header in front of the samples (the buffer has 44 bytes reserved). */
static uint8_t *wav(size_t *len) {
    uint8_t *h = (uint8_t *)samples - 44;
    const uint32_t data = (uint32_t)recorded * 2;
    memcpy(h, "RIFF", 4);
    put_le(h + 4, 36 + data, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    put_le(h + 16, 16, 4);
    put_le(h + 20, 1, 2);
    put_le(h + 22, 1, 2);
    put_le(h + 24, RATE, 4);
    put_le(h + 28, RATE * 2, 4);
    put_le(h + 32, 2, 2);
    put_le(h + 34, 16, 2);
    memcpy(h + 36, "data", 4);
    put_le(h + 40, data, 4);
    *len = 44 + data;
    return h;
}

static void finish(bool ok, const char *heard, const char *reply) {
    xSemaphoreTake(lock, portMAX_DELAY);
    result_ready = !cancelled;
    result_id = request.id;
    result_ok = ok;
    snprintf(result_heard, sizeof(result_heard), "%s", heard ? heard : "");
    snprintf(result_reply, sizeof(result_reply), "%s", reply ? reply : "");
    xSemaphoreGive(lock);
}

/* Takes 16 kHz mono PCM out of a WAV file the server sent. */
static void keep_speech(const uint8_t *data, size_t len) {
    if (len < 44 || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) return;
    const uint32_t rate = data[24] | data[25] << 8 | data[26] << 16 | (uint32_t)data[27] << 24;
    if (rate != RATE || data[22] != 1 || data[34] != 16) return;
    speech_samples = (len - 44) / 2;
    speech = heap_caps_malloc(speech_samples * 2, MALLOC_CAP_SPIRAM);
    if (speech) memcpy(speech, data + 44, speech_samples * 2);
}

static void upload(void) {
    size_t len;
    const uint8_t *body = wav(&len);
    char url[260];
    snprintf(url, sizeof(url), "https://%s/api/device/voice?local=%s&locale=%s&speech=wav16", CONFIG_SMARTBELL_SERVER,
             request.local_time, request.locale == SB_LOCALE_EN ? "en" : "de");
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 25000,
    };
    esp_http_client_handle_t http = esp_http_client_init(&cfg);
    esp_http_client_set_header(http, "content-type", "audio/wav");
    esp_http_client_set_header(http, "x-device-id", req_device);
    esp_http_client_set_header(http, "x-device-secret", req_secret);
    char *reply = heap_caps_malloc(MAX_REPLY + 1, MALLOC_CAP_SPIRAM);
    int total = 0;
    bool ok = false;
    if (reply && esp_http_client_open(http, (int)len) == ESP_OK &&
        esp_http_client_write(http, (const char *)body, (int)len) == (int)len) {
        esp_http_client_fetch_headers(http);
        if (esp_http_client_get_status_code(http) == 200) {
            int n;
            while (!cancelled && (n = esp_http_client_read(http, reply + total, MAX_REPLY - total)) > 0) total += n;
            ok = total > 0 && total < MAX_REPLY;
        }
    }
    esp_http_client_cleanup(http);
    if (!ok || cancelled) {
        heap_caps_free(reply);
        finish(false, NULL, NULL);
        return;
    }
    reply[total] = '\0';
    cJSON *json = cJSON_Parse(reply);
    const cJSON *heard = cJSON_GetObjectItemCaseSensitive(json, "heard");
    const cJSON *text = cJSON_GetObjectItemCaseSensitive(json, "reply");
    const cJSON *audio = cJSON_GetObjectItemCaseSensitive(json, "audio");
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(json, "audioType");
    if (cJSON_IsString(audio) && cJSON_IsString(type) && strcmp(type->valuestring, "audio/wav") == 0) {
        size_t raw_len = 0;
        const size_t b64_len = strlen(audio->valuestring);
        uint8_t *raw = heap_caps_malloc(b64_len * 3 / 4 + 4, MALLOC_CAP_SPIRAM);
        if (raw && mbedtls_base64_decode(raw, b64_len * 3 / 4 + 4, &raw_len, (const uint8_t *)audio->valuestring,
                                         b64_len) == 0) {
            keep_speech(raw, raw_len);
        }
        heap_caps_free(raw);
    }
    finish(cJSON_IsString(text), cJSON_IsString(heard) ? heard->valuestring : "",
           cJSON_IsString(text) ? text->valuestring : NULL);
    cJSON_Delete(json);
    heap_caps_free(reply);
}

static void voice_task(void *arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (state == V_RECORD) {
            recorded = 0;
            while (state == V_RECORD && !cancelled && recorded < MAX_SAMPLES) {
                const int n = MAX_SAMPLES - recorded < 512 ? MAX_SAMPLES - recorded : 512;
                const int got = audio_mic_read(samples + recorded, n);
                if (got <= 0) break;
                recorded += got;
            }
            audio_mic_close();
            while (state == V_RECORD && !cancelled) vTaskDelay(pdMS_TO_TICKS(10)); /* until the button is let go */
        }
        if (state == V_SEND && !cancelled) upload();
        if (state == V_PLAY && playing_pcm) {
            ESP_LOGI(TAG, "speaking %u samples", (unsigned)playing_samples);
            audio_play_pcm(playing_pcm, playing_samples); /* stops when an alarm starts or on cancel */
            heap_caps_free(playing_pcm);
            playing_pcm = NULL;
        }
        if (state != V_RECORD) state = V_IDLE;
    }
}

bool sb_hal_voice_start(void) {
    if (!lock) {
        lock = xSemaphoreCreateMutex();
        /* 44 bytes in front for the WAV header */
        uint8_t *buf = heap_caps_malloc(44 + MAX_SAMPLES * 2, MALLOC_CAP_SPIRAM);
        samples = buf ? (int16_t *)(buf + 44) : NULL;
        xTaskCreatePinnedToCore(voice_task, "voice", 8192, NULL, 3, &task, 0);
    }
    if (state == V_PLAY) { /* a new question stops the spoken answer */
        audio_pcm_cancel();
        for (int i = 0; i < 50 && state == V_PLAY; i++) vTaskDelay(pdMS_TO_TICKS(2));
    }
    if (!samples || state != V_IDLE || !audio_mic_open()) return false;
    cancelled = false;
    state = V_RECORD;
    xTaskNotifyGive(task);
    return true;
}

void sb_hal_voice_stop(const sb_voice_request_t *r) {
    request = *r;
    snprintf(req_device, sizeof(req_device), "%s", r->device_id);
    snprintf(req_secret, sizeof(req_secret), "%s", r->secret);
    request.device_id = req_device;
    request.secret = req_secret;
    state = V_SEND;
}

void sb_hal_voice_cancel(void) {
    cancelled = true;
    audio_pcm_cancel();
    if (lock) {
        xSemaphoreTake(lock, portMAX_DELAY);
        result_ready = false;
        heap_caps_free(speech);
        speech = NULL;
        xSemaphoreGive(lock);
    }
    if (state == V_RECORD) state = V_IDLE;
}

void voice_poll(void) {
    if (!lock || !result_ready) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ready = result_ready;
    result_ready = false;
    int16_t *pcm = speech;
    const size_t n = speech_samples;
    speech = NULL;
    xSemaphoreGive(lock);
    if (!ready) {
        heap_caps_free(pcm);
        return;
    }
    sb_core_voice_result(result_id, result_ok, result_heard, result_reply);
    /* The voice task speaks, so this loop (and the alarm check) never waits. */
    if (pcm && state == V_IDLE && !playing_pcm) {
        playing_pcm = pcm;
        playing_samples = n;
        state = V_PLAY;
        xTaskNotifyGive(task);
    } else {
        heap_caps_free(pcm);
    }
}
