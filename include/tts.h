#ifndef TTS_PUBLIC_H
#define TTS_PUBLIC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TTS_DEFAULT_VOICE "female"
#define TTS_VOICE_LIST "female|male|child"
enum { TTS_RATE = 24000, TTS_BLOCK = 256 };

typedef struct {
    float speed;
    float pitch_hz;
    int flat;
} TtsOptions;

// Return zero from the sink on success. At most TTS_BLOCK mono PCM16 samples per call.
typedef int (*TtsSink)(void *user, const int16_t *samples, size_t count);

// Returns NULL on success, or an error message. No output on invalid text.
const char *tts_speak(const char *text, TtsOptions options, TtsSink sink, void *user);

// Select female, male or child. The input must be a UTF-8 string.
const char *tts_voice(const char *text, const char *voice, TtsOptions options, TtsSink sink,
                      void *user);

#ifdef __cplusplus
}
#endif
#endif
