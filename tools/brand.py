"""Render the repository banner and the sharing card with librsvg and Arial."""
import math
from pathlib import Path
import subprocess

icon = Path("assets/icon.svg").read_text().split("<path", 1)[1].split("</svg>")[0].strip()


def wave():
    for i in range(67):
        x = i / 66
        peaks = [(0.12, 0.07, .16), (.31, .059, .53), (.49, .073, .99),
                 (.63, .055, .35), (.74, .055, .72), (.89, .045, .27)]
        height = sum(h * math.exp(-((x - c) / w) ** 2) for c, w, h in peaks)
        height *= .92 + .11 * math.cos(i * 2.3)
        for j in range(-15, 16):
            r = min(3.4, max(0, (height * 16 + 1 - abs(j)) * 1.25))
            r = max(r, 1.8 if j == 0 else .48)
            yield f'<circle cx="{8*i}" cy="{8*j}" r="{r:.2f}"/>'


def render(height, name):
    mid = height // 2
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1200 {height}" width="1200" height="{height}" fill="#000000" font-family="Arial, sans-serif">
    <rect width="1200" height="{height}" fill="#ffffff"/>
    <g transform="translate(65 {mid-67}) scale(1.23)"><path {icon}</g>
    <text x="154" y="{mid+1}" font-size="85" letter-spacing="-4" font-weight="bold">KornTTS</text>
    <text x="70" y="{mid+62}" font-size="26" letter-spacing="-.55">Mandarin + English. 3 voices. Under 300 KB.</text>
    <g transform="translate(615 {mid})">{''.join(wave())}</g></svg>"""
    subprocess.run(["rsvg-convert", "-o", f"assets/{name}.png"], input=svg.encode(), check=True)


render(350, "banner")
render(630, "social")
