#include "renderer.h"
#include "phase.h"
#ifdef KORN_DSP
#include "dsps_fft2r.h"
#include "esp_heap_caps.h"
#endif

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

#if defined(KORN_FAST) && !defined(KORN_DSP)
#define KORN_FIXED_FFT
typedef struct { int32_t re, im; } Fixed;
#endif

typedef struct {
#ifdef KORN_STREAM
    Spectrum queue[3];
#endif
#ifdef KORN_FAST
    uint32_t cycles;
#else
    double cycles;
#endif
    uint32_t seed;
    float window[WINDOW], tail[HISTORY];
#ifndef KORN_FIXED_FFT
    float kernel[128];
#endif
    float minimum[256], residual[65];
    Complex previous[HISTORY];
#ifdef KORN_DSP
    _Alignas(16) Complex bins[FFT];
#elif defined(KORN_FIXED_FFT)
    Complex bins[FFT];
    Fixed work[FFT], roots[FFT / 2];
#else
    Complex bins[FFT], roots[FFT / 2];
#endif
    int16_t pcm[HOP];
} Renderer;

static Complex multiply(Complex a, Complex b) {
    return (Complex){a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}

#ifdef KORN_DSP
static void forward(Complex *data, int size) {
    dsps_fft2r_fc32_aes3((float *)data, size);
    dsps_bit_rev2r_fc32((float *)data, size);
}

static void fft(Renderer *s, int inverse) {
    // Conjugating the input suffices because overlap() uses only the real output.
    if (inverse)
        for (int i = 0; i < FFT; ++i) s->bins[i].im = -s->bins[i].im;
    forward(s->bins, FFT);
}
#else
#ifdef KORN_FIXED_FFT
// C3 has no hardware float. Use Q30 roots, retaining enough headroom for
// the largest possible unscaled FFT sum of both complex components.
typedef Fixed Bin;
static Bin rotate(Bin a, Bin b) {
    int64_t re = (int64_t)a.re * b.re - (int64_t)a.im * b.im;
    int64_t im = (int64_t)a.re * b.im + (int64_t)a.im * b.re;
    return (Bin){(int32_t)((re + (1 << 29)) >> 30), (int32_t)((im + (1 << 29)) >> 30)};
}

static void transform(Renderer *s, int size, int inverse) {
    Bin *x = s->work;
    float peak = 1.e-12f;
    for (int i = 0; i < size; ++i) {
        float re = fabsf(s->bins[i].re), im = fabsf(s->bins[i].im);
        if (re > peak) peak = re;
        if (im > peak) peak = im;
    }
    float scale = (float)(1 << 29) / (peak * size);
    for (int i = 0; i < size; ++i)
        x[i] = (Bin){(int32_t)(s->bins[i].re * scale), (int32_t)(s->bins[i].im * scale)};
#else
typedef Complex Bin;
#define rotate multiply
static void fft(Renderer *s, int inverse) {
    const int size = FFT;
    Bin *x = s->bins;
#endif
    for (int i = 1, j = 0; i < size; ++i) {
        int bit = size / 2;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            Bin tmp = x[i];
            x[i] = x[j];
            x[j] = tmp;
        }
    }
    for (int width = 2; width <= size; width *= 2) {
        int half = width / 2;
        for (int j = 0; j < half; ++j) {
            Bin w = s->roots[j * (FFT / width)];
            if (inverse) w.im = -w.im;
            for (int i = j; i < size; i += width) {
                Bin a = x[i], b = rotate(x[i + half], w);
                x[i] = (Bin){a.re + b.re, a.im + b.im};
                x[i + half] = (Bin){a.re - b.re, a.im - b.im};
            }
        }
    }
#ifdef KORN_FIXED_FFT
    float norm = 1.f / scale;
    for (int i = 0; i < size; ++i)
        s->bins[i] = (Complex){x[i].re * norm, x[i].im * norm};
#endif
}

#ifdef KORN_FIXED_FFT
static void fft(Renderer *s, int inverse) { transform(s, FFT, inverse); }
#endif
#endif

static Complex excite(Renderer *s, const Spectrum *a, const Spectrum *b, int j) {
#ifdef KORN_FAST
    // Wrapping phase in turns avoids software double precision per sample.
    float t = j * (1.f / HOP);
    float hz = a->hz + t * (b->hz - a->hz);
    float voiced = a->voiced + t * (b->voiced - a->voiced);
    s->cycles += (uint32_t)(hz * (4294967296.f / TTS_RATE) + .5f);
    float tone = 0;
    if (voiced && s->cycles) {
        int k = (int)(11000.f / hz);
        float x = (int32_t)s->cycles * (float)(PI / 4294967296.);
        float sum = phase_sinf(k * x) * phase_sinf((k + 1) * x) / phase_sinf(x);
        tone = sum * sqrtf(2.f / k) * voiced;
    }
#else
    double t = j / (double)HOP;
    double hz = a->hz + t * ((double)b->hz - a->hz);
    double voiced = a->voiced + t * ((double)b->voiced - a->voiced);
    s->cycles += hz / (double)TTS_RATE;
    if (s->cycles >= 1) s->cycles -= 1;

    // Sum the sine harmonics around the nearest cycle boundary.
    int k = (int)(11000 / hz);
    double x = PI * (s->cycles > .5 ? s->cycles - 1 : s->cycles);
    double sum = x == 0 ? 0 : phase_sin(k * x) * phase_sin((k + 1) * x) / phase_sin(x);

    float tone = (float)(sum * sqrt(2. / k) * voiced);
#endif
    uint32_t r = s->seed;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    s->seed = r;
    float noise = ((float)r / 2147483648.f - 1) * sqrtf(3.f);
    return (Complex){tone, noise};
}

#ifdef KORN_FAST
static void phase_fft(Renderer *s) {
#ifdef KORN_DSP
    forward(s->bins, 512);
#else
    transform(s, 512, 0);
#endif
}
#endif

static void minimum_phase(Renderer *s, const float *h) {
#ifdef KORN_FAST
    // The mirrored envelope is even. Its real Fourier coefficients, extended
    // with odd symmetry, yield the negative Hilbert transform in the imaginary part.
    Complex *x = s->bins;
    for (int i = 0; i < 512; ++i)
        x[i] = (Complex){h[i < 256 ? i : i == 256 ? 255 : 512 - i], 0};
    phase_fft(s);
    x[0] = x[256] = (Complex){0};
    for (int i = 1; i < 256; ++i) {
        x[i].im = 0;
        x[512 - i] = (Complex){-x[i].re, 0};
    }
    phase_fft(s);
    for (int i = 0; i < 256; ++i) s->minimum[i] = x[i].im / 512;
#else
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
#endif
}

static float interpolate(const float *values, int k, int step, int last) {
    int j = k / step;
    if (j >= last) return values[last];
    float t = (float)(k % step) / (float)step;
    return (1 - t) * values[j] + t * values[j + 1];
}

#ifdef KORN_FAST
// Convert bounded log gains to linear amplitude. Keep the small remainder
// within half of ln(2) so the polynomial is accurate to float precision.
static inline float amplitude(float x) {
    int e = (int)(x * 1.44269504f + (x < 0 ? -.5f : .5f));
    float r = (x - e * .693359375f) + e * .00021219444f;
    union { uint32_t u; float f; } scale = {.u = (uint32_t)(e + 127) << 23};
    float p = 1.f / 720;
    p = p * r + 1.f / 120;
    p = p * r + 1.f / 24;
    p = p * r + 1.f / 6;
    p = p * r + .5f;
    return scale.f * (1 + r * (1 + r * p));
}
#else
#define amplitude expf
#endif

static void filter(Renderer *s, const Spectrum *frame) {
#ifndef KORN_FAST
    minimum_phase(s, frame->harmonic);
#endif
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
        float gain = amplitude(interpolate(frame->harmonic, k, 2, 255));
        float noise = amplitude(interpolate(frame->noise, k, 4, 127));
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
#ifndef KORN_DSP
    for (int i = 0; i < FFT / 2; ++i) {
        double angle = -2 * PI * i / (double)FFT;
#ifdef KORN_FIXED_FFT
        s->roots[i] = (Fixed){(int32_t)lrint(phase_cos(angle) * (1 << 30)),
                              (int32_t)lrint(phase_sin(angle) * (1 << 30))};
#else
        s->roots[i] = (Complex){(float)phase_cos(angle), (float)phase_sin(angle)};
#endif
    }
#ifndef KORN_FAST
    for (int d = 1; d < 256; d += 2) s->kernel[d / 2] = (float)(-1. / (256 * phase_tan(PI * d / 512)));
#endif
#endif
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
#ifdef KORN_DSP
    if (!dsps_fft2r_initialized && dsps_fft2r_init_fc32(NULL, FFT) != ESP_OK) return -2;
    Renderer *s = heap_caps_aligned_calloc(16, 1, sizeof *s, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    Renderer *s = calloc(1, sizeof *s);
#endif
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
#ifdef KORN_FAST
        // The phase transform reuses the FFT buffer before analysis.
        minimum_phase(s, s->queue[i ? 0 : 1].harmonic);
#endif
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
