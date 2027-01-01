#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The record of the patches in nisse's own Wine and Proton (N-927k): where each came from, why it is there, which engine takes it.

    python tools/wine/patches.py check [FOLDER]          one line per problem, exit 1 when there is one
    python tools/wine/patches.py list ENGINE [FOLDER]    the file names for `wine` or `proton`, in the order they are applied

The rules are Bert's (2026-12-27, docs/superpowers/specs/2026-12-27-nisse-wine-design.md): only reviewed patches, and none that was made by looking inside Microsoft's files.
The search for words that show such a look is a net with holes: reading the patch is what counts, and `reviewed` says when that was done.
"""
import re
import sys
import tomllib
from pathlib import Path

FOLDER = Path(__file__).resolve().parents[2] / "packaging/rpm/nisse-wine-engine/patches"
FIELDS = ("origin", "author", "license", "why", "needed_by", "test", "engines", "reviewed")
ENGINES = ("wine", "proton")
# Wine is LGPL-2.1-or-later: these can go into it
LICENSES = ("LGPL-2.1-or-later", "MIT", "BSD-2-Clause", "BSD-3-Clause", "Zlib")
OUTSIDE = re.compile(r"https://\S+ [0-9a-f]{40} \S+")
INSIDE_LOOK = re.compile(r"\bRVA\b|disassembl|decompil|first instruction|\.pdb\b|\.(?:dll|exe)\+0x[0-9a-f]+", re.I)


def entries(folder):
    record = Path(folder) / "SOURCES.toml"
    return tomllib.loads(record.read_text(encoding="utf-8")).get("patch", []) if record.exists() else []


def problems(folder):
    """What is wrong with the record or the patches, one line each."""
    folder = Path(folder)
    out, known = [], []
    files = sorted(p.name for p in folder.glob("*.patch"))
    for e in entries(folder):
        name = e.get("file", "(an entry without a file)")
        if name in known:
            out.append(f"{name} is in SOURCES.toml twice")
            continue
        known.append(name)
        if name not in files:
            out.append(f"{name} is in SOURCES.toml and not in the folder")
            continue
        out += [f"{name}: {field} is missing" for field in FIELDS if not e.get(field)]
        if e.get("origin") and e["origin"] != "nisse" and not OUTSIDE.fullmatch(e["origin"]):
            out.append(f"{name}: origin is not 'nisse' or 'ADDRESS COMMIT PATH'")
        if e.get("license") and e["license"] not in LICENSES:
            out.append(f"{name}: {e['license']} cannot go into Wine")
        out += [f"{name}: there is no engine '{x}'" for x in e.get("engines") or [] if x not in ENGINES]
        out += [f"{name}: its test {x} is not in the repo" for x in re.findall(r"probes/(?:gaps/)?[\w.-]+\.c(?:pp)?", e.get("test") or "") if not (folder.parent / x).is_file()]
    for name in files:
        if name not in known:
            out.append(f"{name} has no entry in SOURCES.toml")
        for number, line in enumerate((folder / name).read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            if INSIDE_LOOK.search(line):
                out.append(f"{name}: line {number} reads like a look inside a Microsoft file")
    return out


def listed(folder, engine):
    return sorted(e["file"] for e in entries(folder) if engine in e["engines"])


def main(argv):
    if len(argv) in (1, 2) and argv[0] == "check":
        engine, folder = None, Path(argv[1]) if len(argv) == 2 else FOLDER
    elif len(argv) in (2, 3) and argv[0] == "list" and argv[1] in ENGINES:
        engine, folder = argv[1], Path(argv[2]) if len(argv) == 3 else FOLDER
    else:
        sys.exit(__doc__)
    found = problems(folder)
    for line in found:
        print("patches: " + line, file=sys.stderr)
    if found:
        sys.exit(1)
    if engine:
        for name in listed(folder, engine):
            print(name)
    else:
        print(f"PASS: {len(entries(folder))} patches, each with its record")


if __name__ == "__main__":
    main(sys.argv[1:])
