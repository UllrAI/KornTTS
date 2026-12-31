// Expose the exact token stream used by the runtime for train/test overlap checks.
#include "acoustic.c"
#include <assert.h>
#include <stdio.h>

static void test_books(void) {
    _Static_assert(sizeof atoms == 2 * 64 * MODES, "dictionary shape");
    _Static_assert(sizeof indices == 110 * KNOTS / 2 * 3, "index shape");
    assert(spectral_id(29) == 29 && spectral_id(30) == 30);
    assert(spectral_id(34) == 30 && spectral_id(224) == 68);
    assert(spectral_id(225) == 69 && spectral_id(388) == 109);
    for (int h = 0; h < 110 * KNOTS; h += 2) {
        const uint8_t *p = indices + h * 3 / 2;
        assert(knot(h) + 4096 * knot(h + 1) == p[0] + 256 * p[1] + 65536 * p[2]);
    }
    // Check the replicated endpoints, interpolation and add-back in spectral coordinates.
    Phone p = {.id = 225 + 4 * 40 + 3, .length = 4};
    float x[8 * MODES], y[112] = {0};
    envelope(&p, 1, x);
    restore(y, x, 0, 8);
    for (int j = 0; j < MODES; ++j) {
        int a = mode(knot(436), j), b = mode(knot(437), j);
        assert(x[j] == a && x[j + MODES] == a && x[j + 2 * MODES] == .5f * (a + b));
        assert(x[j + 7 * MODES] == mode(knot(439), j));
        assert(fabsf(y[j < 14 ? j : 56 + j - 14] - .65f * a / 32) < 1e-6f);
    }
    assert(y[14] == 0 && y[55] == 0 && y[66] == 0 && y[111] == 0);
}

static void test_switches(void) {
    Unit *u;
    int n;
    assert(!parse_text("听 red 和 blue, 再试试。", &u, &n));
    Phone p[LIMIT] = {0};
    int tokens = tokenize(p, u, n, 0);
    int at = 1;
    for (int i = 0; i < n; ++i) {
        if (i && u[i - 1].pause >= 95)
            assert(p[at++].id == 4);
        else if (i && u[i - 1].english != u[i].english)
            assert(p[at++].id == 0);
        if (u[i].english) {
            assert(p[at++].id == EN_OFFSET + 4 * u[i].id + 2 * u[i].stress + u[i].word);
        } else {
            int start = sounds[2 * u[i].id];
            if (start) assert(p[at++].id == start);
            assert(p[at++].id == sounds[2 * u[i].id + 1] + u[i].tone - 1);
        }
    }
    assert(at == tokens - 2);
    free(u);
    // All 26 Mandarin letter names must expand without silently skipping letters.
    for (char letter = 'A'; letter <= 'Z'; ++letter) {
        char text[] = "字母A";
        text[sizeof text - 2] = letter;
        assert(!parse_text(text, &u, &n));
        assert(n > 2);
        for (int i = 2; i < n; ++i) assert(!u[i].english && u[i].tone);
        free(u);
    }
    _Static_assert(sizeof anchor == 41, "English inventory");
}

static void test_pitch_links(void) {
    Phone p[] = {{.id = 0}, {.id = 30, .length = 7}, {.id = 0, .length = 1},
                 {.id = EN_OFFSET + 4, .length = 20}, {.id = 5}, {.id = 0}};
    Spectrum frames[56] = {0};
    for (int i = 0; i < 56; ++i) {
        frames[i].voiced = 1;
        frames[i].hz = i < 16 ? 220 : 290;
    }
    p[2].id = 4; // A written comma is intentional.
    link_pitch(p, 6, frames);
    assert(frames[16].hz == 290);
    p[2].id = 0;
    link_pitch(p, 6, frames);
    assert(frames[13].hz == 220 && frames[55].hz == 290);
    assert(frames[16].hz < 290 && frames[16].hz >= 290 * .92f);
}

int main(int argc, char **argv) {
    test_books();
    test_switches();
    test_pitch_links();
    for (int i = 1; i < argc; ++i) {
        Unit *u = NULL;
        int n;
        if (parse_text(argv[i], &u, &n)) return 1;
        int parts = 0;
        // Group long inputs without dropping phones. Ignore punctuation and padding.
        for (int start = 0; start < n;) {
            Phone p[LIMIT] = {0};
            int take = n - start < PHRASE_LIMIT ? n - start : PHRASE_LIMIT;
            int k = tokenize(p, u + start, take, 0);
            for (int j = 0; j < k; ++j) {
                if (p[j].id < 9) continue;
                printf("%s%d", parts++ ? " " : "", p[j].id);
            }
            start += take;
        }
        free(u);
        putchar('\n');
    }
    return 0;
}
