# SPDX-License-Identifier: GPL-2.0-or-later
"""The branding sweep report of N-516c: every user-visible place in an image that says KDE, Plasma, Fedora or Konsole.

Reads a root filesystem (the mounted ISO image, or a folder shaped like one) and lists, from what a person can see:
  - desktop entries (Name, GenericName, Comment, Keywords): menu entries and their descriptions;
  - the system's own identity files (os-release, issue, kcm-about-distrorc, lsb-release);
  - AppStream metadata names and summaries (Discover, About pages).
Each hit gets a suggested verdict, which Bert changes: `change` (reads as the distro's own identity), `keep` (the real upstream product's name, such as
KDE Connect or Konsole), or `credit` (a licence, a credit or an attribution, which stays). The report is Markdown for docs/.

    python tools/spike/branding_sweep.py ROOT > report.md
"""
import configparser
import re
import sys
from pathlib import Path

WORDS = re.compile(r"\b(KDE|Plasma|Fedora|Konsole|Konqueror|Kirigami|Dolphin|Kate|Okular|Gwenview|Discover)\b", re.I)
# the words that name the identity of the system rather than an app: these are the ones that read as "this OS is Fedora/KDE"
IDENTITY = re.compile(r"\b(Fedora|Fedora Linux|KDE Plasma|Plasma Desktop|KDE Desktop)\b", re.I)
# web addresses that name another distro or project: shown in About pages and by `os-release` readers
URLS = re.compile(r"fedoraproject\.org|kde\.org|redhat\.com|fedoramagazine", re.I)
CREDIT = re.compile(r"(licen[cs]e|copyright|credit|contribut|trademark|powered by|based on|built on|derived from)", re.I)
# an upstream app whose product name is its own (kept: it names the program, not the distro)
UPSTREAM_APPS = re.compile(r"\b(KDE Connect|KDE Partition Manager|KDE Wallet|KWallet|Konsole|Dolphin|Kate|Okular|Gwenview|Discover|Kleopatra|Kirigami|KDE ISO Image Writer)\b", re.I)
FIELDS = ("Name", "GenericName", "Comment", "Keywords")


def verdict(text, source):
    """A first suggestion for one hit; Bert has the last word."""
    if CREDIT.search(text) or "licen" in source.lower():
        return "credit"
    if UPSTREAM_APPS.search(text) and not IDENTITY.search(text):
        return "keep"
    if IDENTITY.search(text) or URLS.search(text):
        return "change"
    return "keep"


def desktop_hits(root):
    for path in sorted((root / "usr/share/applications").glob("*.desktop")):
        cp = configparser.RawConfigParser(strict=False, interpolation=None)
        cp.optionxform = str
        try:
            cp.read(path, encoding="utf-8")
        except (configparser.Error, UnicodeDecodeError):
            continue
        if "Desktop Entry" not in cp:
            continue
        entry = cp["Desktop Entry"]
        if entry.get("NoDisplay", "false").lower() == "true" or entry.get("Hidden", "false").lower() == "true":
            continue
        for field in FIELDS:
            value = entry.get(field, "")
            if value and WORDS.search(value):
                yield (f"menu entry {path.name}", field, value)


def identity_hits(root):
    for rel in ("usr/lib/os-release", "etc/issue", "etc/issue.net", "etc/lsb-release", "etc/xdg/kcm-about-distrorc", "usr/lib/issue"):
        path = root / rel
        if not path.is_file():
            continue
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if (WORDS.search(line) or URLS.search(line)) and not line.startswith("#"):
                yield (f"identity file /{rel}", "line", line.strip())


def appstream_hits(root):
    seen = 0
    for path in sorted((root / "usr/share/metainfo").glob("*.xml")):
        text = path.read_text(encoding="utf-8", errors="replace")
        for tag in ("name", "summary"):
            for m in re.finditer(rf"<{tag}>([^<]+)</{tag}>", text):
                value = m.group(1)
                if WORDS.search(value):
                    yield (f"appstream {path.name}", tag, value)
                    seen += 1
        if seen > 4000:
            return


def sweep(root):
    root = Path(root)
    rows = []
    for source, field, text in [*identity_hits(root), *desktop_hits(root), *appstream_hits(root)]:
        rows.append((source, field, text, verdict(text, source)))
    return rows


def render(rows):
    out = ["# Branding sweep report (N-516c)", "",
           "Every user-visible place in the image that says KDE, Plasma, Fedora, Konsole and the other upstream product names, with a suggested",
           "verdict. Bert marks each one: **change** (it reads as the distro's own identity), **keep** (the real upstream program's name) or",
           "**credit** (a licence or attribution, which stays). Taken from the built image; the suggestions are only a first pass.", ""]
    counts = {}
    for r in rows:
        counts[r[3]] = counts.get(r[3], 0) + 1
    out.append("Totals: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())) + f" ({len(rows)} places).")
    out.append("")
    for kind in ("change", "credit", "keep"):
        part = [r for r in rows if r[3] == kind]
        if not part:
            continue
        out += [f"## Suggested: {kind} ({len(part)})", "", "| Where | Field | Text |", "|---|---|---|"]
        for source, field, text, _ in part:
            safe = text.replace("|", "/")
            out.append(f"| {source} | {field} | {safe} |")
        out.append("")
    return "\n".join(out) + "\n"


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    sys.stdout.write(render(sweep(argv[1])))


if __name__ == "__main__":
    main(sys.argv)
