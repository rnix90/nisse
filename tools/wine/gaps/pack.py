# SPDX-License-Identifier: GPL-2.0-or-later
"""Make a joined patch of the gap fill (N-927u) a numbered patch of nisse-wine-engine, with its tests and its record.

  python pack.py FILE.toml     one [[patch]] for each: number, task, file, subject, text, why, tests = ["T", ...], left = ["NAME", ...]

The tests are the frozen ones: probes/gaps/T.c, with the answers of Windows in T.64 and, where they differ, T.32. Names in `left` are functions
that are not done; their lines are not compared (T.left). `left_T = [...]` is the list of one test alone. `main = "BASE..HEAD"` at the top of the file
names the commits of ~/gaps/main that the patches come from: nothing is written when the patches together do not say the same as these commits, because
main is what was tested."""
import collections, datetime, os, sys, tomllib
from pathlib import Path
import gap

ENGINE = Path(__file__).resolve().parents[3] / "packaging/rpm/nisse-wine-engine"
HEAD = "From: Bert <266182601+rnix90@users.noreply.github.com>\nSubject: {subject}\n\n{text}\n\nTest: {test}\n---\n"


def changes(diff):
    """what a diff changes: for each file how often a line is added (above 0) or removed (below 0)"""
    d = {}; f = None
    for l in diff.decode("utf-8", "replace").splitlines():
        if l.startswith("diff --git "): f = d.setdefault(l.split(" b/", 1)[1], collections.Counter()); head = True
        elif f is None: continue
        elif l.startswith("@@"): head = False
        elif not head and l[:1] in ("+", "-"): f[l[1:]] += 1 if l[0] == "+" else -1
    return d


def differ(diffs, main):
    """the files in which the patches together say something else than the commits of main"""
    have = collections.defaultdict(collections.Counter)
    for x in diffs:
        for f, c in changes(x).items(): have[f].update(c)
    want = changes(main); clean = lambda c: {k: v for k, v in (c or {}).items() if v}
    return sorted(f for f in set(have) | set(want) if clean(have.get(f)) != clean(want.get(f)))


def put(p, s): p.parent.mkdir(exist_ok=True); p.write_bytes(s if isinstance(s, bytes) else s.encode("ascii"))


def probe(t, left):
    d = Path(gap.FROZEN) / t; to = ENGINE / "probes/gaps"; a, b = ((d / f"{x}.win").read_bytes().replace(b"\r\n", b"\n") for x in ("64", "32"))
    put(to / f"{t}.c", (d / f"{t}.c").read_bytes().replace(b"\r\n", b"\n")); put(to / f"{t}.64", a)
    if b != a: put(to / f"{t}.32", b)
    if left: put(to / f"{t}.left", "\n".join(left) + "\n")
    libs = (d / "libs").read_text().split() if (d / "libs").exists() else []
    if libs: put(to / f"{t}.libs", " ".join(libs) + "\n")


def main(f):
    record = ENGINE / "patches/SOURCES.toml"; s = record.read_bytes().decode().rstrip("\n") + "\n"
    pack = tomllib.loads(Path(f).read_text(encoding="utf-8")); diffs = {}
    for e in pack["patch"]:
        rc, diffs[e["task"]], err = gap.ssh(f"cat ~/gaps/patches/{e['task']}.diff"); assert not rc and diffs[e["task"]], err
    rc, main_diff, err = gap.ssh(f"cd ~/gaps/main/tree/wine && git diff --binary {pack['main']}"); assert not rc and main_diff, err
    if bad := differ(diffs.values(), main_diff): sys.exit("not what was tested, the patches differ from main in: " + ", ".join(bad))
    for e in pack["patch"]:
        name = f"{e['number']:04d}-{e['file']}.patch"; assert name not in s, name
        diff = diffs[e["task"]]
        for t in e["tests"]: probe(t, e.get("left_" + t, e.get("left", [])))
        test = ", ".join(f"probes/gaps/{t}.c" for t in e["tests"])
        put(ENGINE / "patches" / name, HEAD.format(subject=e["subject"], text=e["text"].strip(), test=test + ", with the answers of Windows.").encode() + diff)
        s += f'\n[[patch]]\nfile = "{name}"\norigin = "nisse"\nauthor = "nisse"\nlicense = "LGPL-2.1-or-later"\nwhy = "{e["why"]}"\nneeded_by = "programs of the gap fill (N-927u)"\ntest = "{test}"\nengines = ["wine", "proton"]\nreviewed = "{datetime.date.today()}"\n'
        print(name)
    record.write_bytes(s.encode())


if __name__ == "__main__":
    if len(sys.argv) != 2: sys.exit(__doc__)
    main(sys.argv[1])
