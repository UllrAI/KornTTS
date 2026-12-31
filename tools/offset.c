// Estimate the mean voiced vowel spectrum in two synthetic phoneme inventories.
#include "acoustic.c"
#include <stdio.h>

enum { HARMONICS = 56 };
static double sum[2][HARMONICS];
static unsigned samples[2];

static int collect(const float *w, Sentence *s, int k) {
    int steps = encode(w, s, k, 1, 0), count = 2 * steps;
    Spectrum *frames = malloc(count * sizeof *frames);
    float *a = malloc((steps * WIDTH + 2 * count * DEPTH) * sizeof(float));
    if (!frames || !a) {
        free(frames);
        free(a);
        return 0;
    }
    float *x = a + steps * WIDTH, *tmp = x + count * DEPTH;
    expand(w, s, steps, a, tmp, frames);
    intonation(s->phones, k, frames, count);
    phrasing(s->phones, k, frames);
    condition(w, a, frames, count, x, tmp);
    project(w, s->phones, k, x, tmp, count);
    for (int t = 0, i = 0; t < k; ++t) {
        int id = spectral_id(s->phones[t].id);
        int en = id >= 70;
        int last = i + 2 * s->phones[t].length;
        for (; i < last; ++i) {
            if (!frames[i].voiced || id < 30 || id == 69 || id >= 86) continue;
            ++samples[en];
            for (int j = 0; j < HARMONICS; ++j) sum[en][j] += x[i * DEPTH + j];
        }
    }
    free(frames);
    free(a);
    return 1;
}

int main(void) {
    float *w = load_acoustic_model();
    if (!w) return 1;
    int n;
    while (scanf("%d", &n) == 1) {
        Sentence s = {0};
        if (n < 4 || n > LIMIT) return 1;
        for (int i = 0; i < n; ++i) {
            int id;
            if (scanf("%d", &id) != 1 || id < 0 || id > 388) return 1;
            s.phones[i].id = id;
        }
        if (!collect(w, &s, n)) return 1;
    }
    free(w);
    if (!samples[0] || !samples[1]) return 1;
    for (int j = 0; j < HARMONICS; ++j)
        printf("%.17g\n", sum[0][j] / samples[0] - sum[1][j] / samples[1]);
    return 0;
}
