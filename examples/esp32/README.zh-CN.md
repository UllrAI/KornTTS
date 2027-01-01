# 在 ESP32-S3 和 ESP32-C3 上运行 KornTTS

[English](README.md) · [对比两块板的样音](https://korntts.ullrai.com/zh/#roadmap) · [逐句数据](measurements.csv) · [模型使用范围](../../MODEL-LICENSE)

开发板离线把 UTF-8 文本合成为 16 位单声道 PCM。电脑发送文字，检查返回的采样点数和 CRC32，再封装成 WAV。加上 `--play` 可以在电脑上边收边听。示例程序通过串口传输音频。如果要接板载扬声器，可将 `TtsSink` 接入自己的音频驱动。

## 真机实测

每项测一次，采用默认语速、音高和 24 kHz 输出。**首块**从电脑收到开发板应答算起，直到收到首个完整音频包。**总耗时**由开发板计时，包含写入串口的时间。总耗时除以音频时长就是实时率 RTF。小于 1 表示该句合成快于播放，整机能否连续播放还取决于其他任务和缓冲。

| 文字和 WAV | 芯片 | 音色 | 时长（秒） | 首块（秒） | 总耗时（秒） | RTF |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| [你好，Hi!](../../web/esp32/s3-child.wav) | S3 | 童声 | 1.088 | 0.184 | 0.816 | 0.750 |
| [早安。](../../web/esp32/s3-female.wav) | S3 | 女声 | 0.736 | 0.283 | 0.464 | 0.631 |
| [Hello!](../../web/esp32/s3-male.wav) | S3 | 男声 | 0.704 | 0.165 | 0.479 | 0.680 |
| [你好，Hi!](../../web/esp32/child.wav) | C3 | 童声 | 1.088 | 7.703 | 39.244 | 36.070 |
| [早安。](../../web/esp32/female.wav) | C3 | 女声 | 0.736 | 4.627 | 19.886 | 27.019 |
| [Hello!](../../web/esp32/male.wav) | C3 | 男声 | 0.704 | 4.645 | 19.677 | 27.950 |

- **ESP32-S3** 芯片版本 0.2，双核 240 MHz，16 MB 闪存，8 MB 八线 PSRAM，使用 USB 转串口连接 UART0，波特率 921600。应用固件 **790,096 字节**。[14 条测试语音](measurements.csv)的 RTF 为 **0.609 至 0.803**，首块等待 165 至 548 毫秒。[较长的混读样音](../../web/esp32/s3-mixed.wav)长 5.120 秒，合成用时 3.570 秒。同一块 S3 在优化前使用单任务版本，生成第一句「你好，Hi!」用了 12.272 秒。
- **ESP32-C3** 芯片版本 0.4，单核 160 MHz，4 MB 闪存，无 PSRAM，使用原生 USB Serial/JTAG。应用固件 **782,864 字节**。[上一版](https://github.com/UllrAI/KornTTS/tree/11ee4fd/examples/esp32)在这块板上生成第一句需要 242.808 秒。新版仍不适合实时对话。

应用固件含运行时、词表和模型，不含引导程序和分区表。S3 的 14 句、C3 的 3 句默认采样率录音与 arm64 桌面版的采样点数分别一致，最低波形相关系数分别为 0.9992 和 0.9999。相关系数反映信号变化，听感和自然度还需要试听判断。

## 编译和试听

准备 C11 编译器、Make、Python 3、PlatformIO Core 和 pySerial。实测使用 PlatformIO 6.2.0，平台版本在 [platformio.ini](platformio.ini) 中指定。关闭串口监视器，按下表选择目标和对应的接口。

| 编译目标 | 硬件和接口 |
| --- | --- |
| `esp32s3-n16r8` | 高速版，S3、16 MB 闪存、8 MB 八线 PSRAM，UART0 |
| `esp32s3-lowram` | 同一硬件，投影权重放在闪存，省下 254,976 字节内部 RAM，速度较慢 |
| `esp32c3` | 单核整数运算，C3 原生 USB |
| `esp32s3` / `esp32s3-uart` | 单任务参考版本，分别用原生 USB 和 UART0 |

**以下上传命令会写入引导程序、分区表和应用，可能覆盖已有固件和数据。** 请使用匹配的开发板。已有自定义分区的设备请沿用其固件更新流程。

```sh
# 在仓库根目录运行，替换板型和串口
make test-stream
pio device list
TARGET=esp32s3-n16r8
PORT=/dev/cu.usbmodem101
make esp32 ESP_BOARD="$TARGET"
pio run -d examples/esp32 -e "$TARGET" -t upload --upload-port "$PORT"
```

刷好固件后，只需 Python 和 pySerial 即可保存 WAV。实时试听另需 FFmpeg 提供的 `ffplay`。只接了一台 USB 串口设备时，可省略 `--port`。

```sh
python3 examples/esp32/capture.py --port "$PORT" '你好，Hi!' child.wav
python3 examples/esp32/capture.py --port "$PORT" --voice female '早安。' female.wav
python3 examples/esp32/capture.py --port "$PORT" --voice male 'Hello!' male.wav
python3 examples/esp32/capture.py --port "$PORT" --play --rate 16000 \
    --profile examples/esp32/voices/warm.json '雨停了，let us go!' warm.wav
```

每次选择新文件名。单行最多 511 个 UTF-8 字节，包含采样率和音色标记及一个空格。选择 16 kHz 时，开发板对默认输出做低通滤波和连续重采样，PCM 传输量减少三分之一。上述长句在 S3 上用时 3.776 秒，略慢于默认模式。

## 换音色无需刷机

选择 `--voice child`（默认童声）、`female`（女声）或 `male`（男声），也可以按句传入 [JSON 音色配置](voices/warm.json)。所有音色共用声学模型。配置只调整音高和频谱特征，不含录音、模型权重或可执行代码。下一句省略配置就会恢复默认音色。[child.json](voices/child.json) 与内置童声使用相同参数。

| 字段 | 范围 | 作用 |
| --- | --- | --- |
| `pitch_octaves` | −1 至 1 | 按八度升降音高 |
| `pitch_range` | 0.5 至 1.5 | 调节围绕 245 Hz 的音高起伏 |
| `formant_scale` | 0.75 至 1.35 | 缩放共振峰频率 |
| `tilt` | −0.6 至 0.6 | 高频对数增益 |
| `tilt_knee` | 20 至 120 | 高频增益不再变化的频点序号 |
| `gain` | −0.5 至 0.5 | 谐波对数增益 |

流式 C 接口可直接将 `TtsProfile` 和 PCM 回调传给 `tts_profile`。串口请求格式为 `[16:]音色 文本\n`。自定义音色以 `@` 开头，后接上表六项数值，按顺序乘以 1,000、取整，用逗号分隔。两次请求之间可发送 `STATS\n`，依次返回内部 RAM 当前空闲量、启动以来最小空闲量和最大连续空闲块，单位为字节。

## 集成时的限制

- S3 高速版占用 **275,868 字节静态内部 RAM**，其中对齐的投影权重占 254,976 字节。独立固件启动后，内部可用堆从 98,976 字节降至最低 40,704 字节。若整机在加载引擎前就只剩 38 KB，不能直接套用高速版成绩。权重放闪存的版本仍需为任务、渲染和队列分配内存。该方案在开发时的一次实测中，生成 5.12 秒混读音频用了 16.81 秒。
- C3 启动后有 303,288 字节空闲堆，三次测试的最低值为 123,632 字节。较长的混读文本仍可能耗尽内存，可按句发送。
- [打包工具](../../tools/flash.c)按行保存精确缩放系数，投影权重可无损还原。加速版的激活值使用 16 位精度。S3 将向量推理和波形生成分给两颗核心，C3 使用整数点积和定点 FFT。[解码器](../../src/streaming.h)根据卷积所需的上下文，跳过不会影响英文发音的辅助音色计算。
- `make test-stream` 逐字节比较全精度流式版和桌面版，检查加速版的时长和波形误差，并测试音色配置、取消输出和滤波效果。测速需要真机。
