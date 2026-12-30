"""Draws .work/tenpages.csv, which test/tenpages.ps1 writes, as a line chart. usage: memory_chart.py IN.csv OUT.png"""
import csv, sys
from PIL import Image, ImageDraw, ImageFont
INK, SOFT, GRID, COLORS = "#191919", "#666666", "#e7e7e7", {"Artery": "#f47230", "Chrome": "#257de0"}
NAMES = {"google": "Google", "youtube": "YouTube", "wikipedia": "Wikipedia", "reddit": "Reddit", "amazon": "Amazon", "github": "GitHub", "bbc": "BBC", "cnn": "CNN", "ebay": "eBay", "telex": "Telex", "rest": "At rest"}
S, W, H, L, R, T, B = 2, 1040, 560, 60, 190, 104, 76

rows = list(csv.DictReader(open(sys.argv[1], encoding="utf-8-sig")))
data = {b: [int(r["reserved_mb"]) / 1024 for r in rows if r["browser"] == b] for b in COLORS}
sites = [next(n for k, n in NAMES.items() if k in r["site"]) for r in rows if r["browser"] == "Chrome"]
top = int(max(map(max, data.values()))) + 1
image = Image.new("RGB", (W * S, H * S), "#ffffff"); draw = ImageDraw.Draw(image)
font = lambda size, bold=False: ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf", size * S)
def text(x, y, s, size=13, fill=SOFT, anchor="lm", bold=False): draw.text((x * S, y * S), s, font=font(size, bold), fill=fill, anchor=anchor)
px = lambda i: L + 14 + i * (W - L - R - 14) / (len(sites) - 1)
py = lambda gb: H - B - gb * (H - T - B) / top

text(L - 36, 28, f"Memory with {len(sites) - 1} popular sites in {len(sites) - 1} tabs", 20, INK, bold=True)
text(L - 36, 56, "GB reserved by all of the browser's processes, after opening each site in a new tab. Windows, 1200 x 800 window.")
for gb in range(top + 1):
    draw.line([(L * S, py(gb) * S), ((W - R + 14) * S, py(gb) * S)], fill=GRID, width=S); text(L - 10, py(gb), str(gb), anchor="rm")
for i, name in enumerate(sites):
    text(px(i), H - B + 20, name, 12, anchor="mm")
    if i < len(sites) - 1: text(px(i), H - B + 38, str(i + 1), 12, anchor="mm")
text(L - 10, H - B + 38, "Tabs", 12, anchor="rm")
for browser, values in data.items():
    points = [(px(i) * S, py(v) * S) for i, v in enumerate(values)]
    draw.line(points, fill=COLORS[browser], width=2 * S, joint="curve")
    for x, y in points: draw.ellipse([x - 5 * S, y - 5 * S, x + 5 * S, y + 5 * S], fill=COLORS[browser], outline="#ffffff", width=S)
    text(px(len(values) - 1) + 16, py(values[-1]) - 9, browser, 14, INK, bold=True)
    text(px(len(values) - 1) + 16, py(values[-1]) + 10, f"{values[-1]:.1f} GB", 14)
image.save(sys.argv[2])
