// Use the ESP-IDF libraries supplied by PlatformIO. No network or NVS setup.
#include "tts.h"
#include "rate.h"
#include <stdlib.h>
#ifdef KORN_UART
#include "driver/uart.h"
#else
#include "hal/usb_serial_jtag_ll.h"
#endif
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t samples, crc;
    Rate16 converter;
} Output;

static int send_bytes(const void *p, size_t size) {
#ifdef KORN_UART
    return uart_write_bytes(UART_NUM_0, p, size) != (int)size;
#else
    const uint8_t *data = p;
    int64_t start = esp_timer_get_time();
    while (size) {
        size_t sent = usb_serial_jtag_ll_write_txfifo(data, size);
        if (!sent) {
            if (esp_timer_get_time() - start > 3000000) return 1;
            vTaskDelay(1);
            continue;
        }
        data += sent;
        size -= sent;
    }
    usb_serial_jtag_ll_txfifo_flush();
    return 0;
#endif
}

static int write_pcm(void *user, const int16_t *data, size_t n) {
    Output *out = user;
    uint16_t bytes = n * sizeof *data;
    if (send_bytes(&bytes, sizeof bytes) || send_bytes(data, bytes)) return 1;
    out->samples += n;
    out->crc = esp_rom_crc32_le(out->crc, (const uint8_t *)data, bytes);
    return 0;
}

static int write_16k(void *user, const int16_t *data, size_t n) {
    Output *out = user;
    int16_t block[TTS_BLOCK];
    size_t used = 0;
    for (size_t i = 0; i < n; ++i)
        used += convert16(&out->converter, data[i], block + used);
    return used && write_pcm(out, block, used);
}

// Profiles travel as six signed thousandths, with no persistent board state.
static int read_profile(const char *s, TtsProfile *profile) {
    float v[6];
    for (int i = 0; i < 6; ++i) {
        char *end;
        long x = strtol(s, &end, 10);
        if (end == s || *end != (i == 5 ? 0 : ',') || x < -1000 || x > 120000) return 0;
        v[i] = (float)(x / 1000.);
        s = end + 1;
    }
    *profile = (TtsProfile){v[0], v[1], v[2], v[3], v[4], v[5]};
    return 1;
}

static void speak(const char *voice, const char *text) {
    char info[160];
    Output out = {0};
    int narrow = !strncmp(voice, "16:", 3);
    if (narrow) voice += 3;
    TtsSink sink = narrow ? write_16k : write_pcm;
    uint32_t heap = esp_get_free_heap_size();
    snprintf(info, sizeof info, "KORN %d %lu\n", narrow ? 16000 : TTS_RATE, (unsigned long)heap);
    if (send_bytes(info, strlen(info))) return;
    int64_t start = esp_timer_get_time();
    TtsOptions opt = {1, 225, 0};
    const char *error;
    if (*voice == '@') {
        TtsProfile profile;
        error = read_profile(voice + 1, &profile)
              ? tts_profile(text, &profile, opt, sink, &out) : "Invalid voice profile";
    } else {
        error = tts_voice(text, voice, opt, sink, &out);
    }
    if (!error && narrow && write_16k(&out, (int16_t[LOOKAHEAD]){0}, LOOKAHEAD))
        error = "Audio output failed";
    int64_t elapsed = esp_timer_get_time() - start;
    uint16_t end = 0;
    if (send_bytes(&end, sizeof end)) return;
    if (error) snprintf(info, sizeof info, "ERROR %s\n", error);
    else snprintf(info, sizeof info, "DONE %lu %08lx %lld %lu %lu\n",
                  (unsigned long)out.samples, (unsigned long)out.crc, (long long)elapsed,
                  (unsigned long)esp_get_minimum_free_heap_size(),
                  (unsigned long)uxTaskGetStackHighWaterMark(NULL));
    send_bytes(info, strlen(info));
}

static void server(void *arg) {
    (void)arg;
    char line[512];
    send_bytes("KORN READY\n", 11);
    size_t n = 0;
    for (;;) {
        char ch;
#ifdef KORN_UART
        if (uart_read_bytes(UART_NUM_0, &ch, 1, portMAX_DELAY) != 1) continue;
#else
        if (usb_serial_jtag_ll_read_rxfifo((uint8_t *)&ch, 1) != 1) {
            vTaskDelay(1);
            continue;
        }
#endif
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (n < sizeof line) line[n++] = ch;
            continue;
        }
        if (n == sizeof line) {
            send_bytes("ERROR Line too long\n", 20);
        } else {
            line[n] = 0;
            char *space = strchr(line, ' ');
            if (space) {
                *space = 0;
                speak(line, space + 1);
            } else if (!strcmp(line, "KORN")) {
                send_bytes("KORN READY\n", 11);
            } else if (!strcmp(line, "STATS")) {
                unsigned caps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
                char stats[80];
                snprintf(stats, sizeof stats, "SRAM %lu %lu %lu\n",
                         (unsigned long)heap_caps_get_free_size(caps),
                         (unsigned long)heap_caps_get_minimum_free_size(caps),
                         (unsigned long)heap_caps_get_largest_free_block(caps));
                send_bytes(stats, strlen(stats));
            }
        }
        n = 0;
    }
}

// The framework entry point is renamed to skip Arduino network and NVS startup.
#undef app_main
void app_main(void) {
#ifdef KORN_UART
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 4096, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_set_baudrate(UART_NUM_0, 921600));
#endif
    BaseType_t ok = xTaskCreatePinnedToCore(server, "korntts", 20480, NULL, 1, NULL,
                                            portNUM_PROCESSORS - 1);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
