#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Whether every spec's version is the newest one built (out/rpmbuild): publishing would otherwise send the build before, without a word. Run in the build VM."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def wanted(spec):
    """(version, release) as the spec writes them, without the dist tag; None for a version that is a macro."""
    text = spec.read_text(errors="replace")
    version = re.search(r"^Version:\s*(\S+)", text, re.M).group(1)
    return (None if version.startswith("%") else version, re.search(r"^Release:\s*([^%\s]+)", text, re.M).group(1))


def stale(specs, built):
    """The packages of SPECS that BUILT (a set of (name, version, release)) does not have at the spec's version, one line each."""
    out = []
    for name, (version, release) in sorted(specs.items()):
        if not any(n == name and (version is None or v == version) and (r == release or r.startswith(release + ".")) for n, v, r in built):
            out.append(f"{name} {version or ''}-{release} is not built")
    return out


def main():
    files = [str(f) for f in ROOT.joinpath("out/rpmbuild/RPMS").rglob("*.rpm")]
    said = subprocess.run(["rpm", "-qp", "--nosignature", "--qf", "%{NAME}\t%{VERSION}\t%{RELEASE}\n", *files], check=True, text=True, capture_output=True).stdout
    problems = stale({s.stem: wanted(s) for s in ROOT.glob("packaging/rpm/*/*.spec")}, {tuple(line.split("\t")) for line in said.splitlines()})
    for p in problems:
        print("check_built: " + p, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
