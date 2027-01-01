"""Makes the icon's other forms from artery.svg and artery.png: app/icon.ico, and app/logo.blood, which draws it in the window.
usage: python icon/make.py"""
import os, re
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, "..", "app")
LEFT, TOP, SIDE = 309, 159, 324  # the viewBox
STEPS = {"artery": 3, "water": 4}  # lines for each curve; the window draws 128 triangles at most


def outline(path, steps):
    """The corners of a path of M, C and Z, with each curve cut into lines. 0 to 1000 in both directions."""
    n = [float(x) for x in re.findall(r"-?[\d.]+", path)]
    at = list(zip(n[::2], n[1::2])); points = [at[0]]
    for i in range(1, len(at), 3):
        a, (b, c, d) = points[-1] if i == 1 else at[i - 1], at[i:i + 3]
        for k in range(1, steps + 1):
            t = k / steps; u = 1 - t
            points.append(tuple(u**3 * a[j] + 3 * u * u * t * b[j] + 3 * u * t * t * c[j] + t**3 * d[j] for j in (0, 1)))
    return [((x - LEFT) / SIDE * 1000, (y - TOP) / SIDE * 1000) for x, y in points[:-1]]


def cross(a, b, c): return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def triangles(points):
    """Cuts a shape without holes into triangles, the fattest ear first, as thin ones look ragged."""
    p = points if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])) > 0 else points[::-1]
    out = []
    while len(p) > 3:
        ears = []
        for i in range(len(p)):
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            if cross(a, b, c) <= 0 or any(q not in (a, b, c) and cross(a, b, q) >= 0 and cross(b, c, q) >= 0 and cross(c, a, q) >= 0 for q in p): continue
            ears.append((cross(a, b, c) / max((a[k] - b[k])**2 + (a[1 - k] - b[1 - k])**2 for a, b, k in ((a, b, 0), (b, c, 0), (c, a, 0))), i))
        i = max(ears)[1]
        out.append((p[i - 1], p[i], p[(i + 1) % len(p)])); p = p[:i] + p[i + 1:]
    return out + [tuple(p)]


def sharp(cut):
    """For each triangle the ui library's TRI_SHARP flags: the edges that it shares with another one. Smoothed, they would show as lines."""
    edges = [[frozenset((t[i], t[(i + 1) % 3])) for i in range(3)] for t in cut]
    every = [e for three in edges for e in three]
    return [sum(flag for e, flag in zip(three, (8, 16, 32)) if every.count(e) > 1) for three in edges]


def logo():
    svg = open(os.path.join(HERE, "artery.svg"), encoding="utf-8").read()
    parts = {}
    for name, steps in STEPS.items():
        cut = triangles(outline(re.search(rf'url\(#{name}\)" d="([^"]+)"', svg)[1], steps))
        each = ["(" + ", ".join(f"{v:.1f}" for p in t for v in p) + f", {flags}u32)" for t, flags in zip(cut, sharp(cut))]
        rows = [", ".join(each[i:i + 3]) for i in range(0, len(each), 3)]
        parts[name] = "\n".join("        " + r for r in rows)
    print({k: v.count("(") for k, v in parts.items()})
    return TEXT.replace("ARTERY", parts["artery"]).replace("WATER", parts["water"])


TEXT = '''/// The icon, drawn in the window. Written by icon/make.py from icon/artery.svg: change that one instead.
namespace artery

fn artery_tris() -> Vec<(f32, f32, f32, f32, f32, f32, u32)> {
    [
ARTERY
    ]
}

fn water_tris() -> Vec<(f32, f32, f32, f32, f32, f32, u32)> {
    [
WATER
    ]
}
'''


def small(image, side):
    """Without most of its empty edge, so that it isn't tiny where it's small anyway."""
    l, t, r, b = image.getbbox(); wide = max(r - l, b - t) * 1.04
    x, y = (l + r - wide) / 2, (t + b - wide) / 2
    return image.transform((512, 512), Image.AFFINE, (wide / 512, 0, x, 0, wide / 512, y), Image.BICUBIC).resize((side, side), Image.LANCZOS)


if __name__ == "__main__":
    picture = Image.open(os.path.join(HERE, "artery.png")).convert("RGBA")
    print("transparent corner:", picture.getpixel((2, 2)))
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    small(picture, 256).save(os.path.join(APP, "icon.ico"), sizes=[(s, s) for s in sizes], append_images=[small(picture, s) for s in sizes[:-1]])
    with open(os.path.join(APP, "logo.blood"), "w", encoding="utf-8", newline="\n") as f: f.write(logo())
