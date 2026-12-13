/*
 * ES8311 speaker through esp_codec_dev. Alarm sounds are synthesized on the
 * device (no sound files), like in the simulator.
 */
#include <math.h>
#include <string.h>

#include "board.h"
#include "board_io.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "es7210_adc.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "audio";
#define RATE 16000

static esp_codec_dev_handle_t speaker, mic;
static volatile bool pcm_cancel;
static volatile int playing; /* 0 = off, 1 = chime, 2 = birds, 3 = beep */
static TaskHandle_t task;

/* Writes one tone with a soft envelope; returns early when the alarm stops. */
static void tone(float freq, float end_freq, int ms, float volume, bool square) {
    static int16_t buf[256];
    const int total = RATE * ms / 1000;
    float phase = 0;
    for (int done = 0; done < total && playing;) {
        const int n = total - done < 256 ? total - done : 256;
        for (int i = 0; i < n; i++) {
            const float t = (float)(done + i) / total;
            const float f = freq + (end_freq - freq) * t;
            phase += 2.0f * (float)M_PI * f / RATE;
            const float env = t < 0.05f ? t / 0.05f : (1.0f - t);
            const float s = square ? (sinf(phase) > 0 ? 1.0f : -1.0f) * 0.5f : sinf(phase);
            buf[i] = (int16_t)(s * env * volume * 20000.0f);
        }
        esp_codec_dev_write(speaker, buf, n * sizeof(int16_t));
        done += n;
    }
}

static void silence(int ms) {
    for (int i = 0; i < ms / 20 && playing; i++) vTaskDelay(pdMS_TO_TICKS(20));
}

static void audio_task(void *arg) {
    (void)arg;
    for (;;) {
        switch (playing) {
        case 1: { /* chime: C E G C */
            const float notes[] = {523.25f, 659.25f, 783.99f, 1046.5f};
            for (int i = 0; i < 4 && playing; i++) tone(notes[i], notes[i], 180, 0.8f, false);
            silence(1100);
            break;
        }
        case 2: /* birds: quick upward chirps */
            for (int i = 0; i < 3 && playing; i++) {
                tone(2200.0f + (float)(esp_random() % 800), 3600, 120, 0.6f, false);
                silence(40);
            }
            silence(800);
            break;
        case 3: /* beep */
            for (int i = 0; i < 3 && playing; i++) {
                tone(880, 880, 100, 0.5f, true);
                silence(80);
            }
            silence(460);
            break;
        default:
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        }
    }
}

void audio_init(void) {
#ifdef PIN_CODEC_EN
    gpio_config_t en = {.pin_bit_mask = 1ULL << PIN_CODEC_EN, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&en);
    gpio_set_level(PIN_CODEC_EN, 1);
#endif

    i2s_chan_handle_t tx, rx;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    ESP_ERROR_CHECK(i2s_new_channel(&chan, &tx, &rx));
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {.mclk = PIN_I2S_MCLK, .bclk = PIN_I2S_BCLK, .ws = PIN_I2S_LRCK, .dout = PIN_I2S_DOUT,
                     .din = I2S_GPIO_UNUSED},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &std));
    /* The ES7210 sends two microphones as a stereo frame; voice.c keeps the first. */
    i2s_std_config_t std_rx = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = PIN_I2S_MCLK, .bclk = PIN_I2S_BCLK, .ws = PIN_I2S_LRCK, .dout = I2S_GPIO_UNUSED,
                     .din = PIN_I2S_DIN},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &std_rx));

    audio_codec_i2c_cfg_t i2c_cfg = {.port = I2C_NUM_0, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = board_i2c};
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg);
    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .tx_handle = tx, .rx_handle = rx};
    const audio_codec_data_if_t *data = audio_codec_new_i2s_data(&i2s_cfg);
    es8311_codec_cfg_t es = {
        .ctrl_if = ctrl,
        .gpio_if = audio_codec_new_gpio(),
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = PIN_PA_EN,
        .use_mclk = true,
    };
    const esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = es8311_codec_new(&es),
        .data_if = data,
    };
    speaker = esp_codec_dev_new(&dev_cfg);
    esp_codec_dev_set_out_vol(speaker, 80);
    esp_codec_dev_sample_info_t fs = {.sample_rate = RATE, .channel = 1, .bits_per_sample = 16};
    esp_codec_dev_open(speaker, &fs);

    /* Microphone: ES7210 on the same I2C bus and I2S port. TO VERIFY on the board. */
    audio_codec_i2c_cfg_t mic_i2c = {.port = I2C_NUM_0, .addr = ES7210_CODEC_DEFAULT_ADDR, .bus_handle = board_i2c};
    es7210_codec_cfg_t es_mic = {
        .ctrl_if = audio_codec_new_i2c_ctrl(&mic_i2c),
        .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2,
    };
    const esp_codec_dev_cfg_t mic_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN,
        .codec_if = es7210_codec_new(&es_mic),
        .data_if = data,
    };
    mic = esp_codec_dev_new(&mic_cfg);
    if (mic) esp_codec_dev_set_in_gain(mic, 30.0f);

    xTaskCreatePinnedToCore(audio_task, "audio", 4096, NULL, 5, &task, 1);
    ESP_LOGI(TAG, "audio ready");
}

void audio_start(const char *sound) {
    playing = strcmp(sound, "birds") == 0 ? 2 : strcmp(sound, "beep") == 0 ? 3 : 1;
    xTaskNotifyGive(task);
}

void audio_stop(void) {
    playing = 0;
}

/* ---- Voice: microphone and spoken answers. The alarm always wins. */

bool audio_mic_open(void) {
    if (!mic) return false;
    esp_codec_dev_sample_info_t fs = {.sample_rate = RATE, .channel = 2, .bits_per_sample = 16};
    return esp_codec_dev_open(mic, &fs) == ESP_CODEC_DEV_OK;
}

int audio_mic_read(int16_t *mono, int samples) {
    static int16_t frame[512];
    int done = 0;
    while (done < samples) {
        const int n = samples - done < 256 ? samples - done : 256;
        if (esp_codec_dev_read(mic, frame, n * 2 * (int)sizeof(int16_t)) != ESP_CODEC_DEV_OK) return done;
        for (int i = 0; i < n; i++) mono[done + i] = frame[i * 2];
        done += n;
    }
    return done;
}

void audio_mic_close(void) {
    if (mic) esp_codec_dev_close(mic);
}

void audio_play_pcm(const int16_t *pcm, size_t samples) {
    pcm_cancel = false;
    for (size_t off = 0; off < samples && !pcm_cancel && !playing; off += 256) {
        const size_t n = samples - off < 256 ? samples - off : 256;
        esp_codec_dev_write(speaker, (void *)(pcm + off), (int)(n * sizeof(int16_t)));
    }
}

void audio_pcm_cancel(void) {
    pcm_cancel = true;
}
