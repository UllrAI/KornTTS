"""The flash palettes and rolling convolution must preserve the complete waveform."""
from array import array
from io import BytesIO
from pathlib import Path
from subprocess import DEVNULL, run
from tempfile import TemporaryDirectory
import sys
import wave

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


def samples(data):
    with wave.open(BytesIO(data)) as wav:
        assert wav.getparams()[:3] == (1, 2, 24000)
        pcm = array("h", wav.readframes(wav.getnframes()))
        if sys.byteorder == "big":
            pcm.byteswap()
        return pcm


with TemporaryDirectory() as directory:
    for voice in ("child", "female", "male"):
        for line, options in cases:
            wav = Path(directory) / "audio.wav"
            results = []
            for exe in ("build/korntts", "build/esp32/stream", "build/esp32/fast"):
                run([exe, "--voice", voice, *options, line, wav], stdout=DEVNULL, check=True)
                results.append(wav.read_bytes())
                wav.unlink()
            assert results[0] == results[1], (line, voice, options)
            ref, fast = samples(results[0]), samples(results[2])
            assert len(ref) == len(fast), (line, voice, options)
            error = sum((a - b)**2 for a, b in zip(ref, fast))
            energy = sum(a * a for a in ref)
            assert error < 0.01 * energy, (line, voice, options, error / energy)
print(f"{len(cases) * 3} reference WAVs matched exactly, fast path within 1% error energy.")
