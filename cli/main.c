#include "tts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(unsigned char *p, uint32_t value) {
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(value >> (8*i));
}

static int write_header(FILE *file, uint32_t bytes) {
    unsigned char header[44] = {0};
    memcpy(header, "RIFF", 4);
    put32(header+4, bytes+36);
    memcpy(header+8, "WAVEfmt ", 8);
    header[16] = 16; // PCM format chunk size
    header[20] = 1;  // PCM
    header[22] = 1;  // mono
    put32(header+24, TTS_RATE);
    put32(header+28, 2*TTS_RATE);
    header[32] = 2;  // bytes per sample
    header[34] = 16; // bits per sample
    memcpy(header+36, "data", 4);
    put32(header+40, bytes);
    return fwrite(header, 1, sizeof header, file) != sizeof header;
}

static int write_pcm(void *user, const int16_t *samples, size_t n) {
    unsigned char buf[2 * TTS_BLOCK];
    for (size_t i = 0; i < n; i++) {
        uint16_t word = (uint16_t)samples[i];
        buf[2*i] = (unsigned char)word;
        buf[2*i+1] = (unsigned char)(word >> 8);
    }
    return fwrite(buf, 2, n, user) != n;
}

static float number(const char *arg) {
    char *end;
    float result = strtof(arg, &end);
    return *end ? 0 : result;
}

int main(int argc, char **argv) {
    TtsOptions options = {1, 225, 0};
    const char *voice = TTS_DEFAULT_VOICE;
    int i = 1;
    while (i < argc && argv[i][0] == '-') {
        if (!strcmp(argv[i], "--flat")) options.flat = 1;
        else if (!strcmp(argv[i], "--speed") && i+1 < argc) options.speed = number(argv[++i]);
        else if (!strcmp(argv[i], "--pitch") && i+1 < argc) options.pitch_hz = number(argv[++i]);
        else if (!strcmp(argv[i], "--voice") && i+1 < argc) voice = argv[++i];
        else break;
        i++;
    }
    if (i+2 != argc) {
        fprintf(stderr, "Voices --voice " TTS_VOICE_LIST "\n");
        fprintf(stderr, "Usage: %s [--speed 1] [--pitch 225] [--flat] 'text' output.wav\n", argv[0]);
        return 2;
    }
    const char *path = argv[i+1];
    FILE *out = fopen(path, "wbx");
    if (!out) { perror(path); return 1; }
    const char *error = write_header(out, 0) ? "Failed to write WAV file" :
                        tts_voice(argv[i], voice, options, write_pcm, out);
    long end = ftell(out);
    if (!error && (end < 44 || end-8 > UINT32_MAX || fseek(out, 0, SEEK_SET) ||
                   write_header(out, (uint32_t)(end-44)))) error = "Failed to write WAV header";
    if (fclose(out)) error = "Failed to save WAV file";
    if (error) {
        remove(path);
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    printf("%.2f s  %s\n", (end-44)/(2.0*TTS_RATE), path);
    return 0;
}
