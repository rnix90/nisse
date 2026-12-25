# SPDX-License-Identifier: GPL-2.0-or-later
"""The watch button in the title bars of the image's own KWin (N-940b): not there in the ordinary desktop, there in AI Native, pressed with real clicks, and the live session left alone for longer than the lock screen's five minutes.

The button is Breeze's patched On All Desktops button and a KWin script that tells the nisse daemon: neither half shows a fault by itself, so the daemon's list is what is judged.

Usage: python tools/vm/watch_button_check.py ISO OUTDIR(no spaces)
"""
import json
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402
from PIL import Image  # noqa: E402

BUS = "busctl --user --json=short call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
PIN = 38  # KDE's own place for the pin at 100 percent, from the window's left edge: the program's icon, then the pin
WATCH = -86  # AI Native's, from the right edge: the button, then minimize, maximize and close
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

    def place(offset):
        """The middle of the button there, in Konsole's window as KWin says."""
        found = sh("busctl --user --json=short call org.kde.KWin /WindowsRunner org.kde.krunner1 Match s konsole")
        window = re.search(r"\{[0-9a-f-]{36}\}", found).group(0)
        info = json.loads(sh(f"busctl --user --json=short call org.kde.KWin /KWin org.kde.KWin getWindowInfo s '{window}'"))["data"][0]
        left, top, width = (int(info[k]["data"]) for k in ("x", "y", "width"))
        return left + offset + (width if offset < 0 else 0), top + 14

    def button(name, offset=WATCH):
        """What is drawn in the button's place: nothing, gray or lit."""
        x, y = place(offset)
        vm.shot(name)
        area = Image.open(vm.out / name).convert("RGB").crop((x - 10, y - 10, x + 11, y + 11))
        colors = [c for _, c in area.getcolors(1000)]
        if any(r > 180 and b < 110 for r, _, b in colors):
            return "lit"
        return "gray" if max(sum(c) for c in colors) - min(sum(c) for c in colors) > 120 else "nothing"

    def press():
        vm.click(*place(WATCH))
        time.sleep(4)
        vm.point(640, 500)
        time.sleep(1)

    try:
        vm.login()
        vm.prepare_session(600)
        vm.true_colors()
        vm.use_tablet()
        vm.bg("konsole")
        time.sleep(10)
        seen = button("1-ordinary.png", PIN)
        check("the ordinary desktop has no watch button, which could only pin the window", seen == "nothing", seen)
        sh("nisse-shell-mode set ai; sleep 20", 120)
        seen = button("2-ai-native.png")
        check("AI Native has it, gray", seen == "gray", seen)
        check("nothing is watched at first", "konsole" not in watched(), watched())
        press()
        seen, now = button("3-pressed.png"), watched()
        check("a press puts the program on the watch list", "konsole" in now, now)
        check("and lights the button", seen == "lit", seen)
        press()
        seen, now = button("4-again.png"), watched()
        check("a second press takes it off", "konsole" not in now and seen == "gray", (seen, now))
        sh("nisse-shell-mode set traditional; sleep 20", 120)
        seen = button("5-ordinary-again.png", PIN)
        check("back in the ordinary desktop it is gone", seen == "nothing", seen)
        say(f"left alone for {IDLE} s")
        time.sleep(IDLE)
        active = sh("busctl --user call org.freedesktop.ScreenSaver /ScreenSaver org.freedesktop.ScreenSaver GetActive; pgrep -c kscreenlocker_g")
        check("the live session did not lock itself", "b false" in active, active)
        vm.shot("6-idle.png")
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        vm.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]))
