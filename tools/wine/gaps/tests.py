#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tests.py WINE [NAME...]: run the tests of the gap fill (probes/gaps, N-927u) on a Wine, as 64-bit and 32-bit programs; each must answer as Windows did.

With PROBE_DXVK=FOLDER (/usr/share/nisse/wine/dxvk) they draw with nisse's DXVK; that needs a Vulkan driver.

WINE is the program to start (bin/wine of a package, or wine of a build folder). Needs mingw64-gcc, mingw32-gcc and a display (xvfb-run will do)."""
import difflib, os, shutil, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from gap import without

TESTS = Path(__file__).resolve().parents[3] / "packaging/rpm/nisse-wine-engine/probes/gaps"
CC = {"64": "x86_64-w64-mingw32-gcc", "32": "i686-w64-mingw32-gcc"}


def lines(p): return p.read_text(encoding="utf-8", errors="replace").splitlines() if p.exists() else []


def one(wine, work, env, t, bits):
    exe = Path(work) / bits / f"{t}.exe"; libs = " ".join(lines(TESTS / f"{t}.libs")).split(); left = lines(TESTS / f"{t}.left")
    want = lines(TESTS / f"{t}.32") if bits == "32" and (TESTS / f"{t}.32").exists() else lines(TESTS / f"{t}.64")
    c = subprocess.run([CC[bits], "-w", "-O1", str(TESTS / f"{t}.c"), "-o", str(exe), *libs], capture_output=True, text=True)
    if c.returncode: return t, bits, ["does not build: " + c.stderr[:300]]
    d = Path(work) / f"d_{t}_{bits}"; d.mkdir()
    try: r = subprocess.run([wine, str(exe)], cwd=d, env=dict(env, GAP_LEFT="," + ",".join(left) + ","), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=120)
    except subprocess.TimeoutExpired: return t, bits, ["did not end"]
    got = r.stdout.decode("utf-8", "replace").replace("\r\n", "\n").splitlines()
    return t, bits, list(difflib.unified_diff(without(want, left), without(got, left), "Windows", "Wine", lineterm="", n=0)) + ([f"ended with {r.returncode}"] if r.returncode else [])


def main(a):
    wine = str(Path(a[0]).resolve()); names = a[1:] or sorted(p.stem for p in TESTS.glob("*.c")); bad = 0
    with tempfile.TemporaryDirectory(dir=Path.home(), ignore_cleanup_errors=True) as work:
        env = dict(os.environ, WINEPREFIX=f"{work}/prefix", WINEDEBUG="-all", WINEDLLOVERRIDES="mshtml=;mscoree=d;winemenubuilder.exe=d", DXVK_LOG_LEVEL="none")
        for b in CC: (Path(work) / b).mkdir()
        subprocess.run([wine, "wineboot", "-i"], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
        if dxvk := os.environ.get("PROBE_DXVK"):
            for b, f in (("64", "x86_64-windows"), ("32", "i386-windows")):
                for dll in ("d3d11.dll", "dxgi.dll"): shutil.copy(Path(dxvk) / f / dll, Path(work) / b)
            env["WINEDLLOVERRIDES"] += ";d3d11,dxgi=n"
        # one session for all, so that Windows does not start again for each test
        hold = subprocess.Popen([wine, "cmd"], env=env, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        # one after the other: some tests change settings of the same Windows folder
        for j in [(t, b) for t in names for b in CC]:
            t, bits, diff = one(wine, work, env, *j); print("FAIL" if diff else "same", t, bits, flush=True); bad += bool(diff)
            if diff: print("\n".join(diff[:20]), flush=True)
        hold.stdin.close(); hold.wait(30)
        subprocess.run([wine, "wineboot", "-k"], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
    print(f"{2 * len(names) - bad} the same as Windows, {bad} not"); return 1 if bad else 0


if __name__ == "__main__":
    if len(sys.argv) < 2: sys.exit(__doc__)
    sys.exit(main(sys.argv[1:]))
