"""Makes adverts/list.txt, which the engine reads, from EasyList. What the parts mean: engine/pkg/net/blocking.blood.

    curl -o easylist.txt https://easylist.to/easylist/easylist.txt
    python adverts/make.py easylist.txt
"""
import re
import sys
from collections import Counter
from pathlib import Path

KINDS = {"script": 1, "image": 2, "stylesheet": 4, "subdocument": 8, "xmlhttprequest": 16, "media": 32,
         "font": 64, "websocket": 128, "other": 256, "ping": 256, "object": 256}
ALL = 511
# These are about whole pages and new windows, which are not blocked.
PAGES = {"popup", "document"}
HIDING = {"generichide", "elemhide", "ghide", "ehide"}
SIMPLE_HOST = re.compile(r"\|\|([a-z0-9.-]+)\^")
# A rule that has something after its last $ that looks like options.
OPTIONS = re.compile(r"^(.*)\$(~?[a-z][a-z0-9-]*(?:=[^,]*)?(?:,~?[a-z][a-z0-9-]*(?:=[^,]*)?)*)$")


def word_of(pattern):
    """The longest whole word of a pattern. An address without it can't fit, so rules are found by it."""
    text = pattern
    left, right = text.startswith("|"), text.endswith("|")
    text = text.strip("|")
    best = ""
    for m in re.finditer(r"[a-z0-9%]+", text):
        begins = m.start() > 0 and text[m.start() - 1] != "*" or m.start() == 0 and left
        ends = m.end() < len(text) and text[m.end()] != "*" or m.end() == len(text) and right
        if begins and ends and len(m.group()) > len(best):
            best = m.group()
    return best or "-"


def read_options(text):
    """Kinds, party, sites and whether it only switches hiding off. None when the engine can't follow the rule."""
    yes, no, party, sites, hiding, pages = 0, 0, 0, "-", False, False
    for o in text.split(",") if text else []:
        name, _, value = o.partition("=")
        if name.lstrip("~") in KINDS:
            if name[0] == "~": no |= KINDS[name[1:]]
            else: yes |= KINDS[name]
        elif name in ("third-party", "~third-party"): party = 2 if name[0] == "~" else 1
        elif name == "domain": sites = value.lower()
        elif name in HIDING: hiding = True
        elif name in PAGES: pages = True
        else: return None
    if pages and not yes: return None
    return (yes or ALL) & ~no, party, sites, hiding


class List:
    def __init__(self):
        self.hosts, self.rules, self.plain, self.hide, self.sites = set(), [], set(), [], []
        self.left = Counter()

    def request_rule(self, line):
        allow = line.startswith("@@")
        rule = line[2:] if allow else line
        m = OPTIONS.match(rule)
        pattern, options = (m.group(1), m.group(2)) if m else (rule, "")
        if len(pattern) > 1 and pattern[0] == "/" == pattern[-1]: self.left["regular expression"] += 1; return
        found = read_options(options)
        if not found or " " in pattern or not pattern.isascii(): self.left["other option"] += 1; return
        kinds, party, sites, hiding = found
        pattern = pattern.lower()
        host = SIMPLE_HOST.fullmatch(pattern)
        if hiding:
            if allow and host: self.plain.add(host.group(1))
            else: self.left["hiding on part of a site"] += 1
        elif host and not options and not allow: self.hosts.add(host.group(1))
        else: self.rules.append(f"{'a' if allow else 'b'} {kinds} {party} {word_of(pattern)} {sites} {pattern}")

    def hide_rule(self, sites, kind, selector):
        if kind not in ("##", "#@#") or "{" in selector or "}" in selector: self.left["hiding by script"] += 1; return
        if kind == "##" and not sites: self.hide.append(selector)
        else: self.sites.append(f"{'@' if kind == '#@#' else ''}{sites.lower()}\t{selector}")

    def add(self, line):
        if not line or line[0] in "![": return
        m = re.search(r"#[@?$%]?\$?#", line)
        if m: self.hide_rule(line[:m.start()], m.group(), line[m.end():])
        else: self.request_rule(line)

    def text(self, version):
        parts = [
            f"! Adverts that Artery blocks. Made by adverts/make.py from EasyList {version}, and changed in form only.",
            "! EasyList is by The EasyList authors, https://easylist.to/, under CC BY-SA 3.0, and so is this file.",
            "== hosts", " ".join(sorted(self.hosts)), "== rules", *self.rules, "== plain", " ".join(sorted(self.plain)),
            "== hide", *self.hide, "== sites", *self.sites, "== end", ""]
        return "\n".join(parts)


def main():
    source = Path(sys.argv[1]).read_text(encoding="utf-8")
    found = List()
    for line in source.splitlines(): found.add(line.strip())
    version = re.search(r"^! Version: (\S+)", source, re.M)
    out = Path(__file__).parent / "list.txt"
    out.write_text(found.text(version.group(1) if version else ""), encoding="utf-8", newline="\n")
    print(f"{len(found.hosts)} hosts, {len(found.rules)} rules, {len(found.hide)} + {len(found.sites)} to hide, {out.stat().st_size} bytes")
    print("left out:", dict(found.left))


main()
