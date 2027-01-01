"""Publish both locales from the very same WebAssembly build."""
import hashlib
import json
import shutil
import wave
from html import escape
from pathlib import Path
from string import Template

ROOT = "https://korntts.ullrai.com/"
REPO = "https://github.com/UllrAI/KornTTS"
WIKI = "https://oldnorsedictionary.com/home/word/korn"
TINY = "https://github.com/rgrluo/anytts-zh/tree/16fd95be89c43e46c39c7f7bde03df9f520314bf/docs/wasm"
MILI = "https://github.com/kevinzhow/mili-tts/releases/tag/v0.3.1"
KOKORO = ("https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX/"
          "blob/1939ad2a8e416c0acfeecc08a694d14ef25f2231/onnx/model_quantized.onnx")
CATALOG = "https://huggingface.co/hexgrad/Kokoro-82M/blob/main/VOICES.md"
OUT = Path("build/site")
WASM = Path("build/korntts.wasm")
size = WASM.stat().st_size
if not (0 < size < 300000):
    raise SystemExit("Check the published size claim before releasing this build")
kb = f"{size / 1000:.1f}"
examples = json.loads(Path("web/examples.json").read_text())
common = dict(root=ROOT, repo=REPO, anytts=TINY, mili=MILI, kokoro=KOKORO, catalog=CATALOG, size=f"{size:,}",
              appVersion=hashlib.sha256(Path("web/app.mjs").read_bytes()).hexdigest()[:12],
              cssVersion=hashlib.sha256(Path("web/style.css").read_bytes()).hexdigest()[:12],
              examples=json.dumps(examples, ensure_ascii=False).replace("<", "\\u003c"))
en = dict(
    lang="en", url=ROOT, locale="en_US", otherlocale="zh_CN", home="/",
    language="English", choose="Language", currentEn='aria-current="page"', currentZh="",
    title="KornTTS — Offline Mandarin & English text to speech under 300 KB",
    description=f"Try KornTTS by UllrAI, a {kb} KB text-to-speech engine for Mandarin, English and mixed text. Listen as you generate speech and save the full 24 kHz WAV.",
    alt="KornTTS. Mandarin + English. 3 voices. Under 300 KB.",
    headline=f"Text to speech<br>in {kb} KB.", tagline="<strong>Mandarin + English.</strong> Three voices. Fully offline.",
    demo="Text to speech demo", shuffle="Shuffle", mixed="Mixed", enter="Type or paste a passage in Mandarin, English or both…",
    clear="Clear", voice="Voice", female="Female", male="Male", child="Child", speed="Speed", pitch="Pitch",
    load="Loading", seek="Seek in audio", download="Download WAV", nojs="Enable JavaScript and WebAssembly to listen.",
    local="Your text stays on this device.", research="Non-commercial research only",
    sizeHeading="What fits in 300 KB?",
    sizeText=f"The C engine, pronunciation tables and acoustic model fit in one {size:,}-byte WebAssembly file. All three presets share it. No extra voice packs to download.",
    get="Download KornTTS", project="Project", languages="Language", presets="Voices", bytes="Bytes", model="ONNX",
    bilingual="Mandarin + English", ours="3 · Female, male, child", mandarin="Mandarin", single="1 · Female",
    miliVoices="3 · 2 female, 1 male", multi="8 languages", catalogCount="54 separate",
    scope="Uncompressed bytes, excluding the UI, JS and working memory. WASM files include the listed voices. For mili-tts we count the shared model and three voice adapters. Kokoro lists the model alone. Both model totals exclude the runtime and text frontend. Size does not measure speech quality.",
    roadmap="Roadmap", experimental="Experimental", nextStep="Next steps",
    boardGuide=REPO + "/tree/main/examples/esp32", reproduce="ESP32 test guide",
    boardDetail="On our dual-core ESP32-S3 with 8 MB of PSRAM, all 14 test clips took less time to synthesize than to play. The 1.088 s greeting “你好，Hi!” took 0.816 s on the S3 and 39.244 s on an ESP32-C3 without PSRAM.",
    boardPlan="We’ll keep optimizing ESP32 synthesis for faster first audio and lower internal RAM use, and test longer passages with other tasks running.",
    boardTitle="Listen and compare synthesis times",
    boardSpec="Each button shows how long the board took. Select a time to hear the captured audio.",
    sample="Voice clip", play="Play",
    boardNote="One run per board and phrase, with 24 kHz output and serial writes included. The S3 ran at 240 MHz and the C3 at 160 MHz. Other workloads can change these results.",
    about="About KornTTS", why="Why the name Korn?",
    name=f'Old Norse <a href="{WIKI}"><i>korn</i></a> means a grain or seed. UllrAI takes its name from the Norse god Ullr. A single grain with a waveform inside is our way of drawing a complete speech engine in very little space.',
    how="How is the voice made?",
    architecture="A compact neural network predicts timing, pitch and spectral detail. Two codebooks capture recurring patterns. A harmonic and noise synthesizer turns them into sound. The child preset is a transformation of the same voice. Names, accents and language switches can still sound uneven.",
    offline="Can I use it offline?",
    privacy=f'This page runs locally once loaded. Paste an article and press Play to listen while the browser generates the rest. Download the complete 24 kHz mono, 16-bit WAV when it finishes. Very long recordings may exceed device memory or the 4 GiB WAV limit. For offline use after closing the page, download the <a href="{REPO}/releases/latest">standalone CLI</a>. The official site uses Umami to count page views, shuffles, plays and downloads. Text and audio stay on your device.',
    license="Can I use this commercially?",
    rights=f'Original code is available under <a href="/LICENSE.txt">Apache 2.0</a>. The <a href="/MODEL-LICENSE.txt">bundled parameters</a> are for non-commercial research only. No commercial clearance for the voice or generated audio is included. See <a href="/NOTICE.txt">data and model credits</a>.',
    source="Source", issue="Report an issue", notices="Notices")
zh = dict(
    lang="zh-Hans", url=ROOT+"zh/", locale="zh_CN", otherlocale="en_US", home="/zh/",
    language="简体中文", choose="选择语言", currentZh='aria-current="page"', currentEn="",
    title="KornTTS 中文语音合成与中英混读｜不到 300 KB 的离线文字转语音引擎",
    description=f"在线体验 UllrAI 的 KornTTS。仅 {kb} KB 的离线语音合成引擎，支持普通话、英语和中英混读。三种音色，长文自动分段，边生成边听，完整导出 24 kHz WAV。",
    alt="KornTTS，两种语言，三种音色，不到 300 KB。",
    headline=f"中英文语音合成<br>只需 {kb} KB", tagline="<strong>中英混读，三种音色。</strong>女声、男声、童声。",
    demo="文字转语音体验", shuffle="随机例句", mixed="混读", enter="粘贴中文、英文或混合长文，自动分段朗读…", clear="清空",
    voice="音色", female="女声", male="男声", child="童声", speed="语速", pitch="音高", load="加载中",
    seek="播放进度", download="下载 WAV", nojs="请启用 JavaScript 和 WebAssembly 来试听。",
    local="文字仅在本机处理", research="内置模型仅供非商业研究",
    sizeHeading="不到 300 KB，装下了什么？",
    sizeText=f"一个 {size:,} 字节的 WebAssembly 文件，装下了 C 语言合成引擎、发音词表和声学模型。三种音色共用这一个文件，无需另下语音包。",
    get="下载 KornTTS", project="项目", languages="语言", presets="音色", bytes="字节", model="ONNX",
    bilingual="中英混读", ours="3 种 · 女、男、童", mandarin="普通话", single="1 种 · 女",
    miliVoices="3 种 · 2 女、1 男", multi="8 种语言", catalogCount="54 种另载",
    scope="按未压缩大小计算，不含网页、JS 和运行内存。WASM 均含所列音色。mili-tts 计入共享模型和三份音色参数，Kokoro 只计模型，两者均未计入运行时和文本前端。文件大小不代表音质。",
    boardSpec="点击表中的合成用时，试听对应开发板传回的声音。",
    roadmap="路线图", experimental="实验阶段", nextStep="下一步",
    boardGuide=REPO + "/blob/main/examples/esp32/README.zh-CN.md", reproduce="ESP32 实验指南",
    boardDetail="在配有 8 MB PSRAM 的双核 ESP32-S3 上，14 条测试语音的合成用时都短于播放时长。以 1.088 秒的「你好，Hi!」为例，S3 用了 0.816 秒，无 PSRAM 的 ESP32-C3 用了 39.244 秒。",
    boardPlan="继续优化 ESP32，缩短首音等待，减少内部 RAM 占用，测试长文本和多任务运行时的播放流畅度。",
    boardTitle="试听两块板的样音，对比合成用时",
    sample="样音", play="试听",
    boardNote="本次使用 24 kHz 输出，S3 为 240 MHz，C3 为 160 MHz。每项测一次，用时含串口写入。整机运行其他任务时，速度可能不同。",
    about="关于 KornTTS", why="为什么叫 Korn？",
    name=f'古诺尔斯语 <a href="{WIKI}"><i>korn</i></a> 意为谷粒或种子。UllrAI 得名于北欧神话中的乌勒尔（Ullr）。我们在一粒谷物里画了一段声波，呼应把完整语音引擎装进极小空间的想法。',
    how="声音是怎样生成的？",
    architecture="小型神经网络预测时长、音高和频谱细节。两张码本存储反复出现的频谱特征，再由谐波与噪声合成器生成声音。童声来自同一声学模型的参数变换。多音字、专名和语言切换有时仍不自然。",
    offline="可以完全离线使用吗？",
    privacy=f'页面加载后即可在本地合成。粘贴整篇文章，点「播放」就能边生成边听。完成后可下载完整的 24 kHz 单声道、16 位 WAV。长文没有固定字数上限，实际长度受设备内存和单个 WAV 约 4 GiB 的容量限制。需要在关闭网页后离线使用，请下载<a href="{REPO}/releases/latest">独立命令行程序</a>。本站使用 Umami 统计页面访问、随机例句、播放和下载次数，不上传输入文字或音频。',
    license="能用在商业产品里吗？",
    rights='原创代码采用 <a href="/LICENSE.txt">Apache 2.0</a> 许可。<a href="/MODEL-LICENSE.txt">内置参数</a>仅供非商业研究，没有提供音色或生成语音的商业授权。详见<a href="/NOTICE.txt">数据与模型来源</a>。',
    source="源代码", issue="反馈问题", notices="许可声明")


def schema(page):
    org = {"@id": ROOT + "#org"}
    site = {"@id": ROOT + "#site"}
    app = {"@id": ROOT + "#app"}
    graph = [
        {**org, "@type": "Organization", "name": "UllrAI", "url": "https://ullrai.com/"},
        {**site, "@type": "WebSite", "name": "KornTTS", "url": ROOT, "publisher": org},
        {**app, "@type": "WebApplication", "name": "KornTTS", "url": ROOT, "publisher": org,
         "applicationCategory": "MultimediaApplication", "operatingSystem": "Any",
         "browserRequirements": "WebAssembly and Web Workers", "isAccessibleForFree": True,
         "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD", "url": page["url"]},
         "image": ROOT+"social.png", "sameAs": REPO, "inLanguage": ["en", "zh-Hans"],
         "license": ROOT+"MODEL-LICENSE.txt", "description": page["description"]},
        {"@type": "WebPage", "@id": page["url"]+"#page", "url": page["url"], "isPartOf": site,
         "name": page["title"], "description": page["description"], "inLanguage": page["lang"],
         "mainEntity": app},
    ]
    return json.dumps({"@context": "https://schema.org", "@graph": graph}, ensure_ascii=False)


def board_rows(page):
    rows = []
    for row in measurements:
        voice, line = page[row["voice"]], row["text"]
        cells = []
        for board in ("s3", "c3"):
            prefix = "s3-" if board == "s3" else ""
            path = f"esp32/{prefix}{row['voice']}.wav"
            with wave.open(str(OUT / path)) as audio:
                seconds = audio.getnframes() / audio.getframerate()
            elapsed = row[board]["micros"] / 1e6
            label = f"{page['play']} · ESP32-{board.upper()} · {voice} · {line} · {elapsed:.3f} s"
            cells.append(
                f'<td><a class="sample" href="/{path}" aria-label="{escape(label)}">'
                f'<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M5 3L17 10 5 17Z"/></svg>'
                f'{elapsed:.3f} s</a></td>'
            )
        rows.append(
            f'<tr><th scope="row">{escape(line)}<span>{voice} · {seconds:.3f} s</span></th>'
            f'{"".join(cells)}</tr>'
        )
    return "\n".join(rows)


OUT.mkdir(parents=True, exist_ok=True)
shutil.copytree("web/esp32", OUT / "esp32", dirs_exist_ok=True)
measurements = json.loads(Path("web/esp32/measurements.json").read_text())
for path in [WASM, "wasm/korntts.mjs", "web/app.mjs", "web/player.mjs", "web/worker.mjs", "web/style.css",
             "assets/icon.svg", "assets/social.png", "assets/github.svg"]:
    shutil.copyfile(path, OUT / Path(path).name)
for name in ["LICENSE", "MODEL-LICENSE", "NOTICE"]:
    shutil.copyfile(name, OUT / (name + ".txt"))
with (OUT / "NOTICE.txt").open("a") as notice:
    for path in sorted(Path("LICENSES").glob("*.txt")):
        notice.write(f"\n\n--- {path} ---\n{path.read_text()}")
template = Template(Path("web/index.html").read_text())
for folder, page in [(OUT, en), (OUT / "zh", zh)]:
    folder.mkdir(exist_ok=True)
    primary = page["lang"][:2]
    second = "en" if primary == "zh" else "zh"
    labels = {"zh": "中文", "en": "English", "mix": page["mixed"]}
    buttons = "\n        ".join(
        f'<button data-example="{code}" aria-pressed="{str(code == primary).lower()}">{labels[code]}</button>'
        for code in (primary, second, "mix")
    )
    (folder / "index.html").write_text(template.substitute(
        **page, **common, schema=schema(page), boardRows=board_rows(page), initial=escape(examples[primary][0]), exampleButtons=buttons
    ))
(OUT / "robots.txt").write_text(f"User-agent: *\nAllow: /\nSitemap: {ROOT}sitemap.xml\n")
(OUT / "sitemap.xml").write_text(f"""<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
  <url><loc>{ROOT}</loc></url>
  <url><loc>{ROOT}zh/</loc></url>
</urlset>
""")
