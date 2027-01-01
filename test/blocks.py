# Reads pictures of the engine out of shared memory, for tests in Node, which can't. Each line of input has two names
# and a number of bytes; the answer is how many of them differ, by how much at most, and how many are not white.
import mmap, sys

def block(name, size):
    if sys.platform == "win32": return mmap.mmap(-1, size, tagname="Local\\artery-" + name, access=mmap.ACCESS_READ)
    pid, number, _ = name.split("-")
    with open(f"/proc/{pid}/fd/{number}", "rb") as f: return mmap.mmap(f.fileno(), size, prot=mmap.PROT_READ)

for line in sys.stdin:
    a, b, size = line.split()
    with block(a, int(size)) as x, block(b, int(size)) as y: p, q = x[:], y[:]
    off = [abs(i - j) for i, j in zip(p, q) if i != j] if p != q else []
    print(len(off), max(off, default=0), len(p) - p.count(255), flush=True)
