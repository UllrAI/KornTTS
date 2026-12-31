# Inside KornTTS

The inference path is native C11. The JavaScript loader exposes the same engine through a WASI reactor and writes RIFF headers. It makes one request for the module. The only WASI function supplied by the host is `random_get` for libc initialization.

## From text to PCM

1. [Text](../src/text.c) validates UTF-8 and converts input into units. Mandarin uses page-local compressed readings, pronunciation overrides, tone rules and numbered pinyin. English uses a compact dictionary and spelling rules. The tables cover 44,348 Han readings and 3,741 English dictionary entries.
2. [Grouping](../src/speak.c) detects mixed passages before chunking. The phrase builder prefers real pauses, keeps words together where possible and passes the same preset through language switches.
3. [Acoustics](../src/acoustic.c) predict duration, pitch, voicing and spectral residuals. The main projections use four-bit quantization. Packed parameters and spectral bases occupy 142,746 bytes. They expand into working memory during inference.
4. [Spectral prediction](../src/envelope.h) uses four positions per phone. Each position selects a coarse vector and a residual vector. Two 64 × 24 tables of signed bytes plus 660 bytes of indices total 3,732 bytes. This is an original fit inspired by [Voxlet Compact](https://github.com/SudoMaker/Voxlet/tree/0ba7d24bcfc863962451f08e60666feb99734a1f/compact).
5. [Mixed speech](../src/bridge.h) uses corresponding Mandarin phones as a weak spectral reference while retaining English stress and pronunciation. A 56-byte correction was estimated using randomly generated phone sequences. Run `make check-offset` to repeat the fit. In a mixed phrase, voiced frames on either side of an English onset provide a local pitch reference. Large jumps receive at most an eight percent adjustment that fades over at most 36 frames. It skips written pauses and preserves Mandarin tones. Extra acoustic work increases CPU and memory use.
6. [Rendering](../src/renderer.c) combines phase-continuous harmonics with shaped noise. Presets alter pitch, formants and frication. The child preset is synthesized from the shared model. It uses no child recordings.

## Reproducible checks

Run `make test test-wasm` with the SDK installed. Native tests cover bad input, interrupted sinks, file handling, front-end units and all three presets. The WASM test compares WAV headers, sample counts and normalized PCM correlation against the native build. It also enforces a 300,000-byte limit and checks repeated calls. These are regression checks, not listening tests.

The [evaluation texts](../tests/fixtures/) include Mandarin, English, code switches and inserted phrases. They are public regression material now. For quality claims, freeze a candidate before collecting new examples. Match the preset, loudness and playback conditions. Randomize A/B order, allow ties and report the sample count and separate language results. Track intelligibility and listener preferences separately. A file-size win does not establish a preference.

## Model history and distribution

Earlier offline preparation built 11,264 Mandarin and 3,072 English training inputs. Mandarin targets were teacher predictions with CSMSC alignments. English targets came from an earlier internal model. See [NOTICE](../NOTICE). The acoustic model used 96-channel phone/prosody layers, a 112-channel decoder and 19,900 training steps including 4,400 steps of quantization-aware training.

The supplied build reproduces inference from fitted headers. It does not reproduce the training corpus or teacher. Consult [MODEL-LICENSE](../MODEL-LICENSE) before using or redistributing the parameters.
