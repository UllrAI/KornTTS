#ifndef TTS_ACOUSTIC_H
#define TTS_ACOUSTIC_H
#include "tts.h"
#include "text.h"

enum { PHRASE_LIMIT = 40 };
float *load_acoustic_model(void);
int synthesize_phrase(const float *w, int preset, int mixed, TtsOptions opt, const Unit *u, int n,
                  TtsSink sink, void *user);
#endif
