// A tone or stress change keeps the same phoneme trajectory.
#include "books.h"

static int spectral_id(int id) {
    if (id >= EN_OFFSET) return 69 + (id - EN_OFFSET) / 4;
    return id >= 30 ? 30 + (id - 30) / 5 : id;
}

enum { MODES = 24, KNOTS = 4 };

static int knot(int pos) {
    const uint8_t *p = indices + 3 * (pos / 2);
    return pos & 1 ? (p[1] >> 4) + 16 * p[2] : p[0] + 256 * (p[1] & 15);
}

static int mode(int code, int j) {
    return atoms[MODES * (code & 63) + j] + atoms[MODES * (64 + (code >> 6)) + j];
}

static void envelope_at(const Phone *p, int i, float *out) {
    int size = 2 * p->length;
    int base = KNOTS * spectral_id(p->id);
    float pos = clip((float)KNOTS * i / size - .5f, 0, KNOTS - 1);
    int k = (int)pos, first = knot(base + k);
    int second = k < KNOTS - 1 ? knot(base + k + 1) : first;
    for (int j = 0; j < MODES; ++j) {
        int x = mode(first, j);
        *out++ = x + (pos - k) * (mode(second, j) - x);
    }
}

#ifndef KORN_STREAM
// Write into the decoder's unused convolution scratch space.
static void envelope(const Phone *p, int tokens, float *out) {
    for (int t = 0; t < tokens; ++t)
        for (int i = 0; i < 2 * p[t].length; ++i, out += MODES)
            envelope_at(p + t, i, out);
}
#endif

static void restore(float *z, const float *prior, int i, int n) {
    const float *v = prior + MODES * i;
    const float *a = i ? v - MODES : v;
    const float *b = i + 1 < n ? v + MODES : v;
    for (int j = 0; j < MODES; ++j) {
        int k = j < 14 ? j : j + 56 - 14;
        z[k] += (.65f / (4 * 32)) * (a[j] + 2 * v[j] + b[j]);
    }
}
