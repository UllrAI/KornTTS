// 24 -> 16 kHz. Two symmetric fractional-delay filters, sampled at half
// input intervals. Blackman-windowed sinc at 7 kHz, unity DC per phase.
#include <math.h>
#include <stdint.h>

enum { LOOKAHEAD = 30 };
typedef struct {
    int16_t history[64];
    unsigned count;
} Rate16;

static const float taps[2 * LOOKAHEAD] = {
    0.5833335504f, 0.5044971686f, 0.3060841889f, 0.0803901043f, -0.07815763458f,
    -0.1227310728f, -0.07204406001f, 0.01123264496f, 0.06411290176f, 0.05963461194f,
    0.01471411518f, -0.03071768986f, -0.04505305994f, -0.02460063871f, 0.009414624657f,
    0.03033155358f, 0.0257127152f, 0.003509699668f, -0.01723534352f, -0.0219176896f,
    -0.01002676515f, 0.006960363713f, 0.01592768625f, 0.01185216185f, 1.159222517e-17f,
    -0.009699815935f, -0.01066360824f, -0.003808949178f, 0.004479217728f, 0.007979040685f,
    0.005101794357f, -0.0008424023086f, -0.004987529109f, -0.004735549365f, -0.001177425136f,
    0.002450514885f, 0.003550396958f, 0.001899668474f, -0.0007072128687f, -0.002201557913f,
    -0.001791819577f, -0.0002333598634f, 0.001086660915f, 0.001302079906f, 0.0005575664157f,
    -0.0003597329724f, -0.0007591665464f, -0.0005164549292f, -9.144141166e-19f, 0.0003422446306f,
    0.0003319047477f, 0.0001027976313f, -0.0001025798045f, -0.0001507834816f, -7.663613212e-05f,
    9.547107188e-06f, 3.947748947e-05f, 2.311728522e-05f, 2.814887111e-06f, -1.622350377e-06f,
};

// Pass LOOKAHEAD final zeros once per utterance. The phase spans PCM packets.
static int convert16(Rate16 *r, int16_t input, int16_t *out) {
    unsigned n = r->count++;
    r->history[n & 63] = input;
    if (n < LOOKAHEAD) return 0;
    unsigned center = n - LOOKAHEAD, phase = center % 3;
    if (phase == 2) return 0;
    float sum = phase ? 0 : taps[0] * r->history[center & 63];
    for (unsigned j = 1 - phase; j < LOOKAHEAD; ++j) {
        int pair = r->history[(center - j) & 63] + r->history[(center + j + phase) & 63];
        sum += pair * taps[2 * j + phase];
    }
    *out = (int16_t)lrintf(fminf(32767, fmaxf(-32768, sum)));
    return 1;
}
