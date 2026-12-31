# Changelog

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
