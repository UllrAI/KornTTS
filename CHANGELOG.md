# Changelog

## Unreleased

- Play the generated WAV through the browser’s native audio player to avoid silent Web Audio playback on iOS. Keep the editor clear of screen cutouts and the on-screen keyboard.
- Compare the bilingual mili-tts v0.3.1 model with all three voice adapters in the demo and both READMEs.
- Run the same 24 kHz engine on an ESP32-C3 without PSRAM. The PlatformIO example accepts text over USB and returns PCM with a sample count and CRC32. Measured synthesis is slower than real time.
- Add real board captures, timings and build instructions in English and Chinese. The dual-core ESP32-S3 with octal PSRAM synthesized all 14 test clips faster than playback.
- Accelerate the ESP32-C3 with integer projections and a fixed-point FFT. The mixed greeting now takes 39.244 seconds, down from 242.808.
- Stream to ffplay, switch JSON voice profiles per request and select 16 kHz output for lower serial bandwidth.
- Include a byte-for-byte host regression test for the streaming path.
- Stream long passages in the browser without a fixed character limit. Pause, resume or seek while synthesis runs and download one complete WAV.
- Skip unsupported characters without interrupting playback or WAV export. The WebAssembly module now occupies 291,027 bytes.

## 0.1.1

- Use the child preset by default across the demo, CLI, C and JavaScript APIs. Explicit voice names and numeric WASM preset IDs are unchanged.
- Start with Mandarin on the Chinese page and English on the English page. Shuffle 15 examples or cycle through one language.
- Reduce sudden pitch changes entering English. Handle dotted initials, compound words, language changes after punctuation, percentages and grouped numbers. Preserve readings in doubled Mandarin classifiers.
- Pack the pinyin table more tightly. The WASM module now occupies 290,530 bytes.
- Add page and action counts on the official demo. Analytics are disabled on other hosts. The text and audio never enter event payloads.

## 0.1.0

- First standalone KornTTS release for Mandarin, English and mixed passages.
- Three voice presets, C11 streaming API, WAV CLI and a WebAssembly loader.
- English and Chinese demo pages with local rendering, waveform seeking and WAV export.
