"""Compiles the Linux code of one program (window or engine) with Clang; takes only what changed.
usage: python linux/objects.py window|engine      linux/link.sh comes after it, and on Windows linux/headers.sh before it."""
import glob, hashlib, os, shlex, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
IR, OUT, SYS = (f"{ROOT}/.work/linux/{d}" for d in ("ir-" + sys.argv[1], "obj-" + sys.argv[1], "sysroot/include"))
HERE = sys.platform == "linux"  # on Linux itself, with its own Clang and headers
CLANG = os.environ.get("BLOOD_CC", "clang") if HERE else glob.glob(f"{ROOT}/.tools/llvm/*/bin/clang.exe")[0]
HEADERS = ["-fPIC"] + [x for d in ("", "/x86_64-linux-gnu", "/freetype2", "/harfbuzz", "/dbus-1.0") for x in ("-isystem", SYS + d)]
if HERE:
    HEADERS = ["-fPIC", "-isystem", f"{ROOT}/.work/linux/wgpu/include"] + shlex.split(subprocess.run(
        ["pkg-config", "--cflags", "freetype2", "harfbuzz", "dbus-1", "fontconfig"], capture_output=True, text=True).stdout)


def headers():
    """One sum for all of our own C headers: when one changes, all C parts are compiled again."""
    files = sorted(glob.glob(f"{IR}/native/**/*.h", recursive=True))
    return hashlib.md5(b"".join(open(f, "rb").read() for f in files)).hexdigest()


def parts():
    """Name, source and options of each part."""
    said = [line.rstrip("\n").split(": ", 1) for line in open(f"{IR}/MANIFEST.txt", encoding="utf-8") if ": " in line]
    flags = shlex.split(next(v for k, v in said if k == "cflags"))
    found = [(f[:-3], f, flags) for f in sorted(os.listdir(IR)) if f.endswith(".ll")]
    native, n, ours = [], 0, "-DOURS=" + headers()
    for key, value in said:
        if key == "native-cflags": native = shlex.split(value) + HEADERS + [ours]
        if key == "native-src":
            n += 1
            found.append((f"native-{n:03}", value.split()[0], native))
    return found


def compiled(part):
    """Whether the object is there, made now or before from the same source with the same options."""
    name, source, flags = part
    out, note = f"{OUT}/{name}.o", f"{OUT}/{name}.md5"
    with open(os.path.join(IR, source), "rb") as f: made_of = hashlib.md5(" ".join(flags).encode() + f.read()).hexdigest()
    if os.path.exists(out) and os.path.exists(note) and open(note).read() == made_of: return True
    if os.path.exists(out): os.remove(out)
    ran = subprocess.run([CLANG, *flags, "-c", source, "-o", out], cwd=IR, capture_output=True, text=True, errors="replace")
    if ran.returncode: print(f"{source}\n{ran.stderr[:2000]}", file=sys.stderr); return False
    with open(note, "w") as f: f.write(made_of)
    return True


def main():
    os.makedirs(OUT, exist_ok=True)
    todo = parts()
    names = {p[0] for p in todo}
    for old in os.listdir(OUT):
        if os.path.splitext(old)[0] not in names: os.remove(f"{OUT}/{old}")
    with ThreadPoolExecutor(int(os.environ.get("JOBS", os.cpu_count() if HERE else 12))) as pool: good = sum(pool.map(compiled, todo))
    print(f"{good} of {len(todo)} parts compiled")
    return good != len(todo)


if __name__ == "__main__": sys.exit(main())
