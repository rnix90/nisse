#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-621: can nisse-screen drive a real machine by itself? Setup, login, lock, typing and held keys, judged.

    python tools/vm/install_disk.py ISO --out DIR --wizard           (once: install, and leave the first boot unused)
    python tools/vm/screen_check.py --install-dir DIR --work W       (as often as wanted: the disk is only read, through an overlay)
    ... --rpms FOLDER    first install the RPMs of FOLDER in the guest and start it again, to test a build without a new ISO

Everything on the screen is done by `nisse-screen` inside the guest, asked over the serial console. It clicks the first-boot setup
to the end, logs in by typing the password, locks and unlocks, reads back what it typed from a real input box, and kills the
service while Ctrl is held in a drag, after which a plain `a` must arrive as `a`. The click positions are for the 1280x800 screen
of the test machine and for the setup's pages as they are: a changed page makes the check say which step did nothing. W must be
on a local disk. A screenshot of every page is saved there. Exit 0 when everything passes, 1 when not.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

NEXT = "act click 835 644"
SETUP_STEPS = [
    ("welcome", "act click 640 396"),
    ("language", NEXT),
    ("keyboard", NEXT),
    ("theme", NEXT),
    ("hostname", NEXT),
    ("time", NEXT),
    ("choices", NEXT),
    # ESP32 comes ticked and would be downloaded; with nothing ticked the page lets one go on.
    ("boards-untick", "act click 418 304"),
    ("boards", NEXT),
    ("third-party", NEXT),
    ("taskbar", NEXT),
    ("finish", NEXT),
]
# Capitals in a row and shifted signs: what the login screen got wrong without waits around Shift.
TYPED = 'Hello World! ABcdEF (aAbB) 123 ~|\\ "q" `x` $y {Z} <K>'

# Run as root in the guest. U runs a command inside the person's desktop session.
GUEST = r"""export SYSTEMD_PAGER=cat PAGER=cat
SESSION() { loginctl show-seat seat0 -p ActiveSession --value; }
U() { runuser -u "$NAME" -- env XDG_RUNTIME_DIR=/run/user/$(id -u "$NAME") WAYLAND_DISPLAY=wayland-0 \
      DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/$(id -u "$NAME")/bus HOME=/home/"$NAME" "$@"; }
box() { rm -f /tmp/box.out; U kdialog --inputbox "screen check" >/tmp/box.out 2>/dev/null & sleep 6; nisse-screen observe >/dev/null; }
"""

# Waits until Ctrl is down on the service's keyboard, then kills the service: the drag is then certainly in progress.
KILL_WHILE_HELD = r"""import struct, subprocess
blocks = open("/proc/bus/input/devices").read().split("\n\n")
node = next(w for b in blocks if 'Name="nisse Screen Keyboard"' in b for w in b.split() if w.startswith("event"))
events = open("/dev/input/" + node, "rb", buffering=0)
drag = subprocess.Popen(["nisse-screen", "act", "drag", "100", "200", "400", "300", "--mod", "ctrl"],
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
held = False
try:
    while True:
        _, _, kind, code, value = struct.unpack("llHHi", events.read(24))
        if kind == 1 and code == 29 and value == 1:
            subprocess.run(["systemctl", "kill", "-s", "KILL", "nisse-screen"], check=True)
            held = drag.poll() is None or drag.returncode != 0
            break
finally:
    drag.wait(60)
print("HELD" if held else "NOT-HELD")
"""


def reply(output):
    """The service's reply among what the console printed, or None."""
    for line in output.splitlines():
        start = line.find('{"id":')
        if start >= 0:
            try:
                return json.loads(line[start:].strip())
            except ValueError:
                continue
    return None


def judge(facts):
    """The problems of a run (empty when it passed). Anything a run did not get to is a problem, never a pass."""
    problems = []
    if facts.get("broke"):
        problems.append("stage " + facts["broke"])
    steps = facts.get("steps", [])
    for name, answer in steps:
        if answer is None:
            problems.append(f"setup step {name}: the service gave no answer")
        elif not answer.get("ok"):
            error = answer.get("error", {})
            problems.append(f"setup step {name}: refused ({error.get('kind')}: {error.get('message')})")
        elif answer.get("result", {}).get("no_effect"):
            problems.append(f"setup step {name}: nothing changed on the screen")
    if len(steps) < len(SETUP_STEPS):
        problems.append(f"the setup stopped after {len(steps)} of {len(SETUP_STEPS)} steps")
    if not facts.get("setup_done"):
        problems.append("the setup was not marked done")
    if facts.get("after_setup") != "greeter":
        problems.append("the login screen did not follow the setup")
    login = facts.get("login") or {}
    if (login.get("Class"), login.get("Type"), login.get("Name")) != ("user", "wayland", facts.get("user")):
        problems.append("the typed password did not login to a desktop session")
    if facts.get("locked_before") != "yes":
        problems.append("the session did not lock")
    if facts.get("locked_after") != "no":
        problems.append("the typed password did not unlock the screen")
    if facts.get("typed") != facts.get("sent") or not facts.get("sent"):
        problems.append(f"what was typed arrived as {facts.get('typed')!r}")
    if not facts.get("ctrl_held_at_kill"):
        problems.append("the service was not killed while Ctrl was held, so held keys are unchecked")
    if facts.get("after_kill") != "a":
        problems.append(f"after the kill a plain a arrived as {facts.get('after_kill')!r}")
    if "<no matches>" not in facts.get("denials", ""):
        problems.append("SELinux denials (or the search did not run): " + facts.get("denials", "")[-300:])
    return problems


# Whether each stage got where the next one starts from.
PASSED = {
    "setup": lambda facts: len(facts.get("steps", [])) == len(SETUP_STEPS) and bool(facts.get("setup_done"))
    and facts.get("after_setup") == "greeter",
    "login": lambda facts: (facts.get("login") or {}).get("Class") == "user",
    "lock": lambda facts: facts.get("locked_before") == "yes" and facts.get("locked_after") == "no",
    "typing": lambda facts: True,
}


def run_stages(stages, facts, say=print):
    """Runs (name, do, passed) in order and stops after the first that did not pass: what follows would act on the
    wrong screen, and could type a password into it."""
    for name, do, passed in stages:
        try:
            do()
        except Exception as error:        # a stage that breaks is a result of the check, not a crash of it
            # without the console's tail: it can hold what was typed at the login
            facts["broke"] = f"{name} ({type(error).__name__}: {str(error).split('; tail:')[0]})"
            say(f"stage failed: {facts['broke']}")
            return
        if not passed(facts):
            say(f"stage failed: {name}")
            return
        say(f"stage done: {name}")


class Guest:
    """A root shell on the serial console. Scripts run detached from the terminal, so nothing can wait for a key."""

    def __init__(self, vm, user, password, say=print):
        self.vm, self.user, self.password, self.say = vm, user, password, say
        firstboot_check.login(vm, user, password)
        vm.send("S -v && sudo -i\n")
        time.sleep(6)
        vm.run("true", 60)

    def run(self, script, timeout=300):
        self.vm.put("/tmp/check.sh", (GUEST + f"NAME={self.user}\n" + script + "\n").encode())
        self.vm.run("setsid -w bash /tmp/check.sh </dev/null >/tmp/check.out 2>&1", timeout)
        output = self.vm.run("cat /tmp/check.out", 60)[0].replace(self.password, "***")
        # the console echoes the command; what follows it is the script's own output
        return output.split("cat /tmp/check.out", 1)[-1].replace("\r", "")

    def marked(self, script, timeout=300):
        """The text SCRIPT prints between two markers, so that no prompt or echo is taken for it."""
        output = self.run(f"echo '<<<'\n{script}\necho\necho '>>>'", timeout)
        return output.split("<<<\n", 1)[-1].rsplit("\n>>>", 1)[0].rstrip("\n")

    def screen(self, command):
        return reply(self.run(f"nisse-screen {command}"))

    def type_password(self):
        self.vm.put("/tmp/pw", self.password.encode())
        self.run("nisse-screen act type --text-stdin </tmp/pw >/dev/null; nisse-screen act key --key Return >/dev/null; rm -f /tmp/pw")

    def active(self):
        """The properties of the session on the screen."""
        text = self.marked("loginctl show-session $(SESSION) -p Class -p Type -p Name -p LockedHint")
        return dict(line.split("=", 1) for line in text.splitlines() if "=" in line)


def walk(guest, facts, say):
    vm = guest.vm
    guest.screen("observe")
    for number, (name, command) in enumerate(SETUP_STEPS):
        vm.shot(f"{number:02d}-{name}.png")
        answer = guest.screen(command)
        facts["steps"].append((name, answer))
        say(f"setup: {name}")
        if answer is None or not answer.get("ok") or answer.get("result", {}).get("no_effect"):
            return
    time.sleep(40)
    facts["setup_done"] = guest.marked("[ -e /etc/nisse-setup-done ] && echo yes").endswith("yes")
    facts["after_setup"] = guest.active().get("Class")


def log_in(guest, facts):
    guest.screen("observe")
    guest.screen("act click 640 400")        # the clock gives way to the password box
    time.sleep(3)
    guest.vm.shot("20-login.png")
    guest.screen("observe")
    guest.type_password()
    time.sleep(40)
    facts["login"] = guest.active()
    guest.vm.shot("21-desktop.png")


def lock_and_unlock(guest, facts):
    guest.run("loginctl lock-session $(SESSION)")
    time.sleep(8)
    facts["locked_before"] = guest.active().get("LockedHint")
    guest.screen("observe")
    guest.screen("act click 640 400")
    time.sleep(2)
    guest.vm.shot("30-lock.png")
    guest.screen("observe")
    guest.type_password()
    time.sleep(10)
    facts["locked_after"] = guest.active().get("LockedHint")


def type_and_kill(guest, facts):
    guest.vm.put("/tmp/sent", (TYPED + "\n").encode())
    guest.vm.put("/tmp/kill.py", KILL_WHILE_HELD.encode())
    facts["typed"] = guest.marked("box; nisse-screen act type --text-stdin </tmp/sent >/dev/null; "
                                  "nisse-screen act key --key Return >/dev/null; sleep 3; cat /tmp/box.out")
    guest.vm.shot("40-typed.png")
    # A first act makes the devices exist, so that the watcher can open the keyboard before the drag.
    held = guest.marked("nisse-screen observe >/dev/null; nisse-screen act move 640 400 >/dev/null; python3 /tmp/kill.py")
    facts["ctrl_held_at_kill"] = held.endswith("HELD") and not held.endswith("NOT-HELD")
    facts["after_kill"] = guest.marked("box; printf a | nisse-screen act type --text-stdin >/dev/null; "
                                       "nisse-screen act key --key Return >/dev/null; sleep 3; cat /tmp/box.out")
    facts["denials"] = guest.marked("ausearch -m avc -ts boot 2>&1 | tail -5")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshots")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"screen_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user, "sent": TYPED, "steps": []}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    def say(text):
        print(text, flush=True)

    vm = start()
    try:
        if args.rpms:
            firstboot_check.login(vm, user, password)
            firstboot_check.install_rpms(vm, args.rpms)
            vm.close()              # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
        guest = Guest(vm, user, password)
        time.sleep(30)              # the setup is still starting when the console is ready
        stages = {"setup": lambda: walk(guest, facts, say), "login": lambda: log_in(guest, facts),
                  "lock": lambda: lock_and_unlock(guest, facts), "typing": lambda: type_and_kill(guest, facts)}
        run_stages([(name, do, PASSED[name]) for name, do in stages.items()], facts, say)
    finally:
        vm.close()
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: nisse-screen walked the setup, logged in, unlocked, typed exactly and left no key held")
    return 0


if __name__ == "__main__":
    sys.exit(main())
