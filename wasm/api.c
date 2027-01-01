// One instance owns one input buffer and one reusable mono PCM buffer.
#include "acoustic.h"
#include <stdlib.h>
#include <string.h>

#define EXPORT(name) __attribute__((export_name(name)))
enum { INPUT_BYTES = 4096, MAX_SAMPLES = 300 * TTS_RATE };
static char text[INPUT_BYTES + 1];
static char *extended;
static size_t reserved;
static Speech speech;
static float *model;
static TtsOptions options;
static unsigned preset;
static int16_t *pcm;
static size_t capacity, used;

static int write_pcm(void *user, const int16_t *data, size_t n) {
    if (n > MAX_SAMPLES - used) {
        *(int *)user = -2;
        return 1;
    }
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

// The original speak() ABI keeps its input and output limits. Streaming
// allocates the UTF-8 input once, and reuses the PCM buffer for each phrase.
EXPORT("reset") void reset(void) {
    free(extended);
    extended = NULL;
    reserved = 0;
    free(speech.units);
    speech = (Speech){0};
    used = 0;
}

EXPORT("reserve") char *reserve(unsigned bytes) {
    reset();
    if (bytes <= INPUT_BYTES) return text;
    if (bytes == UINT32_MAX) return NULL;
    extended = malloc(bytes + 1);
    if (extended) reserved = bytes;
    return extended;
}

EXPORT("begin") int begin(unsigned bytes, unsigned voice, float speed, float pitch) {
    char *input = extended ? extended : text;
    if (speech.units || !bytes || bytes > (extended ? reserved : INPUT_BYTES) ||
        voice >= 3 || !(speed >= .6f && speed <= 1.6f) || !(pitch >= 160 && pitch <= 300) ||
        memchr(input, 0, bytes)) return -1;
    input[bytes] = 0;
    const char *error = speech_parse(&speech, input);
    free(extended);
    extended = NULL;
    if (error) return !strcmp(error, "Out of memory") ? -3 : -1;
    if (!model) model = load_acoustic_model();
    if (!model) return -3;
    preset = voice;
    options = (TtsOptions){speed, pitch, 0};
    return speech.count;
}

EXPORT("position") int position(void) { return speech.position; }

static int append_phrase(void) {
    // Allocation failure, unless the sink reports the legacy output limit.
    int error = -3;
    if (speech_next(&speech, model, preset, options, write_pcm, &error)) return error;
    return (int)used;
}

EXPORT("next") int next(void) {
    used = 0;
    if (!model || speech.position >= speech.count) return 0;
    return append_phrase();
}

EXPORT("speak") int speak(unsigned bytes, unsigned voice, float speed, float pitch) {
    reset();
    int result = begin(bytes, voice, speed, pitch);
    while (result > 0 && speech.position < speech.count) result = append_phrase();
    reset();
    return result;
}
