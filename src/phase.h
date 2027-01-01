#ifndef TTS_PHASE_H
#define TTS_PHASE_H

#include <math.h>

#ifdef KORN_FAST
#define phase_sin sin
#define phase_cos cos
#define phase_tan tan
// The oscillator and the minimum phase filter have bounded arguments.
// Reduce by a split 2*pi before evaluating on [-pi/2, pi/2].
static inline float phase_sinf(float a) {
    float x = fabsf(a);
    int n = (int)(x * .15915494309f + .5f);
    x = (x - n * 6.28125f) - n * .00193530718f;
    if (x > 1.57079633f) x = 3.14159265f - x;
    if (x < -1.57079633f) x = -3.14159265f - x;
    float y = x * x;
    float p = -2.50521084e-8f;
    p = p * y + 2.75573192e-6f;
    p = p * y - 1.98412698e-4f;
    p = p * y + 8.33333333e-3f;
    p = p * y - 1.66666667e-1f;
    return (a < 0 ? -x : x) * (1 + y * p);
}
static inline float phase_cosf(float x) { return phase_sinf(x + 1.57079633f); }
#elif defined(__wasm__)
// All synthesis phases are small (< 1024 radians). Fold to [-pi/2, pi/2]
// before evaluating the sine series. This avoids shipping the general
// large-argument reduction tables and kernels in the browser.
static inline double phase_sin(double x) {
    const double pi = 3.141592653589793;
    x -= nearbyint(x / (2 * pi)) * (2 * pi);
    if (x > pi / 2) x = pi - x;
    if (x < -pi / 2) x = -pi - x;
    double y = x * x;
    double v = 1.0 / 355687428096000.;
    v = v * y - 1.0 / 1307674368000.;
    v = v * y + 1.0 / 6227020800.;
    v = v * y - 1.0 / 39916800.;
    v = v * y + 1.0 / 362880.;
    v = v * y - 1.0 / 5040.;
    v = v * y + 1.0 / 120.;
    v = v * y - 1.0 / 6.;
    return x * (1 + v * y);
}
static inline double phase_cos(double x) { return phase_sin(x + 1.5707963267948966); }
static inline double phase_tan(double x) { return phase_sin(x) / phase_cos(x); }
static inline float phase_sinf(float x) { return (float)phase_sin(x); }
static inline float phase_cosf(float x) { return (float)phase_cos(x); }
#else
#define phase_sin sin
#define phase_cos cos
#define phase_tan tan
#define phase_sinf sinf
#define phase_cosf cosf
#endif
#endif
