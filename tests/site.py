"""Check the static publish directory, independent of the browser runtime."""
import hashlib
import json
import re
import struct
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
for language, path in [("en", ""), ("zh-Hans", "zh/")]:
    html = (site / path / "index.html").read_text()
    assert f'>{examples[language[:2]][0]}</textarea>' in html
    active = re.findall(r'data-example="(\w+)" aria-pressed="true"', html)
    assert active == [language[:2]]
    assert 'id="shuffle"' in html and 'mailto:korntts@ullrai.com' in html
    assert re.findall('name="voice" type="radio" value="(\\w+)" checked', html) == ["child"]
    css_version = hashlib.sha256((site / "style.css").read_bytes()).hexdigest()[:12]
    assert f'href="/style.css?v={css_version}"' in html
    assert html.count("<h1>") == 1 and f"{size:,}" in html and f"{size/1000:.1f} KB" in html
    assert f'<html lang="{language}">' in html
    assert f'rel="canonical" href="{base + path}"' in html
    assert set(re.findall('hreflang="[^"]+" href="(https://[^"]+)"', html)) == urls
    data = json.loads(re.search(r'<script type="application/ld\+json">(.*?)</script>', html)[1])
    assert data["@graph"][-1]["url"] == base + path
    for target in re.findall(r'(?:href|src)="(/[^"]*)"', html):
        assert (site / target.split("?")[0].lstrip("/")).exists(), target
    for module in ("worker.mjs", "korntts.mjs", "korntts.wasm"):
        assert (site / module).is_file()
print(f"Both locales and metadata verified for {size:,} bytes.")
