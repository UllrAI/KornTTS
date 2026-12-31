#ifndef TTS_TEXT_H
#define TTS_TEXT_H
#include <stdint.h>

// Mandarin uses syllable IDs, English uses ARPAbet phone IDs.
typedef struct {
    uint16_t id, pause;
    uint32_t han;
    uint8_t tone, question, english, stress, word, attack, stop, weak;
    uint8_t exclamation, repeat;
} Unit;

const char *parse_text(const char *text, Unit **out, int *length);
#endif
