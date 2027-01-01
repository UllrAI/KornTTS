[![KornTTS — Mandarin + English. 3 voices. Under 300 KB.](assets/banner.png)](https://korntts.ullrai.com/)

**[Listen in your browser](https://korntts.ullrai.com/)** · [中文文档](README.zh-CN.md) · [Download](https://github.com/UllrAI/KornTTS/releases/latest) · [Roadmap](#roadmap) · [C API](include/tts.h) · [Contributing](CONTRIBUTING.md) · [Brand](BRANDING.md)

# KornTTS

**Mandarin and English in the same sentence. Three voices in 291,022 bytes.** That includes the WebAssembly engine, pronunciation tables and all the voice parameters. The standalone Apple Silicon executable is 282,936 bytes. Pick one and run locally, even with the network disconnected.

KornTTS by UllrAI reads mixed sentences in one call. Female, male and child presets share a quantized acoustic model. The renderer produces 24 kHz mono PCM16 with no system voices, recorded snippets or inference service.

> The original code is [Apache-2.0](LICENSE). The [bundled parameters](MODEL-LICENSE) are for **non-commercial research only**, including in the CLI, browser demo and downloads. See [provenance](NOTICE).

## Hear it

Try [the demo](https://korntts.ullrai.com/). Choose **Shuffle** for a new example or click a language repeatedly to cycle through it. Listen to everyday sentences, Mandarin characters with multiple readings, tongue twisters and code switches. The default is the child voice in the demo, CLI, C and JavaScript APIs.

Paste a whole article and press **Play**. You can listen, pause and seek through the audio already generated. Once synthesis finishes, **WAV** downloads the entire recording, even if you paused or skipped ahead.

Get the [macOS arm64 archive](https://github.com/UllrAI/KornTTS/releases/latest) and run these commands inside the extracted folder. The executable targets macOS 12+ and is not notarized. Alternatively, build it from source below.

```sh
./korntts '天快黑了。Shall we go home?' dusk.wav
./korntts --voice male --speed 0.95 'The next stop is Central Park.' park.wav
./korntts --voice female '我可以再听一次吗？' again.wav
afplay dusk.wav
```

Choose a new filename each time. Existing files are protected. Use `--voice child` (default), `female` or `male`, `--speed` from 0.6 to 1.6, and `--pitch` from 160 to 300 Hz (reference 225). Use `--flat` for pitch diagnostics.

Pass the whole passage in one call so the engine can keep the same voice across languages. Numbered pinyin such as `yin2hang2` can override a Mandarin reading. The front end handles common numerals, English words, initials and some quantities. Coverage is finite. Names, polyphonic characters, connected English and unusual symbols can cause mistakes or an input error.

## Browser and Node.js

Extract the [WebAssembly archive](https://github.com/UllrAI/KornTTS/releases/latest). Serve `korntts.mjs` and `korntts.wasm` side by side over HTTP. This example uses a button on the page.

```js
import { loadKorn, wav } from './korntts.mjs';

const engine = await loadKorn();
const pcm = engine.speak('Ready? 我们出发吧。', { speed: 1 });
const file = wav(pcm, engine.sampleRate);
const audio = new Audio(URL.createObjectURL(new Blob([file], { type: 'audio/wav' })));
document.querySelector('button').onclick = () => audio.play();
```

In Node.js 20+, pass `await readFile('./korntts.wasm')` from `node:fs/promises` to `loadKorn`. The single-buffer `speak()` API returns an independent `Int16Array` and accepts up to 4,096 UTF-8 bytes and five minutes of audio per call.

### Long passages

Use [korntts.mjs](wasm/korntts.mjs) and [korntts.wasm](web/korntts.wasm) from the same revision of this repository. The demo uses `engine.stream(text, options)` in a [Worker](web/worker.mjs). It parses the whole text once, then yields one phrase at a time, including the appropriate pause. Each result contains independent PCM samples and a fraction of the pronunciation units completed.

```js
import { loadKorn, wavBlob } from './korntts.mjs';

const engine = await loadKorn();
const parts = [];
for (const { pcm, progress } of engine.stream('The rain stopped. 我们出去走走吧。')) {
  parts.push(new Blob([pcm]));
  console.log(Math.floor(progress * 100) + '%');
}
const recording = wavBlob(parts, engine.sampleRate);
```

The [player](web/player.mjs) schedules a few phrases ahead and keeps the original PCM for export. The demo has no fixed character count or five-minute cutoff. Very long texts must fit in WebAssembly memory, and the browser needs storage for the audio (2.88 MB per minute). A single standard WAV is limited to about 4 GiB.

## Build

```sh
git clone https://github.com/UllrAI/KornTTS.git
cd KornTTS
make
./build/korntts 'Hello, 世界！' hello.wav
make test
```

A C11 compiler, make and the system math library suffice for the CLI. Python 3 runs the tests. The [C interface](include/tts.h) streams blocks of up to 256 samples to your sink. See the [minimal callback](tests/api.c).

```sh
sh tools/wasi.sh "$PWD/build/wasi-sdk"
export WASI_SDK_PATH="$PWD/build/wasi-sdk"
make test-wasm site
python3 tests/site.py
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/site
```

The SDK installer verifies the WASI SDK 35 archive. Skip it if you already have the SDK. `make test-wasm` needs Node.js 20+. The [Docker demo](Dockerfile) serves a checked-in module. CI compares it byte for byte to a fresh build.

## Size in context

| Project | File | Bytes | Languages | Voices |
| --- | --- | ---: | --- | --- |
| **KornTTS** | [WASM](web/korntts.wasm) | **291,022** | Mandarin + English, mixed | 3 · Female, male, child |
| [AnyTTS-zh Tiny](https://github.com/rgrluo/anytts-zh/tree/16fd95be89c43e46c39c7f7bde03df9f520314bf/docs/wasm) | WASM | 332,964 | Mandarin | 1 · Female |
| [AnyTTS-zh S](https://github.com/rgrluo/anytts-zh/tree/16fd95be89c43e46c39c7f7bde03df9f520314bf/docs/wasm) | WASM | 1,261,874 | Mandarin | 1 · Female |
| [mili-tts v0.3.1](https://github.com/kevinzhow/mili-tts/releases/tag/v0.3.1) | GGUF Q8_0 | 5,454,624 | Mandarin + English, mixed | 3 · 2 female, 1 male |
| [Kokoro-82M](https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX/blob/1939ad2a8e416c0acfeecc08a694d14ef25f2231/onnx/model_quantized.onnx) | Quantized ONNX | 92,361,116 | 8 including Mandarin and English | [54 separate voices](https://huggingface.co/hexgrad/Kokoro-82M/blob/main/VOICES.md) |

The three WASM files include the listed presets. The mili-tts total covers a 5,067,648-byte shared model and three voice adapters of 128,992 bytes each. With one voice it takes 5,196,640 bytes. Kokoro lists the model alone and needs separate voice files. Both model totals exclude the runtime and text frontend. US and UK English count as one language.

1 KB = 1,000 bytes. Run `wc -c build/korntts build/korntts.wasm` to measure your build. Platform, compiler and linker matter. File sizes exclude JS, web UI, the host, working memory and generated audio. The native and web files are alternatives. The WASM memory ceiling is 96 MiB. The comparison measures file size only. No human listening preference has been established.

## Roadmap

### ESP32

KornTTS runs offline on both boards. On a dual-core **ESP32-S3 N16R8**, all 14 test clips took less time to synthesize than to play. For “你好，Hi!” (1.088 s of audio), the first PCM arrived in 0.184 s and synthesis took 0.816 s. On an **ESP32-C3** without PSRAM, the same request went from 242.808 s to 39.244 s. The C3 is still slower than real time.

The example streams audio over serial. Select a built-in voice or pass a small JSON profile with each request. The 24 kHz test used the default output. A 16 kHz option reduces bandwidth.

**Next** · Cut time to first audio and internal RAM use on ESP32. Test long passages and playback alongside other tasks.

[Compare board recordings](https://korntts.ullrai.com/#roadmap) · [Build and measure](examples/esp32/) · [Raw results](examples/esp32/measurements.csv)

## Why Korn?

Old Norse [*korn*](https://oldnorsedictionary.com/home/word/korn) means a grain or seed. UllrAI takes its name from the Norse god Ullr. The mark puts a waveform inside one grain.

[Beating Neural Nets with Code](https://trinkle23897.github.io/beating-neural-nets/) inspired the search for rules we can test on unseen sentences. Pronunciation, grouping and signal generation are written in C. A small neural network learns timing, pitch and spectral residuals. Two codebooks recover common spectral shapes from just 3,732 bytes. [Voxlet Compact](https://github.com/SudoMaker/Voxlet/tree/0ba7d24bcfc863962451f08e60666feb99734a1f/compact) inspired this idea. KornTTS fits its own codebooks and uses no Voxlet code.

See [architecture and evaluation](docs/engine.md), [third-party notices](LICENSES/) and the [changelog](CHANGELOG.md). This release contains inference source and fitted parameters. Training data and the teacher are separate.
