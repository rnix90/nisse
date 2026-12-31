#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Did a probe answer on nisse's Wine as it did on Windows? (N-927k, the probes of packaging/rpm/nisse-wine-engine)

    python tools/wine/same.py PROBE OUTPUT [FOLDER]    OUTPUT is what the probe printed on Wine; exit 1 when it differs

FOLDER/PROBE.windows is what it printed on Windows. Lines Windows did not say anything like are taken as Wine's own messages when they stand in between.
FOLDER/known-differences.txt holds the answers that are known to differ and may: "PROBE<tab>LINE OF WINE", with the reason in a # line above them. One that no longer
turns up is an error too, so the list stays true.
A picture is printed as lines between bars; a '?' in Windows' picture is an edge, where inside and outside are both right.
"""
import re
import sys
from pathlib import Path

FOLDER = Path(__file__).resolve().parents[2] / "packaging/rpm/nisse-wine-engine/probes"
PICTURE = re.compile(r"\|.*\|")
NOISE = re.compile(r"^(wine: |[0-9a-f]{4}:|err:|fixme:|warn:)")


def lines(path):
    text = Path(path).read_bytes().decode("utf-8", "replace").replace("\r", "")
    return [x for x in text.split("\n") if x]


def alike(windows, wine):
    if windows == wine:
        return True
    if not (PICTURE.fullmatch(windows) and PICTURE.fullmatch(wine) and len(windows) == len(wine)):
        return False
    return all(a == b or a == "?" for a, b in zip(windows, wine))


def differences(windows, wine):
    wine = [x for x in wine if not NOISE.search(x)]
    out = []
    for i in range(max(len(windows), len(wine))):
        a = windows[i] if i < len(windows) else "(nothing)"
        b = wine[i] if i < len(wine) else "(nothing)"
        if not alike(a, b):
            out.append((a, b))
    return out


def known(folder, probe):
    path = Path(folder) / "known-differences.txt"
    entries = [x.split("\t", 1) for x in lines(path) if not x.startswith("#")] if path.exists() else []
    return [x[1] for x in entries if x[0] == probe]


def main(argv):
    if len(argv) not in (2, 3):
        sys.exit(__doc__)
    probe = argv[0]
    folder = Path(argv[2]) if len(argv) == 3 else FOLDER
    record = folder / f"{probe}.windows"
    if not record.exists():  # a probe that may not run on a Windows computer: what follows from Windows' rules
        record = folder / f"{probe}.expected"
    windows = lines(record) if record.exists() else []
    if not windows:
        sys.exit(f"{probe}: nothing to compare with in {record}")
    found = differences(windows, lines(argv[1]))
    accepted = known(folder, probe)
    gone = [x for x in accepted if x not in [b for _, b in found]]
    count = len(found)
    found = [(a, b) for a, b in found if b not in accepted]
    count -= len(found)
    if gone and not found:
        print(f"{probe}: no longer differs in what known-differences.txt says:")
        print("\n".join(f"  {x}" for x in gone[:12]))
        sys.exit(1)
    if found:
        print(f"{probe}: differs from Windows")
        for a, b in found[:12]:
            print(f"  Windows: {a}\n  Wine:    {b}")
        sys.exit(1)
    print(f"{probe}: same as Windows ({len(windows)} lines" + (f", {count} known difference{'s' * (count > 1)}" if count else "") + ")")


if __name__ == "__main__":
    main(sys.argv[1:])
