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
int synthesize_phrase(const float *w, Preset preset, int mixed, TtsOptions opt, const Unit *u, int n,
                  TtsSink sink, void *user);
#endif
