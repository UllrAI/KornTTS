#include "acoustic.h"
#include <stdlib.h>
#include <string.h>

static int phrase_end(const Unit *u, int i, int count, int mixed) {
    int j = i + 1;
    if (!u[i].english || mixed) {
        // Model internal commas in the same breath group. Prefer a real clause boundary.
        int split = i;
        while (j < count && j - i < PHRASE_LIMIT && (mixed || !u[j].english) &&
               u[j - 1].pause < 300) {
            if (u[j - 1].pause >= 95) split = j;
            j++;
        }
        if (j < count && j - i == PHRASE_LIMIT && !u[j - 1].pause) {
            if (split > i) return split;
            // Don't divide an English word to fill a bilingual phrase.
            if (mixed && u[j].english) {
                int cut = j;
                while (cut > i && u[cut].english && !u[cut].word) --cut;
                if (cut > i && u[cut].word) return cut;
            }
        }
        return j;
    }
    const int limit = 64;
    while (j < count && !u[j - 1].pause && j - i < limit)
        j++;
    if (j < count && !u[j - 1].pause && u[i].english) {
        int cut = j;
        while (cut > i + limit / 2 && !u[cut].word && !u[cut - 1].pause)
            cut--;
        if (u[cut].word) return cut;
    }
    return j;
}

const char *tts_voice(const char *text, const char *voice, TtsOptions opt, TtsSink sink,
                      void *user) {
    static const char *const names[] = {"female", "male", "child"};
    if (!text || !voice || !sink || !(opt.speed >= .6f && opt.speed <= 1.6f) ||
        !(opt.pitch_hz >= 160 && opt.pitch_hz <= 300))
        return "Invalid argument";
    int preset = 0;
    while (preset < 3 && strcmp(voice, names[preset]))
        preset++;
    if (preset == 3)
        return "Unknown voice. Expected " TTS_VOICE_LIST;
    int count = 0;
    Unit *u = NULL;
    const char *error = parse_text(text, &u, &count);
    if (error)
        return error;
    int mixed = 0;
    // Keep one voice setting even across complete sentences in another language.
    for (int k = 1; k < count; ++k) mixed |= u[k].english != u[0].english;
#ifdef KORN_STREAM
    const float *model = load_acoustic_model();
#else
    float *model = load_acoustic_model();
#endif
    if (!model) error = "Out of memory";
    for (int i = 0; !error && i < count;) {
        int j = phrase_end(u, i, count, mixed);
        int gap = u[j - 1].pause;
        int ret = synthesize_phrase(model, preset, mixed, opt, u + i, j - i, sink, user);
        if (ret)
            error = ret == -2 ? "Out of memory" : "Audio output failed";
        if (!error && j < count) {
            static const int16_t silence[TTS_BLOCK] = {0};
            // Account for the release already present in the final frames.
            int short_group = j - i <= (u[i].english ? 9 : 3);
            float ms = gap >= 300 ? (short_group ? 186 : 226) :
                       gap >= 150 ? gap * (short_group ? .49f : .70f) : gap * .64f;
            int samples = (int)(ms * .001f * TTS_RATE / opt.speed);
            for (int k = samples; k > 0; k -= TTS_BLOCK)
                if (sink(user, silence, k < TTS_BLOCK ? (size_t)k : TTS_BLOCK)) {
                    error = "Audio output failed";
                    break;
                }
        }
        i = j;
    }
    free(u);
#ifndef KORN_STREAM
    free(model);
#endif
    return error;
}
const char *tts_speak(const char *text, TtsOptions opt, TtsSink sink, void *user) {
    return tts_voice(text, TTS_DEFAULT_VOICE, opt, sink, user);
}
