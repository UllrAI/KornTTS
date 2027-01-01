#include "acoustic.h"
#include "renderer.h"
#include "phase.h"
#include "rhotic.h"

enum { EN_P = 30, EN_T = 34, EN_K = 25 };

#ifdef KORN_FAST
#if defined(__XTENSA__) && !defined(KORN_LOW_RAM)
#define KORN_FAST_DATA __attribute__((aligned(16), section(".dram1.korn")))
#else
#define KORN_FAST_DATA _Alignas(16)
#endif
#include "fast_weights.h"
#elif defined(KORN_STREAM)
#include "flash_weights.h"
#else
#include "weights.h"
#endif
enum { WIDTH = 96, DEPTH = 112, MAX_EXPANSION = 192, E_GROUPS = 2, P_GROUPS = 1, D_GROUPS = 2 };
enum { LIMIT = 3 * PHRASE_LIMIT + 2, EN_OFFSET = 225 };
#include "layers.h"

typedef struct {
    int id, length, suffix, breath, repeat;
} Phone;

#include "envelope.h"
#ifdef KORN_STREAM
typedef struct { float hz, voiced; } Pitch;
#else
typedef Spectrum Pitch;
#endif
#include "rhythm.h"

typedef struct {
    Phone phones[LIMIT];
#ifdef KORN_STREAM
    float *features, *scratch;
#else
    float features[LIMIT * WIDTH], scratch[LIMIT * WIDTH];
#endif
} Sentence;

#ifdef KORN_STREAM
const float *load_acoustic_model(void) { return flash_model; }
#else
float *load_acoustic_model(void) { return unpack(packed, PARAM_COUNT); }
#endif

static int tokenize(Phone *p, const Unit *u, int n, int flat) {
    int k = 0;
    p[k++].id = 0;
    for (int i = 0; i < n; ++i) {
        // One short boundary inside the same acoustic prediction.
        if (i && u[i - 1].english != u[i].english && u[i - 1].pause < 95)
            p[k++].id = 0;
        if (u[i].english) {
            p[k++].id = EN_OFFSET + 4 * u[i].id + 2 * u[i].stress + u[i].word;
            if (u[i].pause >= 95 && i + 1 < n) p[k++].id = 4;
            continue;
        }
        int start = sounds[2 * u[i].id], end = sounds[2 * u[i].id + 1];
        int repeat = !flat && u[i].repeat;
        if (start) p[k++] = (Phone){.id = start, .repeat = repeat};
        int suffix = !flat && i && !u[i - 1].pause && rhotic(u, i - 1, n);
        int tone = flat ? 1 : suffix ? 5 : u[i].tone;
        p[k++] = (Phone){.id = end + tone - 1, .suffix = suffix, .repeat = repeat};
        if (u[i].pause >= 95 && i + 1 < n) p[k++].id = 4;
    }
    p[k++].id = u[n - 1].question ? 8 : u[n - 1].exclamation ? 2 : 5;
    p[k++].id = 0;
    return k;
}

// Within one 40-syllable group, reserve the most useful pause for an inhalation.
// Compare learned pause length with the speech time available on both sides.
static int group_pauses(Phone *p, int n, int total, float speed) {
    int best = -1;
    float highest = 0;
    for (int i = 0, left = 0; i < n; ++i) {
        int size = p[i].length;
        if (p[i].id == 4) {
            int right = total - left - size;
            float balance = fminf(left, right) * speed;
            float score = balance + 2 * size * speed;
            if (balance > 58 && score > highest) {
                highest = score;
                best = i;
            }
        }
        left += size;
    }
    if (best >= 0) p[best].breath = 1;
    for (int i = 1; i < n; ++i) {
        if (p[i].id != 4 || p[i].breath) continue;
        int old = p[i].length;
        p[i].length = (int)fmaxf(1, roundf(.68f * old));
        total -= old - p[i].length;
        // A linking pause needs less pre-boundary vowel lengthening.
        if (p[i - 1].length * speed > 11) {
            p[i - 1].length--;
            total--;
        }
    }
    return total;
}

static void context(const float *w, Sentence *s, int n) {
    static const int dilations[] = {1, 2, 4, 8, 1, 2, 0};
    int mark = s->phones[n - 2].id;
    for (int i = 0; i < n; ++i) {
        int id = s->phones[i].id, end = n - 1 - i;
        int tone = id >= 30 ? 1 + (id - 30) % 5 : 0;
        if (id >= EN_OFFSET) {
            // English reuses the tone table for word onset and stress.
            tone = 6 + (id - EN_OFFSET) % 4;
        }
        id = spectral_id(id);
        int ask = mark == 8 && end;
        float attr[] = {ask,
                        mark == 2 && end,
                        fmaxf(0, 1 - i / 32.f),
                        fmaxf(0, 1 - end / 32.f),
                        ask * fmaxf(0, 1 - (end - 1) / 16.f),
                        fmaxf(0, 1 - end / 8.f)};
        for (int j = 0; j < WIDTH; ++j) {
            float v = w[W_PHONE + id * WIDTH + j] + w[W_TONE + tone * WIDTH + j];
            for (int k = 0; k < 6; ++k)
                v += w[W_ATTR + k * WIDTH + j] * attr[k];
            s->features[i * WIDTH + j] = v;
        }
    }
    stack(w + W_E_LAYERS, w + W_E_MATRICES, WIDTH, 2 * WIDTH, E_GROUPS, dilations,
          s->features, n, s->scratch);
}

static int encode(const float *w, Sentence *s, int n, float speed, int mixed) {
    context(w, s, n);
    int total = 0;
    float elapsed = 0;
    for (int i = 0; i < n; ++i) {
        float d;
        linear(w + W_DURATION, WIDTH, 1, s->features + i * WIDTH, &d);
        float length = beat(s->phones[i].id, i == n - 3, s->phones[i].repeat,
                            clip(expm1f(d + 1.95f), 2, 40));
        if (!s->phones[i].id && i && i + 1 < n) length = fmaxf(speed, 1.45f);
        if (mixed && s->phones[i].id >= EN_OFFSET)
            length = 1.08f * mixed_length(s->phones[i].id, length);
        if (s->phones[i].suffix) length = fminf(4, length);
        if (i + 1 < n && s->phones[i + 1].suffix) length = fmaxf(2, roundf(length * .82f));
        if (s->phones[i].repeat) {
            // Shorten the repeated attack more than a phrase-final vowel.
            float weight = s->phones[i].id < 30 ? .77f : i == n - 3 ? .90f : .84f;
            length = fmaxf(2, length * weight);
        }
        elapsed += length / speed;
        s->phones[i].length = (int)roundf(elapsed) - total;
        total += s->phones[i].length;
    }
    return group_pauses(s->phones, n, total, speed);
}

static void expand_step(const float *w, const float *features, int j, int d, float *out) {
    const float pi = 3.14159265359f;
    float x[WIDTH + 8];
    memcpy(x, features, WIDTH * sizeof(float));
    float b = (j + .5f) / d;
    float time[] = {2 * b - 1,
                    logf(d / 10.f),
                    fmaxf(0, 1 - b * d / 4),
                    fmaxf(0, 1 - (1 - b) * d / 4),
                    phase_cosf(pi * b),
                    phase_sinf(pi * b),
                    phase_sinf(2 * pi * b),
                    phase_cosf(2 * pi * b)};
    memcpy(x + WIDTH, time, sizeof time);
    linear(w + W_EXPAND, WIDTH + 8, WIDTH, x, out);
}

static void smooth_pitch(Pitch *frames, const float *tmp, int n) {
    // Smooth log pitch only over voiced neighbours, then restore contour range.
    for (int i = 0; i < 2 * n; ++i) {
        float sum = 0, weight = 0;
        for (int k = -2; k <= 2; ++k) {
            if (i + k < 0 || i + k >= 2 * n || !frames[i + k].voiced) continue;
            sum += (3 - abs(k)) * tmp[i + k];
            weight += 3 - abs(k);
        }
        float lf = frames[i].voiced ? .55f * tmp[i] + .45f * sum / weight : tmp[i];
        float contour = .292f + 1.055f * (lf - .3f);
        frames[i].hz = contour;
    }
}

static const int prosody_steps[] = {1, 2, 4, 1, 0};
static const int decoder_steps[] = {1, 2, 4, 1, 2, 3, 1, 0};

#ifndef KORN_STREAM
static void expand(const float *w, const Sentence *s, int n, float *a, float *tmp,
                   Spectrum *frames) {
    for (int i = 0, t = 0; t < n; ++i) {
        int d = s->phones[i].length;
        for (int j = 0; j < d; ++j, ++t)
            expand_step(w, s->features + i * WIDTH, j, d, a + t * WIDTH);
    }
    stack(w + W_P_LAYERS, w + W_P_MATRICES, WIDTH, 2 * WIDTH, P_GROUPS, prosody_steps, a, n, tmp);
    if (!frames) return;
    for (int i = 0; i < n; ++i) {
        float z[4];
        linear(w + W_PROSODY, WIDTH, 4, a + i * WIDTH, z);
        for (int j = 0; j < 2; ++j) {
            Spectrum *f = frames + 2 * i + j;
            tmp[2 * i + j] = .30f + z[2 * j] / 3;
            f->voiced = z[2 * j + 1] > 0;
        }
    }
    smooth_pitch(frames, tmp, n);
}
#endif

static void intonation(const Phone *p, int tokens, Pitch *f, int n) {
    // Mark questions on the last voiced syllable, not during the padded release.
    int end = n - 2 * (p[tokens - 1].length + p[tokens - 2].length);
    int mark = p[tokens - 2].id;
    if (mark == 8) {
        int span = 2 * p[tokens - 3].length;
        for (int i = 0; i < span; ++i) {
            float t = (i + .5f) / span;
            f[end - span + i].hz += .082f * t * t;
        }
    } else if (mark == 2) {
        // Give the stressed peaks a little more room while retaining lexical tones.
        for (int i = 0; i < end; ++i)
            f[i].hz += .036f + .086f * clip(f[i].hz - .26f, -.36f, .52f);
    }
}

static void condition_step(const float *w, const float *a, const Pitch *f, float *prev,
                           int first, float *out) {
    float cur[WIDTH + 10], in[WIDTH + 12];
    memcpy(cur, a, WIDTH * sizeof(float));
    cur[WIDTH] = f->voiced;
    for (int j = 0; j < 4; ++j) {
        float angle = f->hz * (j + 1) * 1.570796327f;
        cur[WIDTH + 1 + j] = phase_sinf(angle) * f->voiced;
        cur[WIDTH + 5 + j] = phase_cosf(angle) * f->voiced;
    }
    cur[WIDTH + 9] = f->hz * f->voiced;
    if (first) memcpy(prev, cur, sizeof cur);
    for (int j = 0; j < WIDTH + 10; ++j)
        in[j] = .5f * (prev[j] + cur[j]);
    in[WIDTH + 10] = cur[WIDTH];
    in[WIDTH + 11] = prev[WIDTH];
    memcpy(prev, cur, sizeof cur);
    linear(w + W_INPUT, WIDTH + 12, DEPTH, in, out);
}

#ifndef KORN_STREAM
static void condition(const float *w, const float *a, Spectrum *frames, int n, float *x,
                      float *tmp) {
    float prev[WIDTH + 10] = {0};
    for (int i = 0; i < n; ++i)
        condition_step(w, a + (i / 2) * WIDTH, frames + i, prev, !i, x + i * DEPTH);
    stack(w + W_D_LAYERS, w + W_D_MATRICES, DEPTH, MAX_EXPANSION, D_GROUPS,
          decoder_steps, x, n, tmp);
}
#endif

static void band(const float *w, const float *code, int rank, float *y, int n) {
#ifdef KORN_FAST
    vector_linear(w, rank, n, code, y, 1);
#else
    memcpy(y, w + rank * n, (size_t)n * sizeof(float));
    for (int i = 0; i < rank; ++i)
        for (int j = 0; j < n; ++j)
            y[j] += code[i] * w[i * n + j];
#endif
}

static float sample(const float *x, int n, float index) {
    float pos = clip(index, 0, n - 1);
    int k = (int)pos;
    return k == n - 1 ? x[k] : x[k] + (x[k + 1] - x[k]) * (pos - k);
}

// Adjust resonance and glottal range separately. Move frication less than harmonic peaks.
static float preset_hz(float hz, Preset preset) {
    if (!preset) return hz;
#ifdef KORN_STREAM
    if (preset->pitch_octaves == 0 && preset->pitch_range == 1) return hz;
    float target = preset->pitch_octaves + log2f(hz / 245) * preset->pitch_range;
#else
    float pitch = log2f(hz / 245);
    float target = preset == 1 ? -1 + pitch * .84f : .33f + pitch * 1.04f;
#endif
    return clip(245 * exp2f(target), 64, 555);
}

static float decode_hz(float hz, TtsOptions opt, Preset preset, int english, int mixed) {
    hz = opt.flat ? opt.pitch_hz : clip(200 * exp2f(hz) * opt.pitch_hz / 225, 68, 560);
    if (english && !opt.flat) hz *= mixed ? 1.12f : .86f;
    return preset_hz(hz, preset);
}

static void timbre(Spectrum *f, Preset preset) {
    if (!preset) return;
    Spectrum original = *f;
#ifdef KORN_STREAM
    float scale = preset->formant_scale;
    float slope = preset->tilt, knee = preset->tilt_knee, gain = preset->gain;
    if (scale == 1 && !slope && !gain) return;
#else
    int male = preset == 1;
    float scale = male ? .855f : 1.14f;
#endif
    for (int j = 0; j < 256; ++j) {
        float k = j / scale;
        // Taper the warp toward Nyquist to avoid repeating the last bin.
        if (scale < 1 && j > 125) k = j + (125 / scale - 125) * (255 - j) / 130.f;
#ifdef KORN_STREAM
        float tilt = slope * fminf(j / knee, 1);
        f->harmonic[j] = sample(original.harmonic, 256, k) + tilt + gain;
#else
        float tilt = male ? -.35f * fminf(j / 55.f, 1) : .13f * fminf(j / 70.f, 1);
        f->harmonic[j] = sample(original.harmonic, 256, k) + tilt + (male ? .30f : -.03f);
#endif
        if (j % 2 == 0)
            f->noise[j / 2] = sample(original.noise, 128, (.32f * j + .68f * k) / 2) + tilt * .6f;
        if (j % 4 == 0) f->phase[j / 4] = sample(original.phase, 64, k / 4);
    }
}

#include "bridge.h"

static void decode_spectrum(const float *w, const float *z, Spectrum *f, Preset preset,
                            int english, int mixed) {
    band(w + W_BAND0, z, 56, f->harmonic, 256);
    band(w + W_BAND1, z + 56, 32, f->noise, 128);
    band(w + W_BAND2, z + 88, 24, f->phase, 64);
    // Match the unit-RMS generators and the renderer's fixed output gain.
    // Restore local formant contrast lost through regression.
    float h[256];
    for (int j = 0; j < 256; ++j) h[j] = clip(f->harmonic[j], -12, 6) - 4.35f;
    for (int j = 0; j < 256; ++j) {
        int r = j < 60 ? 6 : 9;
        float mean = .5f * (h[j > r ? j - r : 0] + h[j + r < 256 ? j + r : 255]);
        float edge = clip(h[j] - mean, -.85f, .68f);
        float mid = fmaxf(0, 1 - fabsf(j - 29.f) / 14);
        float body = fmaxf(0, 1 - fabsf(j - 38.f) / 10);
        float presence = fmaxf(0, 1 - fabsf(j - 90.f) / 55);
        f->harmonic[j] = h[j] + .16f * edge + .144f * mid - .162f * body + .12f * presence +
                         .052f * fminf(1, j / 64.f) - .03f;
    }
    for (int j = 0; j < 128; ++j)
        f->noise[j] = clip(f->noise[j], -11, 6) - 4.503f + .088f * fminf(1, 2 * j / 115.f);
    if (english) {
        for (int j = 0; j < 128; ++j) {
            float focus = fminf(1, j / 24.f) * fminf(1, (100 - j) / 30.f);
            f->noise[j] += f->voiced ? (mixed ? -.16f : -.15f)
                                     : (mixed ? .32f : .075f) * focus;
        }
        // Match the Mandarin phase response on voiced English frames in a mixed text.
        if (!mixed || !f->voiced) {
            for (int j = 0; j < 64; ++j)
                f->phase[j] += .004045f * j * j + 1.5f * atanf(.3075f * j) - 18.849556f;
        } else {
            for (int j = 0; j < 256; ++j)
                f->harmonic[j] += .05f + .32f * fminf(1, j / 50.f);
        }
    }
    timbre(f, preset);
}

#ifndef KORN_STREAM
static void decode(const float *w, float *x, Spectrum *frames, int n, TtsOptions opt,
                   Preset preset, int english, int mixed, const Phone *phones) {
    int stop = 2 * phones->length;
    for (int i = 0; i < n; ++i) {
        Spectrum *f = frames + i;
        if (i == stop) stop += 2 * (++phones)->length;
        if (mixed) english = phones->id >= EN_OFFSET;
        const float *z = x + i * DEPTH;
        f->hz = decode_hz(f->hz, opt, preset, english, mixed);
        decode_spectrum(w, z, f, preset, english, mixed);
    }
}

#endif

// Restore the brief bursts lost when the network averages English stop releases.
static void release_frame(const Phone *p, int m, Spectrum *f, int mixed) {
    if (p->id < EN_OFFSET) return;
    int d = 2 * p->length;
    int id = (p[0].id - EN_OFFSET) / 4;
    if (id != EN_P && id != EN_T && id != EN_K) return;
    float center = id == EN_P ? 11.f : id == EN_T ? (mixed ? 64.f : 52.f)
                                                   : (mixed ? 24.f : 22.f);
    int vowel = p[1].id >= EN_OFFSET && (p[1].id - EN_OFFSET) / 4 <= 16;
    int burst = mixed && vowel && d >= 7 ? 4 : vowel && d >= 5 ? 3 : 2;
    for (int j = 0; j < 128; ++j) {
        float freq = (j - center) / ((mixed ? .25f : .52f) * center);
        float release = (mixed ? -1.32f : -2.1f) - 1.45f * log10f(1 + freq * freq);
        // A short closure followed by a burst, then aspiration before a vowel.
        int offset = m - (d - burst);
        float *v = f->noise + j;
        *v = offset < 0 ? *v - 1.62f : fmaxf(*v, release + .5f - .75f * offset);
    }
}

static void attenuate(const Phone *p, int t, Spectrum *f, int pad) {
    if (p->id == 4 && !f->voiced) {
        float depth = p->breath ? .8f : 2.55f;
        float a = (t + .5f) / (2 * p->length);
        float reduction = depth * 4 * a * (1 - a);
        for (int j = 0; j < 128; ++j) f->noise[j] -= reduction;
    }
    if (pad) {
        for (int j = 0; j < 256; ++j) f->harmonic[j] = -30;
        for (int j = 0; j < 128; ++j) f->noise[j] = -30;
    }
}

#ifdef KORN_STREAM
#include "streaming.h"
#else
static void releases(const Phone *p, int tokens, Spectrum *frames, int mixed) {
    for (int k = 1, at = 2 * p[0].length; k < tokens - 2; ++k)
        for (int m = 0; m < 2 * p[k].length; ++m, ++at)
            release_frame(p + k, m, frames + at, mixed);
}

static void pauses(const Phone *p, int tokens, Spectrum *frames, int n) {
    int head = 2 * p[0].length - 1;
    int tail = 2 * p[tokens - 1].length - 1;
    for (int i = 0, at = 0; i < tokens; ++i)
        for (int m = 0; m < 2 * p[i].length; ++m, ++at)
            attenuate(p + i, m, frames + at, at < head || at >= n - tail);
}

int synthesize_phrase(const float *w, Preset preset, int mixed, TtsOptions opt, const Unit *u, int n,
                  TtsSink sink, void *user) {
    Sentence *s = calloc(1, sizeof *s);
    if (!s) return -2;
    int tokens = tokenize(s->phones, u, n, opt.flat);
    int transfer = 0;
    for (int k = 0; mixed && k < n; ++k) transfer |= u[k].english;
    int steps = encode(w, s, tokens, opt.speed, transfer);
    int count = 2 * steps;
    Spectrum *frames = malloc((size_t)count * sizeof *frames);
    size_t workspace = (size_t)steps * WIDTH + (2 + transfer) * (size_t)count * DEPTH;
    float *a = malloc(workspace * sizeof(float));
    int result = -2;
    if (frames && a) {
        float *x = a + steps * WIDTH, *tmp = x + count * DEPTH;
        expand(w, s, steps, a, tmp, frames);
        if (!opt.flat) intonation(s->phones, tokens, frames, count);
        if (!opt.flat) phrasing(s->phones, tokens, frames);
        if (transfer && !opt.flat) mixed_stress(s->phones, tokens, frames);
        condition(w, a, frames, count, x, tmp);
        project(w, s->phones, tokens, x, tmp, count);
        if (transfer) bridge(w, s, tokens, steps, a, frames, x, tmp);
        decode(w, x, frames, count, opt, preset, u->english, transfer, s->phones);
        if (transfer && !opt.flat) link_pitch(s->phones, tokens, frames);
        if (u->english || transfer) releases(s->phones, tokens, frames, transfer);
        if (transfer || !u->english) sustain(frames, count, opt.flat);
        pauses(s->phones, tokens, frames, count);
        result = render(frames, count, sink, user);
    }
    free(frames);
    free(a);
    free(s);
    return result;
}
#endif
