"""Smoke tests for the CLI and both languages, no external modules."""

from array import array
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import wave

TTS = Path(sys.argv.pop(1) if len(sys.argv) > 1 else "./tts").resolve()

RATE = int(sys.argv.pop(1)) if len(sys.argv) > 1 and sys.argv[1].isdigit() else 24000

class SpeechTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "voice.wav"

    def run_tts(self, text, *options, ok=True):
        result = subprocess.run([TTS, *options, text, self.path], capture_output=True)
        self.assertEqual(result.returncode == 0, ok, result.stderr)
        if not ok:
            return
        with wave.open(str(self.path)) as wav:
            self.assertEqual(wav.getparams()[:3], (1, 2, RATE))
            data = array("h", wav.readframes(wav.getnframes()))
            if sys.byteorder == "big":
                data.byteswap()
            self.assertEqual(len(data), wav.getnframes())
            self.assertGreater(max(data), 1000)
            self.assertLess(max(map(abs, data)), 32767)
        self.path.unlink()
        return data

    def test_readings(self):
        for text, spelling in [
            ("银行", "yin2hang2"),
            ("音乐", "yin1 yue4"),
            ("重庆", "chong2qing4"),
            ("快乐", "kuai4le4"),
            ("银行，行走", "yin2hang2,xing2zou3"),
            ("你好", "ni2hao3"),
            ("很好", "hen2 hao3"),
            ("不对", "bu2dui4"),
            ("一天", "yi4tian1"),
            ("一位", "yi2wei4"),
            ("第一位", "di4yi1wei4"),
            ("听一听", "ting1yi5ting1"),
            ("好不好", "hao3bu5hao3"),
            ("走走", "zou3zou5"),
            ("看看", "kan4kan5"),
            ("2026", "er4ling2er4liu4"),
            ("女儿", "nv3er2"),
        ]:
            with self.subTest(text=text):
                self.assertEqual(
                    self.run_tts(text, "--flat"), self.run_tts(spelling, "--flat")
                )

    def test_punctuation_and_tone(self):
        text = "欢迎回来"
        self.assertEqual(self.run_tts(text), self.run_tts(text))
        self.assertNotEqual(self.run_tts(text + "。"), self.run_tts(text + "？"))
        self.assertNotEqual(self.run_tts(text), self.run_tts(text, "--flat"))
        self.assertNotEqual(self.run_tts("ma1"), self.run_tts("ma3"))
        self.assertEqual(self.run_tts("你，好"), self.run_tts("ni3，hao3"))
        comma = self.run_tts("欢迎，回来")
        self.assertIn(bytes(2000), comma.tobytes())
        self.assertLess(len(comma), len(self.run_tts("欢迎。回来")))

    def test_controls(self):
        text = "今天天气真不错"
        fast = self.run_tts(text, "--speed", "1.6", "--pitch", "300")
        slow = self.run_tts(text, "--speed", "0.6", "--pitch", "160")
        self.assertAlmostEqual(len(slow) / len(fast), 1.6 / 0.6, delta=0.15)
        self.assertNotEqual(self.run_tts(text, "--pitch", "180"), self.run_tts(text))

    def test_phrases(self):
        # Exercise both sentence boundaries and the longest phrase workspace.
        for text in ("啊", "雨。雨停了。雨。", "一二三四五六七八九十" * 10):
            with self.subTest(text=text):
                self.run_tts(text, "--speed", "1.6", "--pitch", "160")
        # A change in the final tone should affect the preceding syllable.
        self.assertNotEqual(
            self.run_tts("ma1ma2")[: RATE // 10], self.run_tts("ma1ma4")[: RATE // 10]
        )
        self.assertEqual(
            self.run_tts("ma1ma2", "--flat")[: RATE // 10],
            self.run_tts("ma1ma4", "--flat")[: RATE // 10],
        )

    def test_english(self):
        for w in [
            "a",
            "hello1",
            "We’re ready!",
            "Xylophonic zephyrs",
            "B" * 65,
            "ESP32 supports TTS.",
            "Hello，欢迎回来。How are you?",
        ]:
            with self.subTest(w=w):
                self.assertEqual(self.run_tts(w), self.run_tts(w))
        for a, b in [
            ("HELLO", "hello"),
            ("I’m here", "I'm here"),
            ("💬你好，hello🌧️world！✨", "你好，hello world！"),
            ("Ｃａｆé！", "Cafe!"),
            ("TTS", "T T S"),
            ("I have 23 books", "I have twenty three books"),
            ("It is 3.5 seconds", "It is three point five seconds"),
            ("电量还有25%", "电量还有百分之二十五"),
        ]:
            with self.subTest(a=a):
                self.assertEqual(self.run_tts(a), self.run_tts(b))
        self.assertNotEqual(self.run_tts("Really?"), self.run_tts("Really."))
        self.assertGreater(len(self.run_tts("Hi，你好。")), len(self.run_tts("Hi")))
        self.assertNotEqual(self.run_tts("plinbar"), self.run_tts("plinbat"))

    def test_invalid(self):
        for args in [
            ("",),
            ("？！",),
            ("💬",),
            ("ni0",),
            ("字", "--pitch", "nan"),
            ("字", "--pitch", "1"),
            ("字", "--speed", "1?"),
            ("字", "--speed", "0"),
        ]:
            self.run_tts(*args, ok=False)
            self.assertFalse(self.path.exists())
        self.path.write_bytes(b"original")
        self.run_tts("你好", ok=False)
        self.assertEqual(self.path.read_bytes(), b"original")

if __name__ == "__main__":
    unittest.main()
