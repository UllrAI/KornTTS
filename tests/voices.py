"""Check voice selection, reproducible PCM and switching languages."""

from pathlib import Path
import subprocess
import sys
import tempfile
import wave

def check(exe, rate=24000, presets=("female", "male", "child")):
    with tempfile.TemporaryDirectory() as tmp:
        wav = Path(tmp) / "test.wav"

        def speak(text, *args):
            subprocess.run(
                [exe, *args, text, wav], check=True, stdout=subprocess.DEVNULL
            )
            with wave.open(str(wav)) as f:
                assert (f.getnchannels(), f.getframerate(), f.getsampwidth()) == (
                    1,
                    rate,
                    2,
                )
                data = f.readframes(f.getnframes())
            wav.unlink()
            return data

        for words in ["飞机马上起飞了。", "Please turn off your phone."]:
            voices = [
                speak(words, "--voice", v, "--flat")
                for v in presets
            ]
            assert len(set(voices)) == 3
            assert speak(words, "--flat") == voices[presets.index("child")]
        for v in presets:
            args = ["--voice", v]
            data = speak("欢迎回来！The door is open.", *args)
            assert data == speak("欢迎回来！The door is open.", *args)
            assert len(
                speak(
                    "First test. "
                    + "We can read long English words. " * 4
                    + "欢迎回来" * 10,
                    *args,
                )
            ) > len(data)
        fail = subprocess.run(
            [exe, "--voice", "invalid", "你好", wav], capture_output=True
        )
        assert fail.returncode and not wav.exists()

if __name__ == "__main__":
    if len(sys.argv) == 6:
        check(Path(sys.argv[1]).resolve(), int(sys.argv[2]), sys.argv[3:])
    else:
        check(Path(sys.argv[1]).resolve())
