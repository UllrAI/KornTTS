#ifndef TTS_NEURAL_LAYERS_H
#define TTS_NEURAL_LAYERS_H
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef KORN_FAST
static inline float clip(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
#else
static float clip(float x, float lo, float hi) { return fminf(fmaxf(lo, x), hi); }
#endif
#ifndef KORN_STREAM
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

#define PROJECTION_SIZE(in, out) (((in) + 1) * (out))
#elif defined(KORN_FAST)
#include "fast.h"
#else
#define PROJECTION_SIZE(in, out) (1 + 16 * (out))

// Each palette holds all original weights in a row, followed by its bias.
// Keep the same four accumulators and summation order as dense inference.
static void flash_linear(const float *w, int in, int out, const float *x, float *y) {
    const unsigned char *ix = codes + (int)*w++;
    int stride = in == 112 && out == 112 ? 32 : 16;
    for (int i = 0; i < out; ++i, w += stride) {
        float a = 0, b = 0, c = 0, d = 0;
        for (int j = 0; j < in; j += 4) {
            if (stride == 16) {
                int p = *ix++, q = *ix++;
                a += x[j] * w[p & 15];
                b += x[j + 1] * w[p >> 4];
                c += x[j + 2] * w[q & 15];
                d += x[j + 3] * w[q >> 4];
            } else {
                a += x[j] * w[*ix++];
                b += x[j + 1] * w[*ix++];
                c += x[j + 2] * w[*ix++];
                d += x[j + 3] * w[*ix++];
            }
        }
        y[i] = w[stride - 1] + (a + b + c + d);
    }
}
#endif

// Affine projections are stored as rows followed by one bias per output.
static void linear(const float *w, int in, int out, const float *x, float *y) {
#ifdef KORN_STREAM
    if (out > 4) {
#ifdef KORN_FAST
        vector_linear(w, in, out, x, y, 0);
#else
        flash_linear(w, in, out, x, y);
#endif
        return;
    }
#endif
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

static void residual(const float *up, const float *mix, int width, int hidden,
                     float *r, const float *center, float *out) {
    const float *down = up + PROJECTION_SIZE(width, hidden);
    float h[MAX_EXPANSION];
    linear(up, width, hidden, r, h);
    for (int j = 0; j < hidden; j++)
#ifdef KORN_FAST
        h[j] = swish(h[j]);
#else
        h[j] /= 1 + expf(-1.6f * h[j]);
#endif
    linear(down, hidden, width, h, r);
    for (int j = 0; j < width; j++)
        out[j] = center[j] + mix[j] * r[j];
}

// Temporal taps are layer-specific. The larger pointwise projections are shared.
static void stack(const float *layer, const float *matrices, int width, int hidden, int groups,
                  const int *steps, float *x, int n, float *tmp) {
    int up_size = PROJECTION_SIZE(width, hidden);
    int stride = up_size + PROJECTION_SIZE(hidden, width);
    for (int l = 0; steps[l]; l++, layer += 8 * width) {
        int d = steps[l];
        const float *up = matrices + (l % groups) * stride;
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
            float *center = x + i * width;
            residual(up, mix, width, hidden, tmp + i * width, center, center);
        }
    }
    for (int i = 0; i < n; i++)
        normalize(x + i * width, width);
}

#endif
