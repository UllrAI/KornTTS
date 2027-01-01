[![KornTTS，两种语言，三种音色，不到 300 KB](assets/banner.png)](https://korntts.ullrai.com/zh/)

**[在线试听](https://korntts.ullrai.com/zh/)** · [English](README.md) · [下载](https://github.com/UllrAI/KornTTS/releases/latest) · [路线图](#路线图) · [C 接口](include/tts.h) · [参与贡献](CONTRIBUTING.md) · [品牌说明](BRANDING.md)

# KornTTS

**中英混读，女声、男声、童声，全部装进 291,027 字节。** 一个 WebAssembly 文件就装下了合成引擎、发音词表和全部音色参数。Apple Silicon 上的独立程序是 282,936 字节。选用其中一个，断网也能合成。

KornTTS 是 UllrAI 开发的离线文字转语音引擎。普通话和英文可以写在同一句里。女声、男声和童声共用一套量化声学模型，输出 24 kHz 单声道 PCM16 音频。无需调用系统语音、拼接真人录音或连接推理服务。

> 原创代码采用 [Apache-2.0](LICENSE) 许可。[内置模型参数](MODEL-LICENSE) **仅供非商业研究**。命令行程序、浏览器版本和下载包都含有这些参数。详见[来源说明](NOTICE)。

在[中文演示页](https://korntts.ullrai.com/zh/)点「随机例句」，可以听到日常短句、多音字、绕口令和中英混读。连续点「中文」「English」或「混读」会轮换同类例句。演示页、命令行、C 和 JavaScript 接口默认使用童声。切换音色可以对照同一段文字。

粘贴整篇文章，点**播放**即可边生成边听。可以随时暂停、继续，也可以在已生成的部分拖动进度。生成完成后，点 **WAV** 下载全文录音，暂停或跳转都不会影响导出的内容。

## 在 Mac 上试听

从[发布页](https://github.com/UllrAI/KornTTS/releases/latest)下载 macOS arm64 压缩包，在解压后的目录运行。程序面向 macOS 12 及以上的 Apple Silicon Mac，未做 Apple 公证。也可以按下文从源码构建。

```sh
./korntts '天快黑了。Shall we go home?' dusk.wav
./korntts --voice male --speed 0.95 'The next stop is Central Park.' park.wav
./korntts --voice female '我可以再听一次吗？' again.wav
afplay dusk.wav
```

每次换一个新的文件名，程序会拒绝覆盖已有文件。`--voice` 可选 `child`（默认）、`female` 或 `male`。`--speed` 调语速，范围 0.6 到 1.6。`--pitch` 调基准音高，范围 160 到 300 Hz，默认 225。`--flat` 用于检查平调。

中英混读时建议整段一次传入，让引擎利用上下文保持音色一致。可以写 `yin2hang2` 等数字调拼音指定汉字读音。支持常见数字、英文单词、缩写和部分带单位的数量。遇到没有读音的字或符号时，会跳过它们，继续朗读下文。多音字、专名和英文连读仍可能出错。

## 浏览器和 Node.js

解压 [WebAssembly 包](https://github.com/UllrAI/KornTTS/releases/latest)，把 `korntts.mjs` 和 `korntts.wasm` 放在同一个 HTTP 目录里。网页中放一个按钮，再用模块脚本调用。

```js
import { loadKorn, wav } from './korntts.mjs';

const engine = await loadKorn();
const pcm = engine.speak('Ready? 我们出发吧。', { speed: 1 });
const file = wav(pcm, engine.sampleRate);
const audio = new Audio(URL.createObjectURL(new Blob([file], { type: 'audio/wav' })));
document.querySelector('button').onclick = () => audio.play();
```

Node.js 20 及以上版本可用 `node:fs/promises` 的 `await readFile('./korntts.wasm')` 作为 `loadKorn` 的参数。一次性合成的 `speak()` 接口返回独立的 `Int16Array`，单次最多接受 4,096 字节的 UTF-8 文本，最长输出五分钟。

### 长文本

请配套使用同一版本的 [korntts.mjs](wasm/korntts.mjs) 和 [korntts.wasm](web/korntts.wasm)。演示页在 [Web Worker](web/worker.mjs) 中调用 `engine.stream(text, options)`。引擎一次解析全文，保留中英文上下文，然后按语句逐段返回独立的 PCM 数据和合成进度。进度按已处理的发音单元占比计算，每段已含所需的停顿。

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

[播放器](web/player.mjs)只提前调度几段音频，保留原始 PCM 用于导出。演示页没有固定字数限制，也不再限于五分钟。全文解析需要占用 WebAssembly 内存，浏览器还需保存音频，每分钟约 2.88 MB。单个标准 WAV 的容量上限约为 4 GiB。

## 自己构建

```sh
git clone https://github.com/UllrAI/KornTTS.git
cd KornTTS
make
./build/korntts 'Hello, 世界！' hello.wav
make test
```

命令行版只需要 C11 编译器、make 和系统数学库。测试需要 Python 3。[C 接口](include/tts.h)以流式回调输出音频，每块最多 256 个采样点。可以直接参考[回调示例](tests/api.c)。

```sh
sh tools/wasi.sh "$PWD/build/wasi-sdk"
export WASI_SDK_PATH="$PWD/build/wasi-sdk"
make test-wasm site
python3 tests/site.py
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/site
```

安装脚本会校验 WASI SDK 35 的下载文件。有现成 SDK 可以跳过安装。`make test-wasm` 需要 Node.js 20 或以上版本。[Docker 演示站](Dockerfile)使用仓库内预编译的 WASM，CI 会重新构建并逐字节比对。

## 到底有多小

| 项目 | 文件 | 字节 | 语言 | 音色 |
| --- | --- | ---: | --- | --- |
| **KornTTS** | [WASM](web/korntts.wasm) | **291,027** | 普通话、英语，支持混读 | 3 种，女声、男声、童声 |
| [AnyTTS-zh Tiny](https://github.com/rgrluo/anytts-zh/tree/16fd95be89c43e46c39c7f7bde03df9f520314bf/docs/wasm) | WASM | 332,964 | 普通话 | 1 种，女声 |
| [AnyTTS-zh S](https://github.com/rgrluo/anytts-zh/tree/16fd95be89c43e46c39c7f7bde03df9f520314bf/docs/wasm) | WASM | 1,261,874 | 普通话 | 1 种，女声 |
| [mili-tts v0.3.1](https://github.com/kevinzhow/mili-tts/releases/tag/v0.3.1) | GGUF Q8_0 | 5,454,624 | 普通话、英语，支持混读 | 3 种，2 种女声、1 种男声 |
| [Kokoro-82M](https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX/blob/1939ad2a8e416c0acfeecc08a694d14ef25f2231/onnx/model_quantized.onnx) | 量化 ONNX | 92,361,116 | 8 种，含普通话和英语 | [54 种，另行下载](https://huggingface.co/hexgrad/Kokoro-82M/blob/main/VOICES.md) |

三份 WASM 文件均包含表列音色。mili-tts 的共享模型为 5,067,648 字节，每份音色参数为 128,992 字节。表中计入三种音色，只用一种时合计 5,196,640 字节。Kokoro 只列模型文件，音色另载。两者均未计入运行时和文本前端。美式和英式英语合计为一种语言。

按 1 KB 等于 1,000 字节计算。运行 `wc -c build/korntts build/korntts.wasm` 可以复测。不同平台、编译器和链接器会带来差异。表中不计 JS、网页、宿主、运行内存及输出音频。原生和 WASM 两种格式无需同时下载。WASM 内存上限是 96 MiB。这里只比较文件大小，尚未进行真人自然度盲测。

## 路线图

### ESP32

两块板均可离线合成。双核 **ESP32-S3 N16R8** 上，14 条测试语音的合成用时都短于播放时长。以童声「你好，Hi!」为例，音频长 1.088 秒，电脑在 0.184 秒后收到首块，整句合成用时 0.816 秒。无 PSRAM 的 **ESP32-C3** 生成同一句话从 242.808 秒降到 39.244 秒，仍未达到实时。

示例程序支持串口流式输出，每次请求可选内置音色或传入 JSON 音色配置。以上测试使用默认的 24 kHz 输出，带宽有限时可选 16 kHz。

**下一步**　继续优化 ESP32，缩短首音等待，减少内部 RAM 占用，测试长文本和多任务运行时的播放流畅度。

[对比两块板的真机样音](https://korntts.ullrai.com/zh/#roadmap) · [实测和复现步骤](examples/esp32/README.zh-CN.md) · [逐句数据](examples/esp32/measurements.csv)

## 名字和思路

古诺尔斯语 [*korn*](https://oldnorsedictionary.com/home/word/korn) 意为谷粒或种子。UllrAI 得名于北欧神话中的乌勒尔（Ullr）。我们把一段声波放进一粒谷物里，画成了 KornTTS 的标志。

[《Beating Neural Nets with Code》](https://trinkle23897.github.io/beating-neural-nets/)启发我们把能用规则描述的部分写成程序，再用未见过的句子检查效果。发音、分句和波形生成用 C 实现，小型神经网络学习时长、音高和频谱残差。两级频谱码本和索引共 3,732 字节。码本思路参考 [Voxlet Compact](https://github.com/SudoMaker/Voxlet/tree/0ba7d24bcfc863962451f08e60666feb99734a1f/compact)，自行拟合，没有引入 Voxlet 的代码或码本。

详见[技术与评测说明](docs/engine.md)、[第三方声明](LICENSES/)和[更新记录](CHANGELOG.md)。仓库包含推理源码与已拟合的参数，不分发训练数据或教师模型。
