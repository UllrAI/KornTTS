// Map English phones to similar Mandarin sounds only for the timbre reference.
// Zero leaves a phone without a close counterpart in the English inventory.
#include "offset.h"

static const uint8_t anchor[] = {
    0, 30, 30, 55, 145, 50, 55, 35, 35, 75, 60, 80, 80, 155, 155, 160, 160,
    9, 24, 13, 0, 12, 17, 19, 20, 18, 16, 11, 15, 0, 10, 26, 29, 25, 14, 0,
    0, 0, 0, 0, 0
};

// Replace decoder activations with spectral coordinates, one frame at a time.
static void project(const float *w, const Phone *p, int tokens, float *x, float *tmp, int n) {
    _Static_assert(DEPTH == 112, "in-place spectral projection");
    envelope(p, tokens, tmp);
    for (int i = 0; i < n; ++i) {
        float z[112];
        linear(w + W_SOURCE, DEPTH, 112, x + i * DEPTH, z);
        restore(z, tmp, i, n);
        memcpy(x + i * DEPTH, z, sizeof z);
    }
}

// Replay on the same frame grid. Keep the original timing, pitch and voicing.
// Only a mixed utterance needs space for the second acoustic prediction.
static void bridge(const float *w, Sentence *s, int tokens, int steps, float *a,
                   Spectrum *frames, float *x, float *tmp) {
    int original[LIMIT];
    for (int t = 0; t < tokens; ++t) {
        original[t] = s->phones[t].id;
        int en = original[t] - EN_OFFSET;
        if (en < 0) continue;
        int id = anchor[en / 4];
        if (id) s->phones[t].id = id + (id >= 30 && !(en & 2) ? 4 : 0);
    }
    int count = 2 * steps;
    float *guide = tmp + count * DEPTH;
    context(w, s, tokens);
    expand(w, s, steps, a, tmp, NULL);
    condition(w, a, frames, count, guide, tmp);
    project(w, s->phones, tokens, guide, tmp, count);
    for (int t = 0, i = 0; t < tokens; ++t) {
        Phone *p = s->phones + t;
        int end = i + 2 * p->length;
        p->id = original[t];
        if (p->id < EN_OFFSET) {
            i = end;
            continue;
        }
        int id = (p->id - EN_OFFSET) / 4;
        float amount = !anchor[id] ? 0 : id <= 16 ? .24f : .06f;
        for (; i < end; ++i) {
            float *z = x + i * DEPTH;
            for (int j = 0; j < DEPTH; ++j) {
                float shift = frames[i].voiced && j < 56 ? offset[j] : 0;
                z[j] += shift / 32.f;
                z[j] += amount * (guide[i * DEPTH + j] - z[j]);
            }
        }
    }
}
