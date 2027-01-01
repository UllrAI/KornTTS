#ifndef TTS_ACOUSTIC_H
#define TTS_ACOUSTIC_H
#include "tts.h"
#include "text.h"

enum { PHRASE_LIMIT = 40 };
#ifdef KORN_STREAM
typedef const TtsProfile *Preset;
const float *load_acoustic_model(void);
#else
typedef int Preset;
float *load_acoustic_model(void);
#endif
// A cursor over the normalized utterance. Keep language context across phrases.
typedef struct {
    Unit *units;
    int count, position, mixed;
} Speech;

const char *speech_parse(Speech *s, const char *text);
int speech_next(Speech *s, const float *model, Preset preset, TtsOptions opt, TtsSink sink, void *user);
int synthesize_phrase(const float *w, Preset preset, int mixed, TtsOptions opt, const Unit *u, int n,
                  TtsSink sink, void *user);
#endif
