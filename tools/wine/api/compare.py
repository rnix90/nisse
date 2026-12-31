#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What .NET Framework has and nisse's Wine Mono lacks (N-927s): whole libraries, types, and members of types that are there.

    members.exe NAMES.txt OUT.txt          (members.cs, built with csc) lists the public members of the libraries in NAMES.txt; run it on Windows and on nisse's Wine
    python compare.py names > NAMES.txt    the libraries of the .NET Framework of this Windows computer
    python compare.py WINDOWS.txt MONO.txt [LIBRARY...]    a table, and each missing name of the libraries that are asked for

Nothing of Microsoft's is read but the names that programs are built against. A name that only is not overridden counts as missing too; such are harmless.
"""
import collections
import re
import sys
from pathlib import Path


def names():
    root = Path(r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319")
    known = re.compile(r"(mscorlib|System|Microsoft\.(CSharp|VisualBasic|Build)|Presentation|WindowsBase|UIAutomation|WindowsFormsIntegration|ReachFramework|Accessibility|Custom)")
    return sorted({p.stem for f in (root, root / "WPF") for p in f.glob("*.dll") if known.match(p.stem)})


def load(path):
    out = collections.defaultdict(set)
    for line in open(path, encoding="utf-8-sig", errors="replace"):
        library, _, name = line.rstrip("\r\n").partition("\t")
        out[library].add(name)
    return out


def missing(windows, mono):
    """the types, and the members of the other types, whose name is nowhere in the type"""
    types = sorted(x for x in windows if "::" not in x and x not in mono)
    there = {x.split("(")[0] for x in mono}
    usual = ("ToString(", "Equals(", "GetHashCode(", "Finalize(", "Dispose(")
    return types, sorted(x for x in windows if "::" in x and x.split("::")[0] in mono and x.split("(")[0] not in there and not x.split("::")[1].startswith(usual))


def main(argv):
    if argv == ["names"]:
        print("\n".join(names()))
        return 0
    if len(argv) < 2:
        sys.exit(__doc__)
    windows, mono = load(argv[0]), load(argv[1])
    if len(argv) > 2:
        for library in argv[2:]:
            types, members = missing(windows[library], mono[library])
            print("\n".join([f"== {library}"] + [f"type {x}" for x in types] + [f"  {x}" for x in members]))
        return 0
    rows = []
    for library in windows:
        if "!not there" in windows[library]:
            continue
        gone = "!not there" in mono[library] or not mono[library]
        types, members = missing(windows[library], mono[library])
        if types or members:
            rows.append((len(types), len(members), library, "the whole library" if gone else ""))
    rows.sort(key=lambda r: (-(r[0] * 8 + r[1]), r[2]))
    for r in rows:
        print("%5d types %5d members  %s  %s" % r)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
