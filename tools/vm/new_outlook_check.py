#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The new Outlook installed with a double-click in a throwaway machine, and used as far as one gets without an account (N-927m).

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/new_outlook_check.py --install-dir DIR --work W --rpms FOLDER [--from open] [--minutes 10]

It goes the way of teams_check.py. To reach Microsoft's sign-in window Outlook wants an address: it gets one that cannot exist. No account is ever used in this machine. The pictures in W are to be
looked at: the judge does not see an empty window.
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import teams_check  # noqa: E402

NOBODY = "nobody@example.invalid"
KEYS = {"@": "shift-2", ".": "dot"}
# on the title bar, which stands above the window: from its right edge and its top
BAR = {"larger": (-39, -14), "close": (-17, -14)}
# on its page, which is in the middle: from the middle of the window
PAGE = {"address": (0, 18), "continue": (164, 234), "microsoft 365": (-80, -120)}
FACTS = tuple(f for f in teams_check.FACTS if f[0] not in ("in_panel_after_close", "link_opened_it", "bar_seen_through")) + (("closed", "it did not close"), ("link_opened_it", "a link did not open it"))


def main_window(windows):
    """Outlook's own window among `office_check.places`: (x, y, width, height)."""
    return next((tuple(w[1:]) for w in windows if w[0] == "Outlook" and w[3] > 300), None)


def sign_in(windows):
    """Whether Microsoft's sign-in window is there."""
    return any(w[0].startswith("Outlook - Connecting to") and w[3] > 300 for w in windows)


def on_the_bar(window, name):
    x, y, w, _ = window
    return x + w + BAR[name][0], y + BAR[name][1]


def on_the_page(window, name):
    x, y, w, h = window
    return x + w // 2 + PAGE[name][0], y + h // 2 + PAGE[name][1]


def judge(facts):
    return teams_check.judge(facts, "the new Outlook", FACTS)


class Run(teams_check.Run):
    setup, installer, package = "https://go.microsoft.com/fwlink/?linkid=2207851", "Setup.exe", "Microsoft.OutlookForWindows"
    program, stem = "olk.exe", "microsoft"

    def press(self, name):
        window = main_window(self.places())
        if window:
            self.click(*(on_the_bar if name in BAR else on_the_page)(window, name))
        return window

    def close(self):
        self.press("close")
        return self.wait_for(lambda w: not main_window(w), 40) is not None

    def use(self, minutes):
        f = self.facts
        f["minutes_wanted"] = minutes
        began = time.time()
        f["window"] = bool(self.wait_for(main_window, 240))
        time.sleep(20)                          # its first page is still being drawn
        self.shot("window")
        if f["window"]:
            small = self.press("larger")
            time.sleep(8)
            self.shot("larger")
            large = main_window(self.places())
            f["larger"] = bool(small and large and large[2] > small[2] + 100)
            self.press("address")
            for c in NOBODY:
                self.g.vm.monitor("sendkey " + KEYS.get(c, c))
                time.sleep(0.12)
            self.press("continue")
            time.sleep(20)
            self.shot("providers")
            self.press("microsoft 365")
            f["sign_in_page"] = bool(self.wait_for(sign_in, 90))
            time.sleep(15)
            self.shot("sign-in")
            if f["sign_in_page"]:
                self.g.vm.monitor("sendkey alt-f4")     # nobody signs in
        while time.time() - began < minutes * 60 and self.alive() and not f.get("unhandled"):
            time.sleep(30)
            self.shot("open")
            f["unhandled"] = self.crash()
        f["minutes_open"] = (time.time() - began) / 60 + 0.01
        self.say("windows: " + "; ".join(self.windows()))
        f["closed"] = self.close()
        self.shot("closed")
        self.from_the_menu()
        f["opened_again_from_the_menu"] = bool(self.wait_for(main_window, 90))
        time.sleep(15)
        self.shot("again")
        self.close()
        self.start("xdg-open 'ms-outlook://emails/'")
        f["link_opened_it"] = bool(self.wait_for(main_window, 90))
        time.sleep(15)
        self.shot("link")
        f["unhandled"] = f.get("unhandled") or self.crash()


if __name__ == "__main__":
    sys.exit(teams_check.main(kind=Run, judge=judge, about=__doc__, passed="the new Outlook installed from a double-click, and was opened, enlarged, closed, and opened from the menu and by a link"))
