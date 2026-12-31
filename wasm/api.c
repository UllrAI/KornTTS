// One instance owns one input buffer and one reusable mono PCM buffer.
#include "tts.h"
#include <stdlib.h>
#include <string.h>

#define EXPORT(name) __attribute__((export_name(name)))
enum { INPUT_BYTES = 4096, MAX_SAMPLES = 300 * TTS_RATE };
static char text[INPUT_BYTES + 1];
static int16_t *pcm;
static size_t capacity, used;

static int write_pcm(void *unused, const int16_t *data, size_t n) {
    (void)unused;
    if (n > MAX_SAMPLES - used) return 1;
    if (used + n > capacity) {
        size_t cap = capacity ? capacity * 2 : TTS_RATE;
        if (cap > MAX_SAMPLES) cap = MAX_SAMPLES;
        int16_t *next = realloc(pcm, cap * sizeof *next);
        if (!next) return 1;
        pcm = next;
        capacity = cap;
    }
    memcpy(pcm + used, data, n * sizeof *data);
    used += n;
    return 0;
}

EXPORT("input") char *input(void) { return text; }
EXPORT("capacity") int input_capacity(void) { return INPUT_BYTES; }
EXPORT("samples") const int16_t *samples(void) { return pcm; }
EXPORT("rate") int rate(void) { return TTS_RATE; }

// A positive result is a sample count. Negative values indicate an error.
EXPORT("speak") int speak(unsigned bytes, unsigned voice, float speed, float pitch) {
    static const char *const voices[] = {"female", "male", "child"};
    if (!bytes || bytes > INPUT_BYTES || voice >= 3 || memchr(text, 0, bytes)) return -1;
    text[bytes] = 0;
    used = 0;
    const char *error = tts_voice(text, voices[voice], (TtsOptions){speed, pitch, 0}, write_pcm, NULL);
    if (error) return used ? -2 : -1;
    return (int)used;
}
