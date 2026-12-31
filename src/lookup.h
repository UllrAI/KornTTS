// Pages are self-contained. Decode only up to the requested character.
#include "data/han.h"

static uint32_t han_next(const uint8_t **p, uint32_t x) {
    while (x < (1u << 23)) x = (x << 8) | *(*p)++;
    return x;
}

static int reading_for(unsigned c) {
    unsigned page = c >> 8;
    if (page >= sizeof han_pages / sizeof *han_pages || han_pages[page] == UINT16_MAX)
        return 0;
    const uint8_t *p = han_codes + han_pages[page];
    unsigned rate = *p++;
    uint32_t x = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
    p += 4;
    for (unsigned left = c & 255;; --left) {
        unsigned low = x & 255;
        if (low >= rate) {
            if (!left) return 0;
            x = han_next(&p, (x >> 8) * (256 - rate) + low - rate);
            continue;
        }
        x = han_next(&p, (x >> 8) * rate + low);
        unsigned slot = x & 16383;
        unsigned a = 0, b = sizeof han_prefix / sizeof *han_prefix;
        while (b - a > 1) {
            unsigned mid = (a + b) / 2;
            if (han_prefix[mid] <= slot)
                a = mid;
            else
                b = mid;
        }
        unsigned id = a * 32, start = han_prefix[a];
        while (start + han_freq[id] <= slot) start += han_freq[id++];
        if (!left) return (int)id;
        x = han_next(&p, (x >> 14) * han_freq[id] + slot - start);
    }
}
