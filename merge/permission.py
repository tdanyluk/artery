"""Take the AWS-LC permission out of the original engine files before a merge, and put it back after.

Blood makes every function list the C code it can reach, so `awstls.Native` stands in hundreds of original
signatures. Without it those lines are the original ones again and merge by themselves.

    python merge/permission.py off            before the merge; commit first
    python merge/permission.py on COMMIT      after it; COMMIT is the one from before `off`

Functions that the newer engine brings aren't in that commit. `blood check` names those that need the permission.
"""
import difflib
import re
import subprocess
import sys

NAME = "awstls.Native"
OWN = "engine/pkg/awstls/"


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout.decode("utf-8")


def files(ref):
    """The files that name the permission, in a commit or, without one, as they are now."""
    lines = git("grep", "-l", NAME, *([ref] if ref else []), "--", "engine/pkg/*.blood").split()
    names = [line.split(":", 1)[1] if ref else line for line in lines]
    return [name for name in names if not name.startswith(OWN)]


def bare(line):
    for text in (", " + NAME, NAME + ", ", " needs { " + NAME + " }"):
        line = line.replace(text, "")
    return line


def read(name):
    with open(name, encoding="utf-8", newline="") as f:
        return f.read()


def write(name, text):
    with open(name, "w", encoding="utf-8", newline="") as f:
        f.write(text)


def off():
    count = 0
    for name in files(None):
        lines = read(name).split("\n")
        new = [bare(line) for line in lines]
        count += sum(a != b for a, b in zip(lines, new))
        write(name, "\n".join(new))
    print(count, "lines are the original ones again")


def on(ref):
    count = 0
    for name in files(ref):
        try:
            now = read(name).split("\n")
        except FileNotFoundError:
            print("gone:", name)
            continue
        old = git("show", f"{ref}:{name}").split("\n")
        match = difflib.SequenceMatcher(None, [bare(line) for line in old], [bare(line) for line in now], autojunk=False)
        for a, b, size in match.get_matching_blocks():
            for k in range(size):
                if NAME in old[a + k] and now[b + k] != old[a + k]:
                    now[b + k] = old[a + k]
                    count += 1
        write(name, "\n".join(now))
    print(count, "lines have the permission again")


if __name__ == "__main__":
    if sys.argv[1:] == ["off"]:
        off()
    elif len(sys.argv) == 3 and sys.argv[1] == "on" and re.fullmatch(r"[\w./~^-]+", sys.argv[2]):
        on(sys.argv[2])
    else:
        sys.exit(__doc__)
