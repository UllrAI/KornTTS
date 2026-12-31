// Use the ESP-IDF libraries supplied by PlatformIO. No network or NVS setup.
#include "tts.h"
#include "hal/usb_serial_jtag_ll.h"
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
} Output;

static int send_bytes(const void *p, size_t size) {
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
}

static int write_pcm(void *user, const int16_t *data, size_t n) {
    Output *out = user;
    uint16_t bytes = n * sizeof *data;
    if (send_bytes(&bytes, sizeof bytes) || send_bytes(data, bytes)) return 1;
    out->samples += n;
    out->crc = esp_rom_crc32_le(out->crc, (const uint8_t *)data, bytes);
    return 0;
}

static void speak(char *voice, const char *text) {
    char info[160];
    Output out = {0};
    uint32_t heap = esp_get_free_heap_size();
    snprintf(info, sizeof info, "KORN %d %lu\n", TTS_RATE, (unsigned long)heap);
    if (send_bytes(info, strlen(info))) return;
    int64_t start = esp_timer_get_time();
    const char *error = tts_voice(text, voice, (TtsOptions){1, 225, 0}, write_pcm, &out);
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
        if (usb_serial_jtag_ll_read_rxfifo((uint8_t *)&ch, 1) != 1) {
            vTaskDelay(1);
            continue;
        }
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
            }
        }
        n = 0;
    }
}

// The framework entry point is renamed to skip Arduino network and NVS startup.
#undef app_main
void app_main(void) {
    BaseType_t ok = xTaskCreate(server, "korntts", 20480, NULL, 1, NULL);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
