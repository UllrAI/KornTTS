// Signed byte dot products on the S3. Weights keep their original scale.
// Split each normalized activation into two signed bytes to retain 16-bit range.
#define PROJECTION_SIZE(in, out) (1 + 2 * (out))
#ifdef __XTENSA__
// ACCX accumulates 16 signed byte products while loading the next row slice.
// Finish with a plain MAC so neither input needs a guard vector.
static inline int dot8(const int8_t *x, const int8_t *w, int n) {
    int sum;
    __asm__ volatile(
        "wur.accx_0 %[zero]\n"
        "wur.accx_1 %[zero]\n"
        "ee.vld.128.ip q0, %[w], 16\n"
        "ee.vld.128.ip q1, %[x], 16\n"
        "loop %[count], 1f\n"
        "ee.vmulas.s8.accx.ld.ip q0, %[w], 16, q0, q1\n"
        "ee.vld.128.ip q1, %[x], 16\n"
        "1: ee.vmulas.s8.accx q0, q1\n"
        "rur.accx_0 %[sum]\n"
        : [sum] "=a" (sum), [x] "+&a" (x), [w] "+&a" (w)
        : [zero] "a" (0), [count] "a" (n / 16 - 1)
        : "memory");
    return sum;
}
static inline int nearest_int(float x) {
    int y;
    __asm__("round.s %0, %1, 0" : "=a" (y) : "f" (x));
    return y;
}
#else
static int nearest_int(float x) { return (int)lrintf(x); }
#endif

// SiLU(x) = max(x, 0) - |x| / (1 + exp(1.6 |x|)). Interpolate its smooth term.
static float swish(float x) {
    float positive = x > 0 ? x : 0;
    float t = fabsf(x) * 32;
    if (t >= 384) return positive;
    int i = nearest_int(t);
    float f = t - i;
    const float *a = swish_table + i;
    float d = .5f * f * ((a[2] - a[0]) + f * (a[2] + a[0] - 2 * a[1]));
    return positive - (a[1] + d);
}

static void vector_linear(const float *w, int in, int out, const float *x, float *y, int band) {
    int stride = (in + 15) & ~15;
    const int8_t *row = (const int8_t *)codes + (int)*w++;
    const float *bias = w + (band ? in : out);
#ifdef __XTENSA__
    _Alignas(16) int8_t hi[MAX_EXPANSION], lo[MAX_EXPANSION];
#else
    int16_t q[MAX_EXPANSION];
#endif
    float peak = 1e-12f;
    for (int j = 0; j < in; ++j) {
        float a = fabsf(band ? x[j] * w[j] : x[j]);
        if (a > peak) peak = a;
    }
    const float gain = 32639.f / peak, scale = peak * (1.f / 32639.f);
    for (int j = 0; j < in; ++j) {
        float a = (band ? x[j] * w[j] : x[j]) * gain;
        int v = nearest_int(a);
#ifdef __XTENSA__
        hi[j] = (v + 128) >> 8;
        lo[j] = (int8_t)v;
#else
        q[j] = (int16_t)v;
#endif
    }
#ifdef __XTENSA__
    for (int j = in; j < stride; ++j) hi[j] = lo[j] = 0;
#endif
    for (int i = 0; i < out; ++i, row += stride) {
#ifdef __XTENSA__
        int32_t sum = 256 * dot8(hi, row, stride) + dot8(lo, row, stride);
#else
        int32_t sum = 0;
        for (int j = 0; j < in; ++j) sum += q[j] * row[j];
#endif
        y[i] = bias[i] + sum * (band ? scale : scale * w[i]);
    }
}
