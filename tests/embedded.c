// Host checks for streaming voices and packet-independent sample conversion.
#include "tts.h"
#include "rate.h"
#include <assert.h>
#include <string.h>

typedef struct {
    int16_t data[TTS_RATE * 4];
    size_t n;
} Buffer;

static int collect(void *arg, const int16_t *data, size_t n) {
    Buffer *b = arg;
    assert(b->n + n <= sizeof b->data / sizeof *b->data);
    memcpy(b->data + b->n, data, n * sizeof *data);
    b->n += n;
    return 0;
}

static double test_tone(int freq, int n) {
    Rate16 r = {0};
    double energy = 0;
    int samples = 0;
    for (int i = 0; i < n + LOOKAHEAD; ++i) {
        int16_t in = i >= n ? 0 : (int16_t)(14000 * sin(6.283185307179586 * freq * i / TTS_RATE));
        int16_t out;
        if (convert16(&r, in, &out)) {
            ++samples;
            if (i > 120 && i < n - 120) energy += (double)out * out;
        }
    }
    assert(samples == (2 * n + 2) / 3);
    return energy;
}

int main(void) {
    const char *text = "你好，Hi!";
    const TtsOptions opt = {1, 225, 0};
    TtsProfile profile = {.33f, 1.04f, 1.14f, .13f, 70, -.03f};
    static Buffer named, custom;
    assert(!tts_voice(text, "child", opt, collect, &named));
    assert(!tts_profile(text, &profile, opt, collect, &custom));
    assert(named.n && custom.n == named.n && !memcmp(named.data, custom.data, named.n * 2));
    custom.n = 0;
    profile.formant_scale = .94f;
    assert(!tts_profile(text, &profile, opt, collect, &custom));
    assert(custom.n == named.n && memcmp(named.data, custom.data, named.n * 2));
    custom.n = 0;
    profile.formant_scale = NAN;
    assert(tts_profile(text, &profile, opt, collect, &custom));
    profile.formant_scale = .5f;
    assert(tts_profile(text, &profile, opt, collect, &custom));
    assert(tts_profile(text, NULL, opt, collect, &custom));
    assert(!custom.n);
    assert(!tts_speak(text, opt, collect, &custom));
    assert(named.n == custom.n && !memcmp(named.data, custom.data, named.n * 2));

    for (int i = 0; i < 512; ++i) test_tone(800, i);
    double ref = test_tone(1000, TTS_RATE);
    assert(ref > 1.e12);
    assert(test_tone(6000, TTS_RATE) > ref * .99);
    assert(test_tone(8500, TTS_RATE) < ref * .00001);
    assert(test_tone(11000, TTS_RATE) < ref * .00001);
    return 0;
}
