# KornTTS on ESP32-S3 and ESP32-C3

[中文说明](README.zh-CN.md) · [Compare recordings](https://korntts.ullrai.com/#roadmap) · [Measurements](measurements.csv) · [Model terms](../../MODEL-LICENSE)

The board turns UTF-8 into mono PCM16, offline. The host sends text, checks the sample count and CRC32, then saves a WAV. Use `--play` to listen on the computer during synthesis. The example uses serial audio. To drive a speaker, connect a `TtsSink` to your audio driver.

## Measured on hardware

Each line is one run at default speed and pitch with 24 kHz output. **First** measures time from the serial acknowledgement to the first complete PCM packet on the host. **Total** is measured on the board including serial writes. Divide total by audio duration for the real-time factor (RTF). Below 1 means synthesis beat playback on that request. It does not guarantee uninterrupted playback under load.

| Text and WAV | Chip | Voice | Audio (s) | First (s) | Total (s) | RTF |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| [你好，Hi!](../../web/esp32/s3-child.wav) | S3 | Child | 1.088 | 0.184 | 0.816 | 0.750 |
| [早安。](../../web/esp32/s3-female.wav) | S3 | Female | 0.736 | 0.283 | 0.464 | 0.631 |
| [Hello!](../../web/esp32/s3-male.wav) | S3 | Male | 0.704 | 0.165 | 0.479 | 0.680 |
| [你好，Hi!](../../web/esp32/child.wav) | C3 | Child | 1.088 | 7.703 | 39.244 | 36.070 |
| [早安。](../../web/esp32/female.wav) | C3 | Female | 0.736 | 4.627 | 19.886 | 27.019 |
| [Hello!](../../web/esp32/male.wav) | C3 | Male | 0.704 | 4.645 | 19.677 | 27.950 |

- **ESP32-S3** revision 0.2, two cores at 240 MHz, 16 MB flash, 8 MB octal PSRAM, UART0 via a USB bridge at 921600 baud. Application image **790,096 bytes**. Across [14 requests](measurements.csv), RTF ranged from **0.609 to 0.803** and first PCM arrived in 165–548 ms. The [longer mixed sample](../../web/esp32/s3-mixed.wav) took 3.570 s for 5.120 s of audio. On the same S3, the original single-task implementation took 12.272 s for the first greeting.
- **ESP32-C3** revision 0.4, one core at 160 MHz, 4 MB flash, no PSRAM, native USB Serial/JTAG. Application image **782,864 bytes**. The [previous implementation](https://github.com/UllrAI/KornTTS/tree/11ee4fd/examples/esp32) took 242.808 s on this board for the same greeting. The current version is still too slow for live conversation.

Sizes include the model, dictionaries and runtime, excluding bootloader and partition table. Both outputs had the same sample counts as the arm64 desktop reference. Minimum waveform correlation was 0.9992 on the S3 and 0.9999 on the C3 across the 14 and 3 default-rate requests respectively. This checks signal changes. It cannot measure perceived naturalness.

## Build and listen

Install a C11 compiler, Make, Python 3, PlatformIO Core and pySerial. We used PlatformIO 6.2.0 with the platform pinned in [platformio.ini](platformio.ini). Select the matching target and port. Close any serial monitor.

| Target | Hardware and port |
| --- | --- |
| `esp32s3-n16r8` | Fast path, S3 with 16 MB flash and 8 MB octal PSRAM, UART0 |
| `esp32s3-lowram` | Same hardware, projection weights in flash to save 254,976 bytes of internal RAM at the cost of speed |
| `esp32c3` | Single-core integer path, C3 native USB |
| `esp32s3` / `esp32s3-uart` | Single-task reference build, native USB / UART0 |

**Uploading installs a bootloader, partition table and app. It can overwrite existing firmware and data.** Use a matching development board. For a device with custom partitions, follow its own update procedure.

```sh
# From the repository root
make test-stream
pio device list
TARGET=esp32s3-n16r8
PORT=/dev/cu.usbmodem101
make esp32 ESP_BOARD="$TARGET"
pio run -d examples/esp32 -e "$TARGET" -t upload --upload-port "$PORT"
```

After flashing, only Python and pySerial are required for capture. `--play` adds FFmpeg’s `ffplay`. You can omit `--port` if exactly one USB serial device is connected.

```sh
python3 examples/esp32/capture.py --port "$PORT" '你好，Hi!' child.wav
python3 examples/esp32/capture.py --port "$PORT" --voice female '早安。' female.wav
python3 examples/esp32/capture.py --port "$PORT" --voice male 'Hello!' male.wav
python3 examples/esp32/capture.py --port "$PORT" --play --rate 16000 \
    --profile examples/esp32/voices/warm.json '雨停了，let us go!' warm.wav
```

Use a new filename. Each request fits on one line of at most 511 UTF-8 bytes including the rate and voice token and a space. At 16 kHz a stateful low-pass filter converts the native output before transmission. This saves one third of the PCM bandwidth. On our S3 the longer sample took 3.776 s in this mode, slightly slower than the default.

## Swap voices without flashing

Set `--voice child` (default), `female` or `male`, or send a [JSON profile](voices/warm.json) for one utterance. All use the same acoustic model. A profile changes pitch and spectral shape. It contains no recording, model weights or executable code. Omit it on the next request to return to the default. [child.json](voices/child.json) reproduces the built-in child settings.

| Field | Allowed range | Effect |
| --- | --- | --- |
| `pitch_octaves` | −1 to 1 | Pitch shift in octaves |
| `pitch_range` | 0.5 to 1.5 | Pitch variation around 245 Hz |
| `formant_scale` | 0.75 to 1.35 | Resonance frequency scale |
| `tilt` | −0.6 to 0.6 | High-frequency log gain |
| `tilt_knee` | 20 to 120 | Spectral bin where tilt levels off |
| `gain` | −0.5 to 0.5 | Harmonic log gain |

In a streaming C build call `tts_profile` with a `TtsProfile` and a PCM sink. The serial example accepts `[16:]voice text\n`. For custom voices use `@` followed by the six values above in order, each multiplied by 1,000, rounded to an integer and separated by commas. Send `STATS\n` between requests for current free internal RAM, minimum since boot and largest free block in bytes.

## Integration limits

- The S3 configuration uses **275,868 bytes of static internal RAM** including 254,976 bytes of aligned projection weights. Free internal heap fell from 98,976 to 40,704 bytes on our stand-alone test. A device with only 38 KB free before loading the engine cannot assume this performance. The flash-weight variant still needs memory for tasks, the renderer and queues. An experimental run with weights in flash took 16.81 s for the 5.12 s sample.
- The C3 started with 303,288 bytes of free heap and reported a minimum of 123,632 bytes during the three captures. Long or heavily mixed inputs may exhaust it. Use shorter utterances if necessary.
- The [packer](../../tools/flash.c) preserves projection weights with an exact per-row scale. The fast path uses 16-bit activations. The S3 runs vector inference and waveform generation on different cores. The C3 uses scalar integer dot products and a fixed-point FFT. The [decoder](../../src/streaming.h) computes the mixed-language guide only where it can affect an English phone, retaining the entire convolution context.
- `make test-stream` compares the full-precision stream byte for byte against desktop, checks timing and waveform error on the portable fast path, and exercises profiles, cancellation and filter response. Hardware timings require a board.
