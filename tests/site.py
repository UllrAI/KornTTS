"""Check the static publish directory, independent of the browser runtime."""
import csv
import hashlib
import json
import re
import struct
import wave
import zlib
from pathlib import Path
from xml.etree import ElementTree

site = Path("build/site")
base = "https://korntts.ullrai.com/"
urls = {base, base + "zh/"}
sitemap = ElementTree.parse(site / "sitemap.xml")
assert {loc.text for loc in sitemap.findall(".//{*}loc")} == urls
assert base + "sitemap.xml" in (site / "robots.txt").read_text()
assert struct.unpack(">II", (site / "social.png").read_bytes()[16:24]) == (1200, 630)
size = (site / "korntts.wasm").stat().st_size
examples = json.loads(Path("web/examples.json").read_text())
captures = json.loads((site / "esp32/measurements.json").read_text())
assert {row["voice"] for row in captures} == {"child", "female", "male"}
with Path("examples/esp32/measurements.csv").open() as f:
    timings = list(csv.DictReader(f))
fast = [item for item in timings if item["target"] == "esp32s3-n16r8" and item["rate_hz"] == "24000"]
assert len(fast) == 14 and all(0 < float(row["rtf"]) < 1 for row in fast)
with wave.open(str(site / "esp32/s3-mixed.wav")) as wav:
    item = next(row for row in fast if "Muse" in row["text"])
    assert wav.getnframes() == int(item["samples"])
    assert f"{zlib.crc32(wav.readframes(wav.getnframes())):08x}" == item["crc32"]
for row in captures:
    lengths = []
    for board, prefix in (("s3", "s3-"), ("c3", "")):
        timing = row[board]
        target = "esp32s3-n16r8" if board == "s3" else "esp32c3"
        item = next(m for m in timings if m["target"] == target and m["voice"] == row["voice"]
                    and m["text"] == row["text"] and m["rate_hz"] == "24000")
        assert int(item["synthesis_us"]) == timing["micros"]
        assert int(item["first_ms"]) == timing["first_ms"]
        assert item["crc32"] == timing["crc32"]
        with wave.open(str(site / f"esp32/{prefix}{row['voice']}.wav")) as wav:
            assert wav.getparams()[:3] == (1, 2, 24000)
            lengths.append(wav.getnframes())
            assert 0 < timing["first_ms"] * 1000 < timing["micros"]
            assert f"{zlib.crc32(wav.readframes(wav.getnframes())):08x}" == timing["crc32"]
    assert lengths[0] == lengths[1] > 0
    assert row["s3"]["micros"] / 1e6 < lengths[0] / 24000 < row["c3"]["micros"] / 1e6
for language, path in [("en", ""), ("zh-Hans", "zh/")]:
    html = (site / path / "index.html").read_text()
    assert f'>{examples[language[:2]][0]}</textarea>' in html
    assert 'id="roadmap"' in html and "ESP32-C3" in html and "ESP32-S3" in html
    assert ("Roadmap" if language == "en" else "路线图") in html
    assert '<details class="captures">' in html
    for row in captures:
        assert row["text"] in html
        for board, prefix in (("s3", "s3-"), ("c3", "")):
            assert f'href="/esp32/{prefix}{row["voice"]}.wav"' in html
            assert f'{row[board]["micros"] / 1e6:.3f} s' in html
    assert "/kevinzhow/mili-tts/releases/tag/v0.3.1" in html
    assert f"{5_067_648 + 3 * 128_992:,}" in html
    active = re.findall(r'data-example="(\w+)" aria-pressed="true"', html)
    assert active == [language[:2]]
    assert 'id="shuffle"' in html and 'mailto:korntts@ullrai.com' in html
    assert re.findall('name="voice" type="radio" value="(\\w+)" checked', html) == ["child"]
    assert "viewport-fit=cover" in html and '<textarea id="text" rows="3"' in html
    assert 'maxlength=' not in html and 'id="progress"' in html
    assert '<audio id="speech"' in html
    for asset in ("style.css", "app.mjs"):
        version = hashlib.sha256((site / asset).read_bytes()).hexdigest()[:12]
        assert f'"/{asset}?v={version}"' in html
    assert html.count("<h1>") == 1 and f"{size:,}" in html and f"{size/1000:.1f} KB" in html
    assert f'<html lang="{language}">' in html
    assert f'rel="canonical" href="{base + path}"' in html
    assert set(re.findall('hreflang="[^"]+" href="(https://[^"]+)"', html)) == urls
    data = json.loads(re.search(r'<script type="application/ld\+json">(.*?)</script>', html)[1])
    assert data["@graph"][-1]["url"] == base + path
    for target in re.findall(r'(?:href|src)="(/[^"]*)"', html):
        assert (site / target.split("?")[0].lstrip("/")).exists(), target
    for module in ("worker.mjs", "player.mjs", "korntts.mjs", "korntts.wasm"):
        assert (site / module).is_file()
print(f"Both locales and metadata verified for {size:,} bytes.")
