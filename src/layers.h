#ifndef TTS_NEURAL_LAYERS_H
#define TTS_NEURAL_LAYERS_H
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static float clip(float x, float lo, float hi) { return fminf(fmaxf(lo, x), hi); }
static int word(const unsigned char *p) { return p[0] + 256 * p[1]; }

#include "entropy.h"

// Each matrix carries its own dimensions and one little-endian scale per row.
static float *unpack(const unsigned char *p, int size) {
    float *w = malloc(size * sizeof(float));
    if (!w)
        return NULL;
    int i = 0;
    while (i < size) {
        int rows = word(p), cols = word(p + 2), bits = p[4];
        p += 5;
        if (bits < 8) {
            p = unpack_block(p, w + i, rows, cols, bits);
            i += rows * cols;
            continue;
        }
        int zero = (1 << (bits - 1)) - 1, mask = (1 << bits) - 1;
        for (int r = 0; r < rows; r++) {
            float scale = word(p) * (1.f / 262144);
            p += 2;
            int left = 0, reg = 0;
            for (int c = 0; c < cols; c++) {
                if (left < bits) {
                    reg |= (*p++) << left;
                    left += 8;
                }
                w[i++] = scale * ((reg & mask) - zero);
                reg >>= bits;
                left -= bits;
            }
        }
    }
    return w;
}

// Affine projections are stored as rows followed by one bias per output.
static void linear(const float *w, int in, int out, const float *x, float *y) {
    const float *bias = w + out * in;
    for (int i = 0; i < out; i++) {
        float a = 0, b = 0, c = 0, d = 0;
        for (int j = 0; j < in; j += 4) {
            a += x[j] * w[j];
            b += x[j + 1] * w[j + 1];
            c += x[j + 2] * w[j + 2];
            d += x[j + 3] * w[j + 3];
        }
        y[i] = bias[i] + (a + b + c + d);
        w += in;
    }
}
static void normalize(float *x, int size) {
    float sum = 0;
    for (int j = 0; j < size; j++)
        sum += x[j] * x[j];
    float scale = 1 / sqrtf(1.e-5f + sum / size);
    for (int j = 0; j < size; j++)
        x[j] *= scale;
}

// Temporal taps are layer-specific. The larger pointwise projections are shared.
static void stack(const float *layer, const float *matrices, int width, int hidden, int groups,
                  const int *steps, float *x, int n, float *tmp) {
    int stride = width * hidden;
    for (int l = 0; steps[l]; l++, layer += 8 * width) {
        int d = steps[l];
        const float *up = matrices + (l % groups) * (2 * stride + width + hidden);
        const float *down = up + stride + hidden;
        const float *gain = layer + 5 * width, *bias = gain + width, *mix = bias + width;
        for (int i = 0; i < n; i++) {
            float *r = tmp + i * width;
            memset(r, 0, (size_t)width * sizeof(float));
            for (int k = 0; k < 5; k++) {
                int t = i + (k - 2) * d;
                if (t >= 0 && t < n)
                    for (int j = 0; j < width; j++)
                        r[j] += x[t * width + j] * layer[k * width + j];
            }
            normalize(r, width);
            for (int j = 0; j < width; j++)
                r[j] = r[j] * gain[j] + bias[j];
        }
        for (int i = 0; i < n; i++) {
            float h[MAX_EXPANSION], *r = tmp + i * width;
            linear(up, width, hidden, r, h);
            for (int j = 0; j < hidden; j++)
                h[j] /= 1 + expf(-1.6f * h[j]);
            linear(down, hidden, width, h, r);
            for (int j = 0; j < width; j++)
                x[i * width + j] += mix[j] * r[j];
        }
    }
    for (int i = 0; i < n; i++)
        normalize(x + i * width, width);
}

#endif
