// Full-context inference with bounded convolution history. For dilation d,
// output t needs inputs t-2d ... t+2d. Feeding the last 2d missing inputs
// drains a layer using exactly the same zero padding as the dense stack.
#ifdef KORN_DSP
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#endif
enum { P_DELAY = 16, D_DELAY = 28, D_LAYERS = sizeof decoder_steps / sizeof *decoder_steps - 1 };
_Static_assert(D_LAYERS <= 8, "Guide mask needs a bit per layer");
#ifdef KORN_FAST
enum { BATCH = 4 };
#else
enum { BATCH = 1 };
#endif
_Static_assert(D_DELAY % BATCH == 0, "First decoder batch must start on a frame boundary");
typedef struct {
    Sentence sentence;
    float block[BATCH * DEPTH];
    float prosody[(2 * P_DELAY + 4) * WIDTH];
    float decoder[(2 * D_DELAY + 7) * DEPTH];
    float expanded[WIDTH], prev[WIDTH + 10];
    uint8_t *needed;
    int token, pos;
} Channel;

typedef struct {
    const float *w;
    Channel *main, *guide;
    Pitch *pitch, *output;
#ifdef KORN_FAST
    float *cache;
#endif
    Preset preset;
    int count, tokens, flat, english;
#ifdef KORN_DSP
    QueueHandle_t frames;
    SemaphoreHandle_t drained;
    atomic_bool cancel;
#endif
    Spectrum past, cur;
} Stream;

// Only English phones use the timbre guide. Walk the convolution taps
// backwards so every contributing frame (including Mandarin context) is kept.
static uint8_t *guide_mask(const Phone *phones, int tokens, int n) {
    uint8_t *mask = calloc(n, 1);
    if (!mask) return NULL;  // Fall back to computing the complete guide.
    for (int k = 0, i = 0; k < tokens; ++k) {
        int len = 2 * phones[k].length;
        if (phones[k].id >= EN_OFFSET) memset(mask + i, 1 << (D_LAYERS - 1), len);
        i += len;
    }
    for (int l = D_LAYERS - 1; l > 0; --l) {
        for (int i = 0; i < n; ++i) {
            if (!(mask[i] & (1 << l))) continue;
            for (int k = -2; k <= 2; ++k) {
                int t = i + k * decoder_steps[l];
                if (t >= 0 && t < n) mask[t] |= 1 << (l - 1);
            }
        }
    }
    return mask;
}

// Visit adjacent frames of the same layer together to keep its coefficients
// and taps in cache. Insert one frame at a time before reusing its ring slot.
static void tick(const float *layer, const float *matrices, int width, int groups,
                 const int *steps, float *ring, float *block, int first, int batch,
                 int n, const uint8_t *needed) {
    int stride = PROJECTION_SIZE(width, MAX_EXPANSION) + PROJECTION_SIZE(MAX_EXPANSION, width);
    for (int l = 0; steps[l]; ++l, layer += 8 * width) {
        int d = steps[l], len = 4 * d + 1;
        const float *gain = layer + 5 * width;
        for (int i = 0; i < batch; ++i) {
            int tick = first + i;
            if (tick < 0) continue;
            float *x = block + i * width;
            if (tick < n) memcpy(ring + tick % len * width, x, width * sizeof(float));
            tick -= 2 * d;
            if (tick < 0 || tick >= n || (needed && !(needed[tick] & (1 << l)))) continue;
            float r[DEPTH] = {0};
            for (int k = 0; k < 5; ++k) {
                int t = tick + (k - 2) * d;
                if (t < 0 || t >= n) continue;
                const float *tap = ring + t % len * width;
                for (int j = 0; j < width; ++j)
                    r[j] += tap[j] * layer[k * width + j];
            }
            normalize(r, width);
            for (int j = 0; j < width; ++j)
                r[j] = r[j] * gain[j] + gain[width + j];
            residual(matrices + l % groups * stride, gain + 2 * width, width,
                     MAX_EXPANSION, r, ring + tick % len * width, x);
        }
        first -= 2 * d;
        if (first + batch <= 0) return;
        ring += len * width;
    }
}

static void advance(const float *w, Channel *c, int step, int steps) {
    if (step < steps) {
        int d = c->sentence.phones[c->token].length;
        expand_step(w, c->sentence.features + c->token * WIDTH, c->pos, d, c->expanded);
        if (++c->pos == d) {
            ++c->token;
            c->pos = 0;
        }
    }
    tick(w + W_P_LAYERS, w + W_P_MATRICES, WIDTH, P_GROUPS, prosody_steps,
         c->prosody, c->expanded, step, 1, steps, NULL);
    if (step >= P_DELAY) normalize(c->expanded, WIDTH);
}

static void predict_pitch(Stream *s, TtsOptions opt, float *tmp) {
    Channel *c = s->main;
    Phone *phones = c->sentence.phones;
    int steps = s->count / 2;
    for (int i = -P_DELAY; i < steps; ++i) {
        advance(s->w, c, i + P_DELAY, steps);
        if (i < 0) continue;
#ifdef KORN_FAST
        if (s->cache) memcpy(s->cache + i * WIDTH, c->expanded, WIDTH * sizeof(float));
#endif
        float z[4];
        linear(s->w + W_PROSODY, WIDTH, 4, c->expanded, z);
        for (int j = 0; j < 2; ++j) {
            tmp[2 * i + j] = .30f + z[2 * j] / 3;
            s->pitch[2 * i + j].voiced = z[2 * j + 1] > 0;
        }
    }
    // Recompute expansion during decoding instead of caching 96 floats per step.
    c->token = c->pos = 0;
    smooth_pitch(s->pitch, tmp, steps);
    if (!opt.flat) {
        intonation(phones, s->tokens, s->pitch, s->count);
        phrasing(phones, s->tokens, s->pitch);
        if (s->guide) mixed_stress(phones, s->tokens, s->pitch);
    }
    for (int k = 0, i = 0; k < s->tokens; ++k) {
        int english = s->guide ? phones[k].id >= EN_OFFSET : s->english;
        for (int j = 0; j < 2 * phones[k].length; ++j, ++i) {
            s->output[i].voiced = s->pitch[i].voiced;
            s->output[i].hz = decode_hz(s->pitch[i].hz, opt, s->preset, english, !!s->guide);
        }
    }
    if (s->guide && !opt.flat) link_pitch(phones, s->tokens, s->output);
}

static int locate(const Phone *p, int *at) {
    int k = 0;
    while (*at >= 2 * p[k].length) *at -= 2 * p[k++].length;
    return k;
}

static void source_frame(Stream *s, Channel *c, int i, float *z) {
    const float *w = s->w;
    if (i % BATCH == 0) {
#ifdef KORN_FAST
        const float *cache = c == s->main ? s->cache : NULL;
#else
        const float *cache = NULL;
#endif
        if (!i && !cache)
            for (int t = 0; t < P_DELAY; ++t) advance(w, c, t, s->count / 2);
        int stop = (i + BATCH < s->count ? i + BATCH : s->count) + D_DELAY;
        for (int start = i ? i + D_DELAY : 0; start < stop; start += BATCH) {
            int count = stop - start < BATCH ? stop - start : BATCH;
            for (int j = 0; j < count && start + j < s->count; ++j) {
                int t = start + j;
                if (!(t & 1) && !cache) advance(w, c, t / 2 + P_DELAY, s->count / 2);
                const float *input = cache ? cache + (t / 2) * WIDTH : c->expanded;
                condition_step(w, input, s->pitch + t, c->prev, !t, c->block + j * DEPTH);
            }
            tick(w + W_D_LAYERS, w + W_D_MATRICES, DEPTH, D_GROUPS, decoder_steps,
                 c->decoder, c->block, start, count, s->count, c->needed);
        }
    }
    if (c->needed && !(c->needed[i] & (1 << (D_LAYERS - 1)))) return;
    float *x = c->block + i % BATCH * DEPTH;
    normalize(x, DEPTH);
    linear(w + W_SOURCE, DEPTH, DEPTH, x, z);
    float prior[3 * MODES];
    for (int j = 0; j < 3; ++j) {
        int at = i + j - 1;
        if (at < 0 || at >= s->count) at = i;
        int k = locate(c->sentence.phones, &at);
        envelope_at(c->sentence.phones + k, at, prior + j * MODES);
    }
    restore(z, prior, 1, 3);
}

static void infer(Stream *s, int i, float *z) {
    source_frame(s, s->main, i, z);
    if (s->guide) {
        float guide[DEPTH];
        const Phone *p = s->main->sentence.phones;
        int pos = i, k = locate(p, &pos);
        source_frame(s, s->guide, i, guide);
        transfer_frame(p[k].id, z, guide, s->pitch[i].voiced);
    }
}

#ifdef KORN_DSP
// Inference runs ahead by at most a few frames. Keep rendering and all
// sink calls on the caller's task, even when the sink cancels a phrase.
static void produce(void *arg) {
    Stream *s = arg;
    for (int i = 0; i < s->count && !atomic_load(&s->cancel); ++i) {
        float z[DEPTH];
        infer(s, i, z);
        xQueueSend(s->frames, z, portMAX_DELAY);
        if (!(i % 32)) vTaskDelay(1);
    }
    xSemaphoreGive(s->drained);
    vTaskDelete(NULL);
}
#endif

static void spectrum(Stream *s, int i, Spectrum *f) {
    const Phone *p = s->main->sentence.phones;
    int pos = i, k = locate(p, &pos);
    int english = s->guide ? p[k].id >= EN_OFFSET : s->english;
    float z[DEPTH];
#ifdef KORN_DSP
    xQueueReceive(s->frames, z, portMAX_DELAY);
#else
    infer(s, i, z);
#endif
    f->hz = s->output[i].hz;
    f->voiced = s->output[i].voiced;
    decode_spectrum(s->w, z, f, s->preset, english, !!s->guide);
    if (k && k < s->tokens - 2) release_frame(p + k, pos, f, !!s->guide);
}

static void next_frame(void *state, int i, Spectrum *out) {
    Stream *s = state;
    if (!i) spectrum(s, i, &s->cur);
    *out = s->cur;
    if (i + 1 < s->count) spectrum(s, i + 1, &s->cur);
    if (s->guide || !s->english) {
        Spectrum original = *out;
        sustain_frame(i ? &s->past : &original, out, &s->cur, s->flat);
        s->past = original;
    }
    const Phone *p = s->main->sentence.phones;
    int pos = i, k = locate(p, &pos);
    int pad = i < 2 * p[0].length - 1 || i >= s->count - 2 * p[s->tokens - 1].length + 1;
    attenuate(p + k, pos, out, pad);
}

int synthesize_phrase(const float *w, Preset preset, int mixed, TtsOptions opt, const Unit *u, int n,
                      TtsSink sink, void *user) {
    int result = -2, transfer = 0;
    for (int k = 0; mixed && k < n; ++k) transfer |= u[k].english;
    Stream *s = calloc(1, sizeof *s);
    if (!s) return -2;
    s->w = w;
    s->preset = preset;
    s->flat = opt.flat;
    s->english = u->english;
    s->main = calloc(1, sizeof(Channel));
    if (!s->main) goto done;
    Sentence *a = &s->main->sentence;
    s->tokens = tokenize(a->phones, u, n, opt.flat);
    size_t bytes = s->tokens * WIDTH * sizeof(float);
    a->features = malloc(bytes);
    a->scratch = malloc(bytes);
    if (!a->features || !a->scratch) goto done;
    s->count = 2 * encode(w, a, s->tokens, opt.speed, transfer);
    if (transfer) {
        s->guide = calloc(1, sizeof(Channel));
        if (!s->guide) goto done;
        Sentence *b = &s->guide->sentence;
        b->features = malloc(bytes);
        if (!b->features) goto done;
        b->scratch = a->scratch;
        for (int i = 0; i < s->tokens; ++i) {
            b->phones[i] = a->phones[i];
            b->phones[i].id = mapped(a->phones[i].id);
        }
        context(w, b, s->tokens);
        s->guide->needed = guide_mask(a->phones, s->tokens, s->count);
    }
    free(a->scratch);
    a->scratch = NULL;
    s->pitch = malloc(s->count * sizeof(Pitch));
    s->output = malloc(s->count * sizeof(Pitch));
    float *tmp = malloc(s->count * sizeof(float));
    if (!s->pitch || !s->output || !tmp) {
        free(tmp);
        goto done;
    }
#ifdef KORN_FAST
    // Keep room for the renderer on chips without external RAM.
    size_t cache_bytes = (s->count / 2) * WIDTH * sizeof(float);
#ifdef __riscv
    if (cache_bytes <= 64 * 1024)
#endif
        s->cache = malloc(cache_bytes);
#endif
    predict_pitch(s, opt, tmp);
    free(tmp);
#ifdef KORN_DSP
    atomic_init(&s->cancel, 0);
    s->frames = xQueueCreate(4, DEPTH * sizeof(float));
    s->drained = xSemaphoreCreateBinary();
    if (!s->frames || !s->drained ||
        xTaskCreatePinnedToCore(produce, "acoustic", 12288, s, 2, NULL, 0) != pdPASS)
        goto done;
#endif
    result = render_stream(next_frame, s, s->count, sink, user);
#ifdef KORN_DSP
    if (result) {
        atomic_store(&s->cancel, 1);
        xQueueReset(s->frames);
    }
    xSemaphoreTake(s->drained, portMAX_DELAY);
#endif
done:
#ifdef KORN_DSP
    if (s->frames) vQueueDelete(s->frames);
    if (s->drained) vSemaphoreDelete(s->drained);
#endif
#ifdef KORN_FAST
    free(s->cache);
#endif
    free(s->pitch);
    free(s->output);
    if (s->main) {
        free(s->main->sentence.features);
        free(s->main->sentence.scratch);
    }
    if (s->guide) {
        free(s->guide->needed);
        free(s->guide->sentence.features);
    }
    free(s->main);
    free(s->guide);
    free(s);
    return result;
}
