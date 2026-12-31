// English phone IDs contain two low bits for stress and word onset.
static float beat(int id, int last, int repeat, float length) {
    if (id >= EN_OFFSET) {
        int info = id - EN_OFFSET;
        if (info & 2) return 1.085f * length;
        if (info / 4 <= 16) return .968f * length;
        return length * ((info & 1) ? 1.045f : .99f);
    }
    if (id >= 30 && (id - 30) % 5 == 4 && !repeat && !last)
        return .93f * length;
    return length;
}

// Limit long closures and vowel holds without flattening English stress.
static float mixed_length(int code, float length) {
    int id = (code - EN_OFFSET) / 4;
    int stop = id == EN_P || id == EN_K || id == EN_T;
    float limit = id <= 16 ? 10.2f : stop ? 5.f : 6.8f;
    length -= .5f * fmaxf(0, length - limit);
    return fmaxf(id <= 16 ? 4.5f : 3.1f, length);
}

// Carry the pitch register across the language boundary, keeping the vowel accent.
static void mixed_stress(const Phone *p, int tokens, Pitch *f) {
    for (int k = 0, i = 0; k < tokens; ++k) {
        int id = p[k].id - EN_OFFSET;
        int size = 2 * p[k].length;
        for (int j = 0; j < size; ++j, ++i) {
            if (id < 0) continue;
            float t = (j + .5f) / size;
            float accent = id & 2 ? .074f * (1 - 5 * (t - .3f) * (t - .3f)) : 0;
            float q = f[i].hz;
            f[i].hz += .22f * (q - .16f) + accent - .68f * fmaxf(0, q - .44f);
        }
    }
}

// Distribute stress over the neighbouring sounds instead of stepping pitch at a boundary.
static void phrasing(const Phone *p, int count, Pitch *f) {
    int english = p[1].id >= EN_OFFSET;
    int start = 2 * p[0].length, end = start;
    for (int j = 1; j < count - 2; ++j) {
        if (p[j].id >= 9 && p[j].id < EN_OFFSET) english = 0;
        end += 2 * p[j].length;
    }
    for (int i = start; i < end; ++i) {
        float t = (i - start + .5f) / (end - start);
        float lf = f[i].hz;
        if (english) {
            float final = fmaxf(0, 1 - (end - i) / 33.f);
            float finish = p[count - 2].id == 8 ? .115f : -.075f;
            lf += .16f * (lf - .25f) + .052f * (.5f - t) + finish * final;
        } else {
            lf += .043f * (.5f - t) - .34f * fmaxf(0, lf - .76f);
        }
        f[i].hz = lf;
    }
    if (!english) return;
    for (int j = 1, at = start; j < count - 2; ++j) {
        int n = 2 * p[j].length;
        if (p[j].id >= EN_OFFSET && ((p[j].id - EN_OFFSET) & 2)) {
            float center = at + .36f * n;
            float radius = 7 + .6f * n;
            for (int k = at - 8; k < at + n + 8; ++k) {
                if (k < start || k >= end) continue;
                float x = (k - center) / radius;
                f[k].hz += .065f * fmaxf(0, 1 - x * x);
            }
        }
        at += n;
    }
}

// Measure the local register on either side of a switch, ignoring
// unvoiced consonants and stopping at the next pause or language boundary.
static float register_hz(const Phone *p, const Pitch *f, int at, int step, int *span) {
    int voiced = 0;
    float total = 0;
    *span = 0;
    for (p += step; p->id >= 9 && *span < 36; p += step) {
        for (int j = 0; j < 2 * p->length && *span < 36; ++j, at += step) {
            if (*span < 22 && f[at].voiced) {
                total += f[at].hz;
                voiced++;
            }
            ++*span;
        }
    }
    return voiced >= 4 ? total / voiced : 0;
}

// Ease only large jumps into English. Leave Mandarin tones, intentional
// pauses, complete sentences and all phoneme durations untouched.
static void link_pitch(const Phone *p, int tokens, Pitch *f) {
    int at = 2 * p[0].length;
    for (int k = 1; k < tokens - 2; ++k) {
        int left = at - 1;
        at += 2 * p[k].length;
        if (p[k].id || p[k + 1].id < EN_OFFSET) continue;
        int span;
        float zh = register_hz(p + k, f, left, -1, &span);
        float en = register_hz(p + k, f, at, 1, &span);
        if (!zh || !en) continue;
        float delta = zh / en - 1;
        float shift = clip(.5f * (delta - clip(delta, -.14f, .14f)), -.08f, .08f);
        for (int j = 0; j < span; ++j)
            f[at + j].hz *= 1 + shift * (1 - j / 36.f);
    }
}

// Smooth only stable voiced runs. Leave stops and rapid pitch changes intact.
static void sustain_frame(const Spectrum *past, Spectrum *f, const Spectrum *next, int flat) {
    float k = 0;
    if (past->voiced && f->voiced && next->voiced) {
        float change = fabsf(next->hz - past->hz) / f->hz;
        k = .18f * fmaxf(0, 1 - 7 * change);
    }
    if (!flat) f->hz *= .965f;
    for (int j = 0; j < 256; ++j) {
        float difference = past->harmonic[j] + next->harmonic[j] - 2 * f->harmonic[j];
        f->harmonic[j] += k * clip(difference, -1, 1) - .17f * fminf(1, j / 48.f);
    }
    for (int j = 0; j < 64; ++j) {
        float difference = past->phase[j] + next->phase[j] - 2 * f->phase[j];
        f->phase[j] += k * clip(difference, -1, 1);
    }
}

#ifndef KORN_STREAM
static void sustain(Spectrum *f, int count, int flat) {
    Spectrum past = f[0];
    for (int i = 0; i < count; ++i) {
        Spectrum cur = f[i];
        const Spectrum *next = i + 1 < count ? f + i + 1 : &cur;
        sustain_frame(&past, f + i, next, flat);
        past = cur;
    }
}
#endif
