#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Microsoft Teams installed with a double-click in a throwaway machine, and used as far as one gets without an account (N-927m).

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/teams_check.py --install-dir DIR --work W --rpms FOLDER [--from open] [--minutes 10]

FOLDER holds the packages under test (nisse-wine-engine, nisse-winrun and what they need). The installer and the package come from Microsoft. Nothing is typed into the sign-in page: no account is
ever used in this machine. --from open goes on with the machine W has from the run before. The pictures in W are to be looked at: the judge does not see an empty window.
"""
import argparse
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import office_check  # noqa: E402

SETUP = "https://go.microsoft.com/fwlink/?linkid=2281613&clcid=0x409&culture=en-us&country=us"
WIDTH, HEIGHT = office_check.WIDTH, office_check.HEIGHT
STORE = office_check.STORE
SEEN = ("p=$(pgrep -u $NAME -x plasmashell | head -1); eval $(tr '\\0' '\\n' < /proc/$p/environ | grep -E '^(DISPLAY|XAUTHORITY)='); command -v xwininfo >/dev/null || dnf -y -q install xwininfo >/dev/null 2>&1;"
        " export DISPLAY XAUTHORITY; U xwininfo -root -tree 2>/dev/null | grep '\": (\"[a-z]' | while read -r line; do U xwininfo -id ${line%% *} 2>/dev/null </dev/null | grep -q IsViewable && echo \" $line\"; done")
# from the left edge, or from the right one when negative, and from the top; the one on the page is counted from the middle, where the page is
BUTTONS = {"sign in": (264, 84), "larger": (-70, 24), "close": (-26, 24)}
PASSED = "Teams installed from a double-click, and was opened, enlarged, closed into the panel, and opened from the menu and by a link"
CRASH = re.compile(r"Unhandled exception|unimplemented function|stack overflow|Unhandled page fault")


def main_window(windows):
    """Teams' own window among `office_check.places`: (x, y, width, height)."""
    return next((tuple(w[1:]) for w in windows if w[0].endswith("Microsoft Teams") and not w[0].startswith("Sign in") and w[3] > 300), None)


def sign_in(windows):
    """Whether Microsoft's sign-in window is there."""
    return any(w[0].startswith("Sign in") and w[3] > 300 for w in windows)


def button(window, name):
    """Where one of Teams' buttons is on the screen."""
    x, y, w, h = window
    dx, dy = BUTTONS[name]
    return (x + w + dx if dx < 0 else x + dx), y + dy + (h // 2 if name == "sign in" else 0)


def bar_seen_through(picture, window):
    """Whether the title bar of WINDOW has a color on the picture of the screen. Without what lies behind Teams' page it is black."""
    from PIL import Image
    x, y, w, _ = window
    with Image.open(picture) as p:
        return max(p.convert("RGB").getpixel((x + w // 3, y + 10))) > 16


def crashed(log):
    """The first line of a log that tells of a crash."""
    return next((line.strip()[:200] for line in log.splitlines() if CRASH.search(line)), "")


FACTS = (("menu", "it has no entry in the menu"), ("window", "its window did not open"), ("sign_in_page", "Microsoft's sign-in window did not open"),
         ("larger", "its window did not become larger"), ("in_panel_after_close", "closed, it did not go on in the panel"),
         ("opened_again_from_the_menu", "it did not open again from the menu"), ("link_opened_it", "a meeting link did not open it"),
         ("bar_seen_through", "its title bar is black: what Teams composes behind its page is not seen through it"))


def judge(facts, name="Teams", wanted=FACTS):
    """What is wrong, one line each; empty when the program works as far as one gets without an account."""
    if not facts.get("installed"):
        return [f"{name} was not installed: " + (facts.get("install_said") or "it said nothing")]
    problems = []
    if facts.get("engine") != "nisse-wine":
        problems.append(f"it ran with {facts.get('engine')} and not with nisse's own Wine")
    if facts.get("unhandled"):
        problems.append("it crashed: " + facts["unhandled"])
    if facts.get("minutes_open", 0) < facts.get("minutes_wanted", 10):
        problems.append(f"{name} was gone after {facts.get('minutes_open', 0):.1f} minutes")
    for fact, said in wanted:
        if not facts.get(fact):
            problems.append(said)
    return problems


class Run(office_check.Run):
    """SETUP is Microsoft's installer, saved as INSTALLER; what it brings is PACKAGE with the program PROGRAM, in the Windows folder STEM-something."""
    setup, installer, package, program, stem = SETUP, "MSTeamsSetup.exe", "MSTeams", "ms-teams.exe", "msteams"

    @property
    def entry(self):
        return f"/home/$NAME/.local/share/applications/nisse-app-{self.package}.desktop"

    def double_click(self, minutes=40):
        """The installer as a person starts it, until the program is there."""
        self.g.run(f"U sh -c 'mkdir -p ~/Downloads && curl -sSL -o ~/Downloads/{self.installer} \"{self.setup}\"'", 300)
        self.start(f'kioclient exec "$HOME/Downloads/{self.installer}"')
        end, seen = time.time() + minutes * 60, ""
        while time.time() < end:
            time.sleep(20)
            said = self.g.marked("cat /home/$NAME/.local/state/nisse/windows/windows.status 2>/dev/null || echo -; pgrep -x nisse-win-run >/dev/null && echo running || echo ended")
            if said != seen:
                self.say(said.replace("\n", ", "))
                self.shot("install")
                seen = said
            self.look()
            if self.facts["installed"] or "ended" in said:
                break
        self.shot("installed")
        if not self.facts["installed"]:
            self.facts["install_said"] = self.g.marked("grep -h windows-package /home/$NAME/.local/state/nisse/audit.jsonl 2>/dev/null | tail -1 | cut -c1-400")

    def look(self):
        said = self.g.marked(f"d=$(ls -d {STORE}/prefixes/{self.stem}-* 2>/dev/null | head -1); python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))[\"current\"])' \"$d/nisse-package.json\" 2>/dev/null || echo -;"
                             f" python3 -c 'import json,sys; print(next(iter(json.load(open(sys.argv[1]))[\"engine_dirs\"]), \"none\"))' {STORE}/records/{self.stem}-*.json 2>/dev/null || echo -;"
                             f" grep -c '^Exec=/usr/bin/nisse-win-run --app {self.package} %u$' {self.entry} 2>/dev/null; echo end").split("\n") + [""] * 4
        self.facts.update(installed=said[0] not in ("", "-"), version=said[0], engine=said[1], menu=said[2] == "1")

    def from_the_menu(self):
        self.start(f"kioclient exec {self.entry.replace('/home/$NAME', '$HOME')}")

    def alive(self):
        return self.g.marked(f"pgrep -u $NAME -f '[{self.program[0]}]{self.program[1:]}' | wc -l") != "0"

    def crash(self):
        return crashed(self.g.marked(f"cat /home/$NAME/.local/state/nisse/windows/logs/{self.stem}-*.log 2>/dev/null | grep -a -E 'Unhandled|unimplemented|overflow' | head -40"))

    def places(self):
        """The windows that are on the screen. The list of all windows has the closed one too: Teams only hides it."""
        return office_check.places(self.g.marked(SEEN, 200))

    def wait_for(self, what, seconds):
        """The windows once WHAT is true of them, else None."""
        end = time.time() + seconds
        while time.time() < end:
            there = self.places()
            if what(there):
                return there
            time.sleep(5)
        return None

    def press(self, name):
        window = main_window(self.places())
        if window:
            self.click(*button(window, name))
        return window

    def use(self, minutes):
        f = self.facts
        f["minutes_wanted"] = minutes
        began = time.time()
        f["window"] = bool(self.wait_for(main_window, 240))
        self.shot("window")
        if f["window"]:
            time.sleep(20)                      # its first page is still being drawn
            f["bar_seen_through"] = bar_seen_through(self.shot("drawn"), main_window(self.places()))
            small = self.press("larger")
            time.sleep(8)
            self.shot("larger")
            large = main_window(self.places())
            f["larger"] = bool(small and large and large[2] > small[2] + 100)
            self.press("larger")                # the same button makes it small again
            time.sleep(8)
            self.press("sign in")
            f["sign_in_page"] = bool(self.wait_for(sign_in, 90))
            time.sleep(15)
            self.shot("sign-in")
            self.g.vm.monitor("sendkey alt-f4")     # nobody signs in
            time.sleep(8)
        while time.time() - began < minutes * 60 and self.alive() and not f.get("unhandled"):
            time.sleep(30)
            self.shot("open")
            f["unhandled"] = self.crash()
        f["minutes_open"] = (time.time() - began) / 60 + 0.01
        self.say("windows: " + "; ".join(self.windows()))
        self.press("close")
        gone = self.wait_for(lambda w: not main_window(w), 30) is not None
        f["in_panel_after_close"] = gone and self.alive()
        self.shot("closed")
        self.from_the_menu()
        f["opened_again_from_the_menu"] = bool(self.wait_for(main_window, 90))
        self.shot("again")
        self.press("close")
        self.wait_for(lambda w: not main_window(w), 30)
        self.start("xdg-open 'msteams:/l/meetup-join/nisse-test'")
        f["link_opened_it"] = bool(self.wait_for(main_window, 90))
        time.sleep(10)
        self.shot("link")
        f["unhandled"] = f.get("unhandled") or self.crash()


def main(argv=None, kind=Run, judge=judge, about=__doc__, passed=PASSED):
    ap = argparse.ArgumentParser(description=about.split("\n")[0])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the machine's disk and the pictures")
    ap.add_argument("--rpms", help="the packages under test")
    ap.add_argument("--from", dest="start", choices=("install", "open"), default="install")
    ap.add_argument("--minutes", type=float, default=10)
    ap.add_argument("--mem", type=int, default=8192)
    args = ap.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    facts = {}
    with office_check.machine(args, facts, kind) as run:
        if args.start == "install":
            run.double_click()
        else:
            run.look()
            run.from_the_menu()
        run.say(str(facts))
        if facts["installed"]:
            run.use(args.minutes)
    print("facts:", facts)
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: " + passed)
    return 0


if __name__ == "__main__":
    sys.exit(main())
