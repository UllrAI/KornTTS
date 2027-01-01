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

const char *speech_parse(Speech *s, const char *text) {
    *s = (Speech){0};
    const char *error = parse_text(text, &s->units, &s->count);
    if (error) return error;
    // Keep one voice setting even across complete sentences in another language.
    for (int k = 1; k < s->count; ++k)
        s->mixed |= s->units[k].english != s->units[0].english;
    return NULL;
}

int speech_next(Speech *s, const float *model, Preset preset, TtsOptions opt, TtsSink sink, void *user) {
    const Unit *u = s->units;
    int i = s->position, j = phrase_end(u, i, s->count, s->mixed);
    int gap = u[j - 1].pause;
    int ret = synthesize_phrase(model, preset, s->mixed, opt, u + i, j - i, sink, user);
    if (ret) return ret;
    if (j < s->count) {
        static const int16_t silence[TTS_BLOCK] = {0};
        // Include the normal inter-phrase pause exactly once, in the outgoing block.
        int short_group = j - i <= (u[i].english ? 9 : 3);
        float ms = gap >= 300 ? (short_group ? 186 : 226) :
                   gap >= 150 ? gap * (short_group ? .49f : .70f) : gap * .64f;
        int samples = (int)(ms * .001f * TTS_RATE / opt.speed);
        for (int k = samples; k > 0; k -= TTS_BLOCK)
            if (sink(user, silence, k < TTS_BLOCK ? (size_t)k : TTS_BLOCK)) return -1;
    }
    s->position = j;
    return 0;
}

static const char *speak(const char *text, Preset preset, TtsOptions opt, TtsSink sink, void *user) {
    Speech s;
    const char *error = speech_parse(&s, text);
    if (error) return error;
#ifdef KORN_STREAM
    const float *model = load_acoustic_model();
#else
    float *model = load_acoustic_model();
#endif
    if (!model) error = "Out of memory";
    while (!error && s.position < s.count) {
        int ret = speech_next(&s, model, preset, opt, sink, user);
        if (ret) error = ret == -2 ? "Out of memory" : "Audio output failed";
    }
    free(s.units);
#ifndef KORN_STREAM
    free(model);
#endif
    return error;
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
#ifdef KORN_STREAM
    static const TtsProfile voices[] = {
        {0, 1, 1, 0, 55, 0},
        {-1, .84f, .855f, -.35f, 55, .30f},
        {.33f, 1.04f, 1.14f, .13f, 70, -.03f}
    };
    return speak(text, &voices[preset], opt, sink, user);
#else
    return speak(text, preset, opt, sink, user);
#endif
}

#ifdef KORN_STREAM
const char *tts_profile(const char *text, const TtsProfile *preset, TtsOptions opt,
                        TtsSink sink, void *user) {
    if (!text || !preset || !sink || !(opt.speed >= .6f && opt.speed <= 1.6f) ||
        !(opt.pitch_hz >= 160 && opt.pitch_hz <= 300))
        return "Invalid argument";
    if (!(preset->pitch_octaves >= -1 && preset->pitch_octaves <= 1 &&
          preset->pitch_range >= .5f && preset->pitch_range <= 1.5f &&
          preset->formant_scale >= .75f && preset->formant_scale <= 1.35f &&
          preset->tilt >= -.6f && preset->tilt <= .6f &&
          preset->tilt_knee >= 20 && preset->tilt_knee <= 120 &&
          preset->gain >= -.5f && preset->gain <= .5f))
        return "Invalid voice profile";
    return speak(text, preset, opt, sink, user);
}
#endif

const char *tts_speak(const char *text, TtsOptions opt, TtsSink sink, void *user) {
    return tts_voice(text, TTS_DEFAULT_VOICE, opt, sink, user);
}
