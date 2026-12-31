#ifndef TTS_RANS_H
#define TTS_RANS_H

// Decode one matrix using a 256-slot range asymmetric numeral system.
static const unsigned char *unpack_block(const unsigned char *p, float *w, int rows, int cols,
                                         int bits) {
    int zero = (1 << (bits - 1)) - 1;
    typedef struct {
        int value, start, width;
    } Slot;
    Slot lookup[256];
    for (int symbol = -zero, first = 0; symbol <= zero; ++symbol) {
        int width = *p++;
        for (int i = 0; i < width; ++i) lookup[first + i] = (Slot){symbol, first, width};
        first += width;
    }
    const unsigned char *scales = p;
    p += 2 * rows;
    uint32_t state = (uint32_t)word(p) | ((uint32_t)word(p + 2) << 16);
    p += 4;
    for (int r = 0; r < rows; ++r) {
        float scale = word(scales + 2 * r) * (1.f / 262144);
        for (int c = 0; c < cols; ++c) {
            unsigned slot = state & 255;
            Slot s = lookup[slot];
            *w++ = scale * s.value;
            state = (state >> 8) * s.width + slot - s.start;
            if (state < (1u << 23)) state = (state << 8) | *p++;
        }
    }
    return p;
}
#endif
