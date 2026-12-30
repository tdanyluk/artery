"""Bar and line charts as SVG text for report.py. One colour scheme: Blood Browser and our window around it red, Chrome blue."""
from html import escape

RED, BLUE = "#d62839", "#257de0"
PLAIN = "Artery without videos"  # the same program in another state: same colour, dashed
COLOUR = {"Blood Browser": RED, "Artery": RED, "Artery with videos": RED, PLAIN: RED, "Chrome": BLUE}
DASH = ' stroke-dasharray="6 4"'
INK, DIM, GRID = "#191919", "#666666", "#e4e4e4"


def text(x, y, words, colour=INK, size=11, anchor="start", weight="normal"):
    return f'<text x="{x:.1f}" y="{y:.1f}" fill="{colour}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}">{escape(words)}</text>'


def bar(x, y, w, h, colour):
    """Square at the axis, round at the end of the value."""
    w, r = max(w, 2), min(4, max(w, 2) / 2)
    return f'<path d="M{x:.1f} {y:.1f}h{w - r:.1f}a{r} {r} 0 0 1 {r} {r}v{h - 2 * r:.1f}a{r} {r} 0 0 1 -{r} {r}h-{w - r:.1f}z" fill="{colour}"/>'


def bars(rows, names, show, width=700, left=150, thick=13):
    """Horizontal bars. `rows`: (label, {name: value}). Every bar carries its value."""
    top = max(v for _, r in rows for v in r.values())
    room, step = width - left - 80, len(names) * (thick + 2) + 12
    out = []
    for i, (label, r) in enumerate(rows):
        y = 6 + i * step
        out.append(text(left - 10, y + len(names) * (thick + 2) / 2 + 4, label, anchor="end"))
        for k, n in enumerate(names):
            if n not in r: continue
            w, at = r[n] / top * room, y + k * (thick + 2)
            out += [bar(left, at, w, thick, COLOUR[n]), text(left + max(w, 2) + 6, at + thick - 2.5, show(r[n]))]
    h = 6 + len(rows) * step
    axis = f'<line x1="{left}" y1="2" x2="{left}" y2="{h - 6}" stroke="#b5b5b5"/>'
    return f'<svg viewBox="0 0 {width} {h}" width="100%">{"".join(out)}{axis}</svg>'


def lines(series, labels, show, width=700, height=250, unit=""):
    """Lines over the same steps. `series`: {name: [values]}. Each line is named at its end."""
    left, right, low = 52, 175, 24
    top = max(v for s in series.values() for v in s)
    tick = next(t for t in (100, 200, 500, 1000, 2000, 5000) if top / t <= 5)
    high = (int(top / tick) + 1) * tick
    px = lambda i: left + i * (width - left - right) / (len(labels) - 1)
    py = lambda v: 10 + (1 - v / high) * (height - low - 10)
    out = []
    for v in range(0, high + 1, tick):
        out += [f'<line x1="{left}" y1="{py(v):.1f}" x2="{width - right}" y2="{py(v):.1f}" stroke="{GRID}"/>', text(left - 8, py(v) + 4, f"{v:,}", DIM, 10, "end")]
    out += [text(px(i), height - 6, l, DIM, 10, "middle") for i, l in enumerate(labels)]
    for n, s in series.items():
        pts = " ".join(f"{px(i):.1f},{py(v):.1f}" for i, v in enumerate(s))
        out.append(f'<polyline points="{pts}" fill="none" stroke="{COLOUR[n]}" stroke-width="2" stroke-linejoin="round"{DASH if n == PLAIN else ""}/>')
        out.append(f'<circle cx="{px(len(s) - 1):.1f}" cy="{py(s[-1]):.1f}" r="4" fill="{COLOUR[n]}" stroke="#fff" stroke-width="2"/>')
        out += [text(px(len(s) - 1) + 10, py(s[-1]) + 1, n, weight="600"), text(px(len(s) - 1) + 10, py(s[-1]) + 14, show(s[-1]) + unit, DIM)]
    return f'<svg viewBox="0 0 {width} {height}" width="100%">{"".join(out)}</svg>'


def legend(names):
    return '<p class="legend">' + "".join(f'<span><i style="background:{COLOUR[n]}"></i>{escape(n)}</span>' for n in names) + "</p>"
