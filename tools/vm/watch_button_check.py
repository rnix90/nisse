# SPDX-License-Identifier: GPL-2.0-or-later
"""The watch button in the title bars of the image's own KWin (N-940f), pressed with real clicks, and the live session left alone for longer than the lock screen's five minutes.

The button is Breeze's patched On All Desktops button and a KWin script that tells the nisse daemon: neither half shows a fault by itself, so the daemon's list is what is judged.

Usage: python tools/vm/watch_button_check.py ISO OUTDIR(no spaces)
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402

BUS = "busctl --user --json=short call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
MAXIMIZE = "busctl --user call org.kde.kglobalaccel /component/kwin org.kde.kglobalaccel.Component invokeShortcut s 'Window Maximize'"
BUTTON = (38, 14)  # in a maximized window at 100 percent: the program's icon, then the button
IDLE = 7 * 60
failed = 0


def say(*what):
    print("[watch_button]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


def main(iso, out):
    vm = livevm.Vm(iso, out, tablet=True)
    sh = vm.detached
    watched = lambda: json.loads(sh(f"{BUS} ListWatched"))["data"][0]
    try:
        vm.login()
        vm.prepare_session(600)
        vm.true_colors()
        vm.use_tablet()
        before = watched()
        check("nothing is watched at first", "konsole" not in before, before)
        vm.bg("konsole")
        time.sleep(10)
        sh(MAXIMIZE)
        time.sleep(3)
        vm.shot("1-before.png")
        vm.click(*BUTTON)
        time.sleep(4)
        vm.point(640, 500)
        time.sleep(1)
        vm.shot("2-pressed.png")
        now = watched()
        check("a press puts the program on the watch list", "konsole" in now, now)
        vm.click(*BUTTON)
        time.sleep(4)
        vm.point(640, 500)
        time.sleep(1)
        vm.shot("3-again.png")
        now = watched()
        check("a second press takes it off", "konsole" not in now, now)
        say(f"left alone for {IDLE} s")
        time.sleep(IDLE)
        active = sh("busctl --user call org.freedesktop.ScreenSaver /ScreenSaver org.freedesktop.ScreenSaver GetActive; pgrep -c kscreenlocker_g")
        check("the live session did not lock itself", "b false" in active, active)
        vm.shot("4-idle.png")
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        vm.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]))
