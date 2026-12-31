#ifndef TTS_RENDERER_H
#define TTS_RENDERER_H

#include "tts.h"

// Each frame holds pitch, voicing, log amplitudes and residual phase in radians.
typedef struct {
    float hz, voiced, harmonic[256], noise[128], phase[64];
} Spectrum;

// Emit 192 samples per frame. Return -1 on cancellation, -2 on allocation failure.
int render(const Spectrum *frames, int count, TtsSink sink, void *user);

#endif
