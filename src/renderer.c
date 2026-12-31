#include "renderer.h"
#include "phase.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { HOP = 192 };
enum { WINDOW = 4 * HOP, HISTORY = WINDOW - HOP, FFT = 1024, PAD = (FFT - WINDOW) / 2 };
static const double PI = 3.14159265358979323846;
_Static_assert(TTS_RATE == 24000 && (int)TTS_BLOCK >= HOP, "Incompatible PCM format");

typedef struct {
    float re, im;
} Complex;

typedef struct {
#ifdef KORN_STREAM
    Spectrum queue[3];
#endif
    double cycles;
    uint32_t seed;
    float window[WINDOW], tail[HISTORY];
    float kernel[128], minimum[256], residual[65];
    Complex previous[HISTORY], bins[FFT], roots[FFT / 2];
    int16_t pcm[HOP];
} Renderer;

static Complex multiply(Complex a, Complex b) {
    return (Complex){a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}

static void fft(Renderer *s, int inverse) {
    Complex *x = s->bins;
    for (int i = 1, j = 0; i < FFT; ++i) {
        int bit = FFT / 2;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            Complex tmp = x[i];
            x[i] = x[j];
            x[j] = tmp;
        }
    }
    for (int width = 2; width <= FFT; width *= 2) {
        int half = width / 2;
        for (int j = 0; j < half; ++j) {
            Complex w = s->roots[j * (FFT / width)];
            if (inverse) w.im = -w.im;
            for (int i = j; i < FFT; i += width) {
                Complex a = x[i], b = multiply(x[i + half], w);
                x[i] = (Complex){a.re + b.re, a.im + b.im};
                x[i + half] = (Complex){a.re - b.re, a.im - b.im};
            }
        }
    }
}

static Complex excite(Renderer *s, const Spectrum *a, const Spectrum *b, int j) {
    double t = j / (double)HOP;
    double hz = a->hz + t * ((double)b->hz - a->hz);
    double voiced = a->voiced + t * ((double)b->voiced - a->voiced);
    s->cycles += hz / (double)TTS_RATE;
    if (s->cycles >= 1) s->cycles -= 1;

    // Sum the sine harmonics around the nearest cycle boundary.
    int k = (int)(11000 / hz);
    double x = PI * (s->cycles > .5 ? s->cycles - 1 : s->cycles);
    double sum = x == 0 ? 0 : phase_sin(k * x) * phase_sin((k + 1) * x) / phase_sin(x);

    uint32_t r = s->seed;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    s->seed = r;
    float noise = ((float)r / 2147483648.f - 1) * sqrtf(3.f);
    return (Complex){(float)(sum * sqrt(2. / k) * voiced), noise};
}

static void minimum_phase(Renderer *s, const float *h) {
    // Negative discrete Hilbert transform. Pair opposite odd offsets and
    // reflect across DC and Nyquist, with h[255] repeated at Nyquist.
    for (int i = 0; i < 256; ++i) {
        double phase = 0;
        for (int d = 1; d < 256; d += 2) {
            int right = i + d;
            if (right > 256) right = 512 - right;
            if (right == 256) right = 255;
            phase += s->kernel[d / 2] * (h[abs(i - d)] - h[right]);
        }
        s->minimum[i] = (float)phase;
    }
}

static float interpolate(const float *values, int k, int step, int last) {
    int j = k / step;
    if (j >= last) return values[last];
    float t = (float)(k % step) / (float)step;
    return (1 - t) * values[j] + t * values[j + 1];
}

static void filter(Renderer *s, const Spectrum *frame) {
    minimum_phase(s, frame->harmonic);
    // The extra control at index 64 remains zero.
    memcpy(s->residual, frame->phase, sizeof frame->phase);

    // One complex FFT carries the two real excitation signals.
    fft(s, 0);
    for (int k = 0; k <= FFT / 2; ++k) {
        int mirror = (FFT - k) % FFT;
        Complex a = s->bins[k], b = s->bins[mirror];
        Complex h = {.5f * (a.re + b.re), .5f * (a.im - b.im)};
        Complex n = {.5f * (a.im + b.im), .5f * (b.re - a.re)};
        float angle = interpolate(s->minimum, k, 2, 255) + interpolate(s->residual, k, 4, 64);
        float gain = expf(interpolate(frame->harmonic, k, 2, 255));
        float noise = expf(interpolate(frame->noise, k, 4, 127));
        Complex y = multiply(h, (Complex){gain * phase_cosf(angle), gain * phase_sinf(angle)});
        y.re += noise * n.re;
        y.im += noise * n.im;
        if (k == mirror) y.im = 0;
        s->bins[k] = y;
        s->bins[mirror] = (Complex){y.re, -y.im};
    }
    fft(s, 1);
}

static void prepare(Renderer *s) {
    s->seed = 732871;
    for (int i = 0; i < WINDOW; ++i) {
        double w = phase_sin(PI * (i + .5) / (double)WINDOW);
        s->window[i] = (float)(w * w);
    }
    for (int i = 0; i < FFT / 2; ++i) {
        double angle = -2 * PI * i / (double)FFT;
        s->roots[i] = (Complex){(float)phase_cos(angle), (float)phase_sin(angle)};
    }
    for (int d = 1; d < 256; d += 2) s->kernel[d / 2] = (float)(-1. / (256 * phase_tan(PI * d / 512)));
}

static void analyse(Renderer *s, const Spectrum *a, const Spectrum *b, int first) {
    memset(s->bins, 0, sizeof s->bins);
    for (int j = 0; j < WINDOW; ++j) {
        Complex x;
        if (j < HISTORY)
            x = s->previous[j];
        else if (!a)
            x = (Complex){0};
        else {
            // The model predicts excitation at hop centres, filters at boundaries.
            int k = j - HISTORY - HOP / 2;
            x = k < 0 ? excite(s, first ? a : a - 1, a, k + HOP) : excite(s, a, b, k);
        }
        if (j >= HOP) s->previous[j - HOP] = x;
        s->bins[PAD + j] = (Complex){x.re * s->window[j], x.im * s->window[j]};
    }
}

static void overlap(Renderer *s) {
    // Four overlapping squared-sine windows have a squared sum of 1.5.
    for (int j = 0; j < WINDOW; ++j) {
        float y = s->bins[PAD + j].re * s->window[j] / (float)FFT;
        if (j < HISTORY) y += s->tail[j];
        if (j < HOP)
            s->pcm[j] = (int16_t)lrintf(32000 * tanhf((y / 1.5f) * .18f));
        else
            s->tail[j - HOP] = y;
    }
}

#ifdef KORN_STREAM
int render_stream(NextFrame next, void *state, int count, TtsSink sink, void *user) {
#else
int render(const Spectrum *frames, int count, TtsSink sink, void *user) {
#endif
    if (count <= 0) return 0;
    Renderer *s = calloc(1, sizeof *s);
    if (!s) return -2;
    prepare(s);

    // Hop i enters on the right. The center is i-1 and the completed hop is i-3.
    int status = 0;
    size_t n = (size_t)count;
#ifdef KORN_STREAM
    next(state, 0, s->queue + 2);
#endif
    for (size_t i = 0; i < n + 3; ++i) {
#ifdef KORN_STREAM
        if (i <= n) {
            s->queue[0] = s->queue[1];
            s->queue[1] = s->queue[2];
        }
        if (i + 1 < n) next(state, (int)i + 1, s->queue + 2);
        const Spectrum *a = i < n ? s->queue + 1 : NULL;
        const Spectrum *b = i + 1 < n ? s->queue + 2 : a;
        analyse(s, a, b, i == 0);
        filter(s, s->queue + (i ? 0 : 1));
#else
        const Spectrum *a = i < n ? frames + i : NULL;
        const Spectrum *b = i + 1 < n ? a + 1 : a;
        analyse(s, a, b, i == 0);
        size_t center = i ? i - 1 : 0;
        filter(s, &frames[center < n ? center : n - 1]);
#endif
        overlap(s);
        if (i >= 3 && sink(user, s->pcm, HOP)) {
            status = -1;
            break;
        }
    }
    free(s);
    return status;
}
