# KornTTS on ESP32-C3

[中文说明](README.zh-CN.md) · [Listen to all three captures](https://korntts.ullrai.com/#roadmap) · [Model terms](../../MODEL-LICENSE)

This is a **non-real-time** experiment. The board turns UTF-8 into 24 kHz mono PCM16. USB Serial/JTAG carries the input text and the resulting samples. The computer only checks the payload and wraps it in a WAV file. No Wi-Fi, speaker, external RAM or hosted inference is required.

## Measurements

We ran the three requests below in order on one ESP32-C3 revision 0.4, single core at 160 MHz with 4 MB of flash and no PSRAM. Each result is one observation at normal speed, with the default pitch setting. The application image was **792,224 bytes** including runtime, dictionaries and model. This excludes the bootloader and partition table.

| Text | Voice | Samples | Audio | First PCM | Total | RTF |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| [你好，Hi!](../../web/esp32/child.wav) | Child | 26,112 | 1.088 s | 56.99 s | 242.808 s | 223.17 |
| [早安。](../../web/esp32/female.wav) | Female | 17,664 | 0.736 s | 30.70 s | 101.376 s | 137.74 |
| [Hello!](../../web/esp32/male.wav) | Male | 16,896 | 0.704 s | 30.61 s | 98.184 s | 139.47 |

First PCM is measured on the host after the board acknowledges the request. Total is the board's elapsed time inside `tts_voice`, including USB writes. Real-time factor (RTF) divides that time by the audio length. Sustained real-time synthesis requires RTF at or below 1. The three lines differ in content and length, so the times cannot rank voice presets.

The board reported 303,288 bytes of free heap before synthesis and a minimum of 163,284 bytes over the run. The 20 KiB synthesis task stack retained at least 10,204 bytes. Memory varies with the input. Long or highly mixed phrases can still run out of memory.

All three captures matched the macOS arm64 v0.1.1 reference in sample count. The largest absolute sample differences were 3, 1 and 1 respectively, in 16-bit PCM units. All three normalized waveform correlations exceeded 0.99999999. The platforms use different math libraries. These are signal comparisons. Naturalness still requires listening tests.

## Build and capture

Use a C11 host compiler, make, Python 3, PlatformIO Core and pySerial. We used PlatformIO Core 6.2.0 and the pinned Espressif 32 platform in [platformio.ini](platformio.ini). Run from the repository root.

```sh
make test-stream
make esp32
pio device list
```

**Use a spare board or back up your device first.** The upload below installs a bootloader, a partition table and the example firmware for the selected board. It can replace existing applications and data. Use the native USB Serial/JTAG connector, close the serial monitor and substitute the port reported on your machine.

```sh
PORT=/dev/cu.usbmodem101
pio run -d examples/esp32 -e esp32c3 -t upload --upload-port "$PORT"
python3 examples/esp32/capture.py --port "$PORT" '你好，Hi!' child.wav
python3 examples/esp32/capture.py --port "$PORT" --voice female '早安。' female.wav
python3 examples/esp32/capture.py --port "$PORT" --voice male 'Hello!' male.wav
```

Each request is a single line of up to 511 UTF-8 bytes including the preset name and one space. Pick a fresh output path. The capture utility checks the sample count and CRC32 before saving. The host-only test `make test-stream` compares the two execution paths byte for byte and tests sink cancellation.

## How it fits

- [The packer](../../tools/flash.c) expands the original parameters on the host and stores the distinct float values for each projection row in a flash-resident table. The indices are lossless. The model remains at its original precision.
- [The streaming decoder](../../src/streaming.h) maintains the full receptive field of each convolution using ring buffers. It keeps pitch for the whole phrase and recomputes intermediate features to save RAM. Mixed speech keeps the additional timbre prediction.
- [The renderer](../../src/renderer.c) keeps three neighbouring spectra. It uses the same 24 kHz excitation, 1,024-point transforms and overlap as the desktop build.

### ESP32-S3

`make esp32 ESP_BOARD=esp32s3` cross-compiles the same program for the S3 DevKitC-1. The build produced a 781,968-byte application. **No S3 device was benchmarked.** Inference currently runs in one task. A second CPU core does not automatically parallelize the two acoustic passes. To benchmark compatible hardware, select `-e esp32s3` when uploading and repeat the same captures.
