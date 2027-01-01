#ifndef TTS_RENDERER_H
#define TTS_RENDERER_H

#include "tts.h"
#if defined(KORN_FAST) && defined(__XTENSA__)
#define KORN_DSP
#endif

// Each frame holds pitch, voicing, log amplitudes and residual phase in radians.
typedef struct {
    float hz, voiced, harmonic[256], noise[128], phase[64];
} Spectrum;

// Emit 192 samples per frame. Return -1 on cancellation, -2 on allocation failure.
#ifdef KORN_STREAM
typedef void (*NextFrame)(void *, int, Spectrum *);
int render_stream(NextFrame next, void *state, int count, TtsSink sink, void *user);
#else
int render(const Spectrum *frames, int count, TtsSink sink, void *user);
#endif

#endif
