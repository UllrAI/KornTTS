// Check error handling before output and after the first emitted block.
#include "tts.h"
#include <assert.h>
#include <stddef.h>

typedef struct {
    int stop;
    size_t calls, samples;
} Capture;

static int capture(void *user, const int16_t *data, size_t n) {
    Capture *c = user;
    assert(data && n && n <= TTS_BLOCK);
    c->calls++;
    c->samples += n;
    return c->stop;
}

int main(void) {
    Capture c = {0};
    const TtsOptions opt = {1, 225, 0};
    assert(tts_speak(NULL, opt, capture, &c));
    assert(tts_speak("hello", opt, NULL, &c));
    assert(tts_speak("hello, 世界\xe4\xb8", opt, capture, &c));
    assert(tts_speak("Hello! 不该先发声。💬", opt, capture, &c));
    assert(!c.calls);
    c.stop = 1;
    assert(tts_speak("Hello. 你好！", opt, capture, &c));
    assert(c.calls == 1);
    c = (Capture){0};
    assert(!tts_speak("一二三，hello world!", opt, capture, &c));
    assert(c.samples > TTS_RATE && c.calls > 2);
    return 0;
}
