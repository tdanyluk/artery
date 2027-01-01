"""Puts the results of times.mjs, windows.mjs and tenpages.ps1 in one PDF with charts. Chrome prints it; nothing else is needed.
usage: python test/report.py out.pdf   (reads .work/times.csv, windows.json, ten-new.csv, ten-novideo.csv)"""
import csv, json, os, shutil, statistics, subprocess, sys, tempfile
from report_charts import bars, legend, lines

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "..", ".work")
CHROME = r"C:\Program Files\Google\Chrome\Application\chrome.exe"
ENGINES = ["Blood Browser", "Chrome"]
WINDOWS = ["Artery", "Chrome"]
NAME = {"ours": "Blood Browser", "Chrome": "Chrome"}
SETS = [("small-on", "Small pages, scripts on"), ("small-off", "Small pages, scripts off"), ("big-off", "Big pages, scripts off"), ("big-on", "Big pages, scripts on")]


def read_csv(name):
    with open(os.path.join(WORK, name), encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f.read().replace("Artery", "Artery").splitlines()))  # its name when this was measured


# The last run of a measure counts.
TIMES = {(r["pages"], r["photos"], r["measure"], r["part"], NAME[r["browser"]]): float(r["median"]) for r in read_csv("times.csv")}


def pair(pages, photos, measure, part="everything"):
    return {n: TIMES[pages, photos, measure, part, n] for n in ENGINES if (pages, photos, measure, part, n) in TIMES}


def ms(v): return f"{v / 1000:.1f} s" if v >= 1000 else f"{v:.0f} ms"
def rate(v): return f"{v:.0f}" if v >= 10 else f"{v:.1f}"
def mb(v): return f"{v:,.0f} MB"
def short(site): return site.replace("www.", "").replace("edition.", "").split("/")[0].replace("en.", "")


def speed_panels():
    out = []
    for key, title in SETS:
        rows = [(f"photos {p}", pair(key, p, "HTML from both, 8 at once")) for p in ("off", "on")]
        out.append(f"<div><h4>{title}</h4>{bars(rows, ENGINES, rate, 340, 66)}</div>")
    return f'<div class="grid">{"".join(out)}</div>'


def memory_panels():
    out = []
    for part, title in (("everything", "The whole browser"), ("only the engine", "Only what draws the pages")):
        rows = [(t.replace(" pages", ""), pair(k, "on", "Highest memory", part)) for k, t in SETS]
        out.append(f"<div><h4>{title}</h4>{bars(rows, ENGINES, mb, 340, 104)}</div>")
    return f'<div class="grid">{"".join(out)}</div>'


def site_rows(pages, photos):
    sites = [m[len("picture of "):] for (p, f, m, _, n) in TIMES if p == pages and f == photos and m.startswith("picture of ") and n == "Chrome"]
    return [(short(s), pair(pages, photos, "picture of " + s)) for s in sites]


def window_rows():
    with open(os.path.join(WORK, "windows.json"), encoding="utf-8") as f:
        return [(short(r["site"]), {"Artery": statistics.median(r["ours"]), "Chrome": statistics.median(r["chrome"])}) for r in json.load(f) if max(r["ours"]) < 15000]


def tabs():
    new, plain = read_csv("ten-new.csv"), read_csv("ten-novideo.csv")
    return {"Artery with videos": [r for r in new if r["browser"] == "Artery"], "Artery without videos": plain, "Chrome": [r for r in new if r["browser"] == "Chrome"]}


def table(head, rows):
    cells = lambda tag, r: "".join(f"<{tag}>{c}</{tag}>" for c in r)
    return f"<table><thead><tr>{cells('th', head)}</tr></thead><tbody>{''.join(f'<tr>{cells(chr(116) + chr(100), r)}</tr>' for r in rows)}</tbody></table>"


def all_numbers():
    rows, show = [], {"HTML from both, 8 at once": ("Pages a second", rate), "Picture, median page": ("Picture of a page", ms), "Highest memory": ("Highest memory", mb), "Processor time": ("Processor time", lambda v: f"{v:.1f} s")}
    for key, title in SETS:
        for p in ("off", "on"):
            for m, (name, f) in show.items():
                a = pair(key, p, m)
                rows.append([title, p, name, f(a["Blood Browser"]), f(a["Chrome"])])
    return table(["Pages", "Photos", "Measure", "Blood Browser", "Chrome"], rows)


def tab_table(t):
    last = {n: r[-1] for n, r in t.items()}
    return table(["Ten tabs at rest", *last], [[title, *(mb(float(r[k])) for r in last.values())] for title, k in (("Everything together", "reserved_mb"), ("Only what draws the pages", "engine_mb"), ("The window itself", "window_mb"))])


def fill(template):
    t = tabs()
    with open(os.path.join(HERE, "report_words.json"), encoding="utf-8") as f: words = json.load(f)
    parts = {
        **words,
        "start": bars([("Start to picture", pair("start", "", "From start to picture, small page"))], ENGINES, ms),
        "speed": speed_panels(), "memory": memory_panels(), "legend": legend(ENGINES), "legendwindows": legend(WINDOWS),
        "sites": bars(site_rows("big-on", "on"), ENGINES, ms), "windows": bars(window_rows(), WINDOWS, ms),
        "tabs": lines({n: [float(r["reserved_mb"]) for r in rows] for n, rows in t.items()}, [str(i) for i in range(1, 11)] + ["at rest"], lambda v: f"{v:,.0f}", unit=" MB"),
        "tabtable": tab_table(t), "all": all_numbers(),
    }
    for k, v in parts.items(): template = template.replace("{{" + k + "}}", v)
    return template


def main(out):
    with open(os.path.join(HERE, "report.html"), encoding="utf-8") as f: page = fill(f.read())
    folder = tempfile.mkdtemp(prefix="artery-report-")
    source = os.path.join(folder, "report.html")
    with open(source, "w", encoding="utf-8") as f: f.write(page)
    subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--no-first-run", f"--user-data-dir={folder}\\p", "--no-pdf-header-footer", f"--print-to-pdf={os.path.abspath(out)}", source], check=True, capture_output=True, timeout=60)
    shutil.rmtree(folder, ignore_errors=True)
    print(out, os.path.getsize(out) // 1024, "KB")


if __name__ == "__main__": main(sys.argv[1])
