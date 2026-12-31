"""The flash palettes and rolling convolution must preserve the complete waveform."""
from pathlib import Path
from subprocess import DEVNULL, run
from tempfile import TemporaryDirectory

cases = [
    ("你好，Hi!", []),
    ("早安。", []),
    ("Hello!", []),
    ("一二三，试试中英文。", ["--speed", "0.6"]),
    ("The next stop is Central Park. 请从右侧车门下车。", ["--speed", "1.6"]),
    ("电脑还剩 6.40 GB，照片占了 218 MB。", []),
    ("Hi. 见到你很高兴！", ["--flat"]),
    ("她说 see you later 然后上了车，" * 4 + "我点了点头。", ["--pitch", "190"]),
]
with TemporaryDirectory() as directory:
    for voice in ("child", "female", "male"):
        for line, options in cases:
            wav = Path(directory) / "audio.wav"
            results = []
            for exe in ("build/korntts", "build/esp32/stream"):
                run([exe, "--voice", voice, *options, line, wav], stdout=DEVNULL, check=True)
                results.append(wav.read_bytes())
                wav.unlink()
            assert results[0] == results[1], (line, voice, options)
print(f"{len(cases) * 3} identical dense and streaming WAV files.")
