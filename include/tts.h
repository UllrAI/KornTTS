#ifndef TTS_PUBLIC_H
#define TTS_PUBLIC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TTS_DEFAULT_VOICE "child"
#define TTS_VOICE_LIST "female|male|child"
enum { TTS_RATE = 24000, TTS_BLOCK = 256 };

typedef struct {
    float speed;
    float pitch_hz;
    int flat;
} TtsOptions;

// Return zero from the sink on success. At most TTS_BLOCK mono PCM16 samples per call.
typedef int (*TtsSink)(void *user, const int16_t *samples, size_t count);

// Skip characters without a reading. Malformed UTF-8 or no speakable text
// returns an error before any output. Success returns NULL.
const char *tts_speak(const char *text, TtsOptions options, TtsSink sink, void *user);

// Select female, male or child. The input must be a UTF-8 string.
const char *tts_voice(const char *text, const char *voice, TtsOptions options, TtsSink sink,
                      void *user);

#ifdef KORN_STREAM
// A request-scoped timbre and pitch transform, shared by both languages.
typedef struct {
    float pitch_octaves, pitch_range, formant_scale;
    float tilt, tilt_knee, gain;
} TtsProfile;

const char *tts_profile(const char *text, const TtsProfile *profile, TtsOptions options,
                        TtsSink sink, void *user);
#endif

#ifdef __cplusplus
}
#endif
#endif
