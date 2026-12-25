# SPDX-License-Identifier: GPL-2.0-or-later
"""Screenshot regression harness (ledger N-113).

  python tools/vm/regress.py run --iso PATH      boot the ISO in QEMU, take the named screens, compare to the goldens
  python tools/vm/regress.py check               compare an earlier capture (out/regress/last) to the goldens
  python tools/vm/regress.py accept desktop ...  make the last capture the golden for these screens (or --all)

Goldens live in tests/golden/NAME.png. Exit codes: 0 all screens pass, 1 a screen failed or is missing, 2 bad usage.
The comparison itself is in imgdiff.py; the VM driver is livevm.py. Extended in N-519 and N-523.
"""
import argparse
import shutil
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import imgdiff  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
GOLDEN = REPO / "tests" / "golden"
OUT = REPO / "out" / "regress" / "last"

# The clock and the tray change by themselves (time, network and volume icons), so they are left out of the comparison.
CLOCK = (0.78, 0.935, 0.965, 0.99)
PANEL_CLOCK = (0.78, 0.0, 0.965, 1.0)

# A terminal that shows the 16 palette colors and the font, and nothing that varies: no prompt, no time, no host name.
TERMINAL_SCRIPT = r"""#!/bin/bash
printf '\033[1;38;2;224;98;63mnisse terminal\033[0m  Fira Code 10  ->  != == >= <= => ==> -> <- ::\n\n'
for i in 0 1 2 3 4 5 6 7; do printf '\033[3%dm color%d \033[0m' $i $i; done; echo
for i in 0 1 2 3 4 5 6 7; do printf '\033[9%dm bright%d \033[0m' $i $i; done; echo
for i in 0 1 2 3 4 5 6 7; do printf '\033[4%dm  %d  \033[0m' $i $i; done; echo; echo
printf '\033[31merror:\033[0m something failed   \033[32mok:\033[0m done   \033[33mwarn:\033[0m careful   \033[34minfo:\033[0m note\n'
printf '\033[90m# a comment in bright black\033[0m\n'
exec sleep 600
"""


# N-519: real documents for the document apps (N-510, N-511). Plain ASCII, nothing that changes between runs.
LETTER = """<?xml version="1.0" encoding="UTF-8"?>
<office:document xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0"
 xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" office:version="1.3" office:mimetype="application/vnd.oasis.opendocument.text">
<office:body><office:text>
<text:h text:outline-level="1">A Letter About the Garden</text:h>
<text:p>Dear neighbor, the spring planting starts on Saturday morning. Please bring gloves, a trowel and anything you would like to plant.</text:p>
<text:p>We will start at the north beds, where the soil is ready, and move to the herb spiral after lunch.</text:p>
<text:p>Kind regards, the garden group</text:p>
</office:text></office:body></office:document>
"""
BUDGET = """<?xml version="1.0" encoding="UTF-8"?>
<office:document xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0"
 xmlns:table="urn:oasis:names:tc:opendocument:xmlns:table:1.0" xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0"
 office:version="1.3" office:mimetype="application/vnd.oasis.opendocument.spreadsheet">
<office:body><office:spreadsheet><table:table table:name="Budget">
""" + "".join(
    f'<table:table-row><table:table-cell office:value-type="string"><text:p>{a}</text:p></table:table-cell>'
    f'<table:table-cell office:value-type="float" office:value="{b}"><text:p>{b}</text:p></table:table-cell></table:table-row>\n'
    for a, b in (("Seeds", 24), ("Soil", 60), ("Tools", 45), ("Tea", 12))) + """
</table:table></office:spreadsheet></office:body></office:document>
"""
NOTES = """<!DOCTYPE html><html><head><meta charset="utf-8"><title>Garden Notes</title></head><body>
<h1>Garden Notes</h1><p>The spring planting starts on Saturday morning. Bring gloves and a trowel.</p>
<ul><li>Seeds</li><li>Soil</li><li>Tools</li></ul></body></html>
"""
MAIL = """From: Garden Group <garden@example.org>
To: Neighbor <neighbor@example.org>
Subject: Spring planting on Saturday
Date: Mon, 07 Dec 2026 09:00:00 +0000
MIME-Version: 1.0
Content-Type: text/plain; charset=us-ascii

Dear neighbor,

the spring planting starts on Saturday morning. Please bring gloves and a trowel.

Kind regards,
the garden group
"""
GARDEN = """# The garden planner: how much soil each bed needs.
BEDS = {"north": (4.0, 1.2), "herbs": (2.5, 2.5), "south": (6.0, 1.0)}


def soil_liters(length, width, depth=0.2):
    return round(length * width * depth * 1000)


for name, (length, width) in BEDS.items():
    print(f"{name}: {soil_liters(length, width)} liters")
"""
DOCS = (("/tmp/regress/letter.fodt", LETTER), ("/tmp/regress/budget.fods", BUDGET), ("/tmp/regress/notes.html", NOTES),
        ("/tmp/regress/mail.eml", MAIL), ("/tmp/regress/garden.py", GARDEN))
# The taskbar and tray at the bottom differ between runs (tray icons come and go), and the panel has its own screen.
PANEL_STRIP = (0.0, 0.93, 1.0, 1.0)
APP_MASKS = (PANEL_STRIP,)
# The lock screen's big clock and date, centered near the top (x 445-835, y 70-252 of 1280x800 on the 2026-12-06 ISO), with room for
# longer times and dates.
LOCK_CLOCK = (0.25, 0.06, 0.75, 0.34)
# Every program a screen starts; closed between screens so no window is left behind the next one.
CLOSE = ("pkill -x konsole; pkill -x systemsettings; pkill -f plasma-welcome; pkill -x dolphin; pkill -x soffice.bin; "
         "pkill -x okular; pkill -x xournalpp; pkill -f chromium-browser; pkill -x kmail; pkill -f accountwizard; "
         "pkill -x akonadi_control; pkill -x kate; sleep 2; pkill -9 -x kmail; true")
# a process name is cut to 15 characters ("chromium-browse"), hence -f for the browser; KMail can outlive its first pkill
# The lock screen is locked as Plasma locks it, and unlocked by typing the keys lock_logout_check.py unlocks it with.
LOCK = "busctl --user call org.freedesktop.ScreenSaver /ScreenSaver org.freedesktop.ScreenSaver Lock 2>&1; true"
UNLOCK_KEYS = ("n", "i", "s", "s", "e", "ret")


@dataclass(frozen=True)
class Screen:
    name: str
    masks: tuple = (CLOCK,)         # fractions of this screen that are ignored when comparing
    launch: str = None              # program started in the guest before the shot
    action: str = None              # or a named step ("launcher", "lock")
    wait: int = 8                   # seconds to let it draw
    files: tuple = ()               # (guest path, text) pairs put on the guest first
    crop_of: str = None             # this screen is cut from another screen's shot
    crop: tuple = None              # fractions (left, top, right, bottom) of that shot
    prep: str = None                # shell command run in the guest before the launch (e.g. making a PDF)
    after: str = None               # shell command run once it has drawn, before the keys (e.g. closing a wizard)
    keys: tuple = ()                # QEMU key names sent after that (sendkey), two seconds apart


SCREENS = [
    Screen("desktop", wait=3),
    Screen("panel", masks=(PANEL_CLOCK,), crop_of="desktop", crop=(0.0, 0.93, 1.0, 1.0)),
    Screen("launcher", action="launcher", wait=10),
    Screen("settings", launch="systemsettings kcm_colors", wait=14),
    Screen("terminal", launch="konsole -e bash /tmp/regress-terminal.sh", wait=10,
           files=(("/tmp/regress-terminal.sh", TERMINAL_SCRIPT),)),
    # N-519
    Screen("lock", action="lock", wait=14, masks=(LOCK_CLOCK,)),
    Screen("writer", launch="libreoffice --writer --norestore /tmp/regress/letter.fodt", wait=25, keys=("esc",),
           masks=APP_MASKS, files=DOCS),
    Screen("calc", launch="libreoffice --calc --norestore /tmp/regress/budget.fods", wait=20, keys=("esc",), masks=APP_MASKS,
           files=DOCS),
    Screen("okular", launch="okular /tmp/regress/letter.pdf", wait=12, masks=APP_MASKS, files=DOCS,
           prep="cd /tmp/regress && [ -s letter.pdf ] || soffice --headless --convert-to pdf letter.fodt >/dev/null 2>&1; true"),
    Screen("xournalpp", launch="xournalpp /tmp/regress/letter.pdf", wait=15, masks=APP_MASKS, files=DOCS,
           prep="cd /tmp/regress && [ -s letter.pdf ] || soffice --headless --convert-to pdf letter.fodt >/dev/null 2>&1; true"),
    Screen("chromium", launch="chromium-browser --no-first-run file:///tmp/regress/notes.html", wait=20, masks=APP_MASKS, files=DOCS),
    Screen("kmail", launch="kmail --view file:///tmp/regress/mail.eml", wait=20, masks=APP_MASKS, files=DOCS,
           after="pkill -f accountwizard; true", keys=("meta_l-pgup",)),
    Screen("kate", launch="kate /tmp/regress/garden.py", wait=12, masks=APP_MASKS, files=DOCS),
    # the installer's first page (the others are reached only by clicking, which does not land in these VMs); last, as it runs as root
    Screen("installer", launch="liveinst", wait=60, masks=()),
]
BY_NAME = {s.name: s for s in SCREENS}


def names():
    return [s.name for s in SCREENS]


def screen(name):
    return BY_NAME[name]


def build_screens(raw):
    """From the screens taken in the VM (name -> Image) make every screen, cutting the derived ones such as the panel."""
    built = {}
    for s in SCREENS:
        if s.crop_of:
            if s.crop_of in raw:
                built[s.name] = imgdiff.crop_fraction(raw[s.crop_of], s.crop)
        elif s.name in raw:
            built[s.name] = raw[s.name]
    return built


@dataclass
class Row:
    name: str
    status: str   # pass, fail, no-golden, no-capture
    result: object = None


def evaluate(actual_dir, golden_dir, only=None, threshold=imgdiff.DEFAULT_THRESHOLD, tolerance=imgdiff.DEFAULT_TOLERANCE):
    """Compare each captured screen in actual_dir with its golden; a failing screen gets a diff image in actual_dir/diff."""
    actual_dir, golden_dir = Path(actual_dir), Path(golden_dir)
    rows = []
    for s in SCREENS:
        if only and s.name not in only:
            continue
        a, g = actual_dir / f"{s.name}.png", golden_dir / f"{s.name}.png"
        diff = actual_dir / "diff" / f"{s.name}.png"
        if not a.is_file():
            rows.append(Row(s.name, "no-capture"))
            continue
        if not g.is_file():
            rows.append(Row(s.name, "no-golden"))
            continue
        with Image.open(a) as ia, Image.open(g) as ig:
            masks = [imgdiff.box_from_fractions(m, ia.size) for m in s.masks]
            r = imgdiff.compare(ia, ig, threshold=threshold, tolerance=tolerance, masks=masks)
        if r.ok:
            diff.unlink(missing_ok=True)
        else:
            diff.parent.mkdir(parents=True, exist_ok=True)
            r.diff_image.save(diff)
        rows.append(Row(s.name, "pass" if r.ok else "fail", r))
    return rows


def accept(actual_dir, golden_dir, wanted):
    """Make the captured screens the goldens. Raises ValueError for an unknown name, FileNotFoundError for no capture."""
    unknown = [n for n in wanted if n not in BY_NAME]
    if unknown:
        raise ValueError(f"unknown screen(s): {', '.join(unknown)}; known: {', '.join(names())}")
    actual_dir, golden_dir = Path(actual_dir), Path(golden_dir)
    for n in wanted:
        if not (actual_dir / f"{n}.png").is_file():
            raise FileNotFoundError(f"no capture of {n} in {actual_dir}")
    golden_dir.mkdir(parents=True, exist_ok=True)
    for n in wanted:
        shutil.copyfile(actual_dir / f"{n}.png", golden_dir / f"{n}.png")


def capture(vm, out_dir, only=None):
    """Take the screens in a booted, prepared VM (livevm) and save the finished screens as out_dir/NAME.png."""
    import time as _t
    out_dir = Path(out_dir)  # note: vm.shot() writes where the VM was told to (a local folder), see main()
    out_dir.mkdir(parents=True, exist_ok=True)
    # the goldens are true colors: Night Light follows the host's clock and tints every screen at night (seen 2026-12-08 after midnight)
    vm.true_colors()
    want = set(only) if only else set(names())
    want |= {s.crop_of for s in SCREENS if s.name in want and s.crop_of}
    toggle = ("dbus-send --session --dest=org.kde.plasmashell --type=method_call /PlasmaShell "
              "org.kde.PlasmaShell.activateLauncherMenu")
    raw = {}
    put = set()
    for s in SCREENS:
        if s.crop_of or s.name not in want:
            continue
        vm.sh(CLOSE, 30)
        _t.sleep(2)
        for path, text in s.files:
            if path not in put:
                vm.sh(f"mkdir -p {Path(path).parent.as_posix()}", 20)
                vm.put(path, text.encode())
                put.add(path)
        if s.prep:
            vm.sh(s.prep, 180)
        if s.launch:
            vm.bg(s.launch)
        elif s.action == "launcher":
            vm.sh(toggle, 20)
        elif s.action == "lock":
            vm.sh(LOCK, 30)
        _t.sleep(s.wait)
        if s.launch and "desktop" in raw:
            wait_until_drawn(lambda: Image.open(vm.shot(f"raw_{s.name}.png")).convert("RGB"), raw["desktop"], _t.sleep)
        if s.after:
            vm.sh(s.after, 30)
            _t.sleep(2)
        for key in s.keys:
            vm.monitor(f"sendkey {key}")
            _t.sleep(2)
        raw[s.name] = Image.open(vm.shot(f"raw_{s.name}.png")).convert("RGB")
        if s.action == "launcher":
            vm.sh(toggle, 20)
        elif s.action == "lock":
            for key in UNLOCK_KEYS:
                vm.monitor(f"sendkey {key}")
            _t.sleep(5)
    vm.sh(CLOSE, 30)
    for name, img in build_screens(raw).items():
        img.save(out_dir / f"{name}.png")


def wait_until_drawn(shoot, desktop, sleep, tries=30):
    """Until a program's window is there and has stopped changing, for a host that is busy with something else (the fixed waits were measured on an idle one). A screen that
    never settles is taken as it is after `tries` looks, three seconds apart."""
    masks = [imgdiff.box_from_fractions(m, desktop.size) for m in APP_MASKS]
    last = None
    for _ in range(tries):
        now = shoot()
        opened = imgdiff.compare(now, desktop, masks=masks).fraction > 0.05
        if opened and last is not None and imgdiff.compare(now, last, masks=masks).fraction < 0.002:
            return True
        last = now
        sleep(3)
    return False


def report(rows, out_dir):
    for r in rows:
        if r.status == "pass":
            print(f"PASS {r.name} ({r.result.fraction * 100:.2f}% changed)")
        elif r.status == "fail":
            why = "size changed" if r.result.size_mismatch else f"{r.result.fraction * 100:.2f}% changed"
            print(f"FAIL {r.name} ({why}; diff image: {Path(out_dir) / 'diff' / (r.name + '.png')})")
        elif r.status == "no-golden":
            print(f"NO-GOLDEN {r.name} (accept it: python tools/vm/regress.py accept {r.name})")
        else:
            print(f"NO-CAPTURE {r.name}")
    bad = [r for r in rows if r.status != "pass"]
    print(f"{len(rows) - len(bad)} of {len(rows)} screens pass")
    return 1 if bad or not rows else 0


def main(argv=None):
    p = argparse.ArgumentParser(prog="regress.py", description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    def common(sp, need_actual=True):
        sp.add_argument("--actual", type=Path, default=OUT, help="folder of captured screens (default out/regress/last)")
        sp.add_argument("--golden", type=Path, default=GOLDEN, help="folder of golden screens (default tests/golden)")

    def tuning(sp):
        sp.add_argument("--only", help="comma-separated screen names")
        sp.add_argument("--threshold", type=int, default=imgdiff.DEFAULT_THRESHOLD)
        sp.add_argument("--tolerance", type=float, default=imgdiff.DEFAULT_TOLERANCE)

    run = sub.add_parser("run", help="boot an ISO, capture the screens, compare")
    run.add_argument("--iso", type=Path, required=True)
    run.add_argument("--keep", action="store_true", help="leave the VM running afterwards")
    common(run)
    tuning(run)
    chk = sub.add_parser("check", help="compare an earlier capture to the goldens")
    common(chk)
    tuning(chk)
    acc = sub.add_parser("accept", help="make the last capture the golden for the named screens")
    acc.add_argument("screens", nargs="*")
    acc.add_argument("--all", action="store_true")
    common(acc)
    a = p.parse_args(argv)

    if a.cmd == "accept":
        wanted = names() if a.all else a.screens
        if not wanted:
            print("name the screens to accept, or use --all", file=sys.stderr)
            return 2
        try:
            accept(a.actual, a.golden, wanted)
        except ValueError as e:
            print(e, file=sys.stderr)
            return 2
        except FileNotFoundError as e:
            print(e, file=sys.stderr)
            return 1
        print(f"accepted: {', '.join(wanted)}")
        return 0

    only = [n for n in a.only.split(",")] if a.only else None
    if only and any(n not in BY_NAME for n in only):
        print(f"unknown screen in --only; known: {', '.join(names())}", file=sys.stderr)
        return 2
    if a.cmd == "run":
        import livevm
        # QEMU writes its screendumps itself and cannot write to the SMB share the repo may live on: use a local folder
        scratch = Path(tempfile.mkdtemp(prefix="nisse-regress-"))
        vm = livevm.Vm(a.iso, scratch)
        try:
            vm.login()
            vm.prepare_session()
            capture(vm, a.actual, only)
        finally:
            if not a.keep:
                vm.close()
                shutil.rmtree(scratch, ignore_errors=True)
    return report(evaluate(a.actual, a.golden, only, a.threshold, a.tolerance), a.actual)


if __name__ == "__main__":
    sys.exit(main())
