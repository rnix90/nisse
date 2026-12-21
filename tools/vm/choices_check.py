# SPDX-License-Identifier: GPL-2.0-or-later
"""N-306h: on an installed disk, change a setup choice in the panel's Settings with an administrator's password.

Boots a copy of the test disk, walks setup, logs in, opens Settings and turns SSH login on through the Choices section,
typing the password into the system's own box; then asks again and leaves the box with Escape, once in each sudo mode.
The screenshots in --work are to be looked at: the box must show the choices action's own message.
"""
import argparse
import re
import sys
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageOps, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))

import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import polkit_confirm_check  # noqa: E402
import screen_check  # noqa: E402
import vmserver  # noqa: E402

# Positions on the 1280x800 desktop of the test disk after first login.
CLOSE_FIRST_WINDOWS = ((835, 591), (936, 150))
PANEL_PIN = (83, 776)
SETTINGS_TAB = (1112, 732)
MARGIN = (862, 400)             # inside the sidebar, over no control: scrolls the page
SWITCH_X = 1237                 # the switches' column
DROP_DOWN_X = 1070
# How far the page is scrolled is not predictable, so controls are found by a picture of their label (tools/vm/choices_labels).
LABEL_X = 880                   # where those pictures start: the labels begin at 872
LABELS = Path(__file__).resolve().parent / "choices_labels"

# What polkit was asked, off the bus: the first action id named after a CheckAuthorization call.
ASKED = """awk '/Member=CheckAuthorization/{on=1} on && /STRING "org\\./{print; exit}' /tmp/pk.log | cut -d'"' -f2"""

MESSAGE = "Changing a nisse choice needs an administrator's password.<br>$(command_line)"
# Asked from the person's own session, as any program of theirs would. What it prints: the boxes up, then pkexec's answer.
FORMATTED = r"""U systemd-run --user --collect --pipe --wait sh -c "pkexec /usr/bin/nisse-choices change ssh '<b>x</b>'; echo rc=\$?" >/tmp/refused.log 2>&1 &
sleep 10
pgrep -cf '^pkexec /usr/bin/nisse-choices change' || true
grep -ao 'rc=[0-9]*' /tmp/refused.log || true"""


def judge(facts):
    """What is wrong with a run, one line each; empty when it passed."""
    if facts.get("broke"):
        return [f"the check broke off at {facts['broke']}"]
    problems = []

    def need(ok, problem):
        if not ok:
            problems.append(problem)

    defaults = dict(re.findall(r"implicit (any|inactive|active):\s*(\S+)", facts.get("action", "")))
    need(defaults == {"any": "no", "inactive": "no", "active": "auth_admin"},
         f"the choices action is not installed as it should be: {defaults or 'not there'}")
    # polkit's own reading of it: it keeps only the last line of a message written over several
    message = re.search(r"message:[ \t]*(.*)", facts.get("action", ""))
    need(message and message.group(1).strip() == MESSAGE,
         f"the password box does not say what it should: {message.group(1) if message else 'no message'}")
    need(facts.get("before") == "false", f"SSH login was not off to begin with: {facts.get('before')}")
    need(facts.get("box"), "no password box was asked for")
    need(facts.get("after") == "true", f"after the password SSH login is not on: {facts.get('after')}")
    need(facts.get("authorized") == "org.nisse.choices.change",
         f"polkit was not asked for the choices action: {facts.get('authorized') or 'nothing seen'}")
    need(facts.get("person") == "true", f"asked as the person, SSH login is not on: {facts.get('person')}")
    need(facts.get("second_box"), "a second change did not ask again")
    need(facts.get("after_escape") == "true", f"leaving the box with Escape changed SSH login: {facts.get('after_escape')}")
    need(facts.get("closed"), "Escape did not close the password box")
    need(facts.get("mode") == "limited", f"the AI's rights were not set to limited: {facts.get('mode')}")
    need(facts.get("limited_box"), "in limited mode the change did not ask")
    need(facts.get("after_limited") == "true", f"in limited mode Escape changed SSH login: {facts.get('after_limited')}")
    need(facts.get("limited_closed"), "in limited mode Escape did not close the password box")
    # the box draws the command as formatted text, so such a request must never get a box
    need(facts.get("formatted") == "refused", f"a change with formatting in it: {facts.get('formatted') or 'not tried'}")
    need(facts.get("wheel") == "nothing", f"scrolling over a drop-down: {facts.get('wheel')}")
    return problems


def plain(image):
    """IMAGE without its colors: gray, stretched from its darkest to its brightest, so that a tint does not count."""
    return ImageOps.autocontrast(image.convert("L"))


def locate(screen, label):
    """The height of the middle of LABEL (a picture of it) on SCREEN, or None."""
    width, height = label.size
    label, screen = plain(label), screen.convert("L")
    best = None
    for y in range(screen.height - height):
        difference = ImageChops.difference(plain(screen.crop((LABEL_X, y, LABEL_X + width, y + height))), label)
        off = ImageStat.Stat(difference).mean[0]
        if best is None or off < best[0]:
            best = (off, y)
    return best[1] + height // 2 if best and best[0] < 8 else None


def drive(guest, facts, say):
    def click(where):
        guest.screen("observe")
        guest.screen(f"act click {where[0]} {where[1]}")

    def scroll(where, notches):
        guest.screen("observe")
        guest.screen(f"act scroll {where[0]} {where[1]} --dy {notches}")

    def status():
        return guest.marked("/usr/libexec/nisse/nisse-ssh-setup status").strip()

    def seen(name):
        return locate(Image.open(guest.vm.shot("look.png")), Image.open(LABELS / f"{name}.png"))

    def asked_by_clicking(picture):
        click((SWITCH_X, ssh_at))
        time.sleep(6)
        guest.vm.shot(picture)
        return bool(asking(f"after the click ({picture})"))

    def asking(when):
        """The password requests running now, said so that a failed run shows which step left one."""
        running = guest.marked("pgrep -af '^/usr/bin/pkexec /usr/bin/nisse-choices change' || true").strip()
        say(f"asking {when}: {running or 'nothing'}")
        return running

    def leave():
        guest.screen("observe")
        polkit_confirm_check.press(guest.vm, ["esc"])   # the screen tools are refused while the box is up (N-812d)
        say("Escape pressed")
        time.sleep(6)
        return not asking("after Escape")

    for where in CLOSE_FIRST_WINDOWS:
        click(where)
        time.sleep(2)
    click(PANEL_PIN)
    time.sleep(5)
    click(SETTINGS_TAB)
    time.sleep(4)
    # scrolled before the lists are in, the page stops where it then ends
    guest.run("for i in $(seq 90); do pgrep -f 'nisse-(choices|extras) list' >/dev/null || break; sleep 1; done; sleep 3")
    ssh_at = None
    for _ in range(40):
        ssh_at = seen("ssh")
        # low enough that the choice above it is in view too, high enough that it is not cut off
        if ssh_at and 300 <= ssh_at <= 640:
            break
        scroll(MARGIN, -2 if ssh_at and ssh_at < 300 else 2)
        time.sleep(1)
        ssh_at = None
    if not ssh_at:
        raise RuntimeError("the SSH choice was not found in Settings")
    time.sleep(2)
    ssh_at = seen("ssh")
    guest.vm.shot("50-choices.png")
    say("settings are open")

    facts["action"] = guest.marked("pkaction --action-id org.nisse.choices.change --verbose")
    # N-901j: SSH login starts On now, so put it Off through the engine first (a harness disk has the password box switched off); the
    # click below then turns it On and asks for the password, as before.
    guest.run("sudo nisse-choices change ssh false >/dev/null 2>&1")
    facts["before"] = status()
    guest.run("(timeout 60 busctl monitor org.freedesktop.PolicyKit1 >/tmp/pk.log 2>&1 &); sleep 2")
    facts["box"] = asked_by_clicking("51-box.png")
    facts["authorized"] = guest.marked(ASKED).strip()
    if not facts["box"]:
        return                          # the password must not be typed into whatever is there instead
    # the person's own keys (N-812d), under the Dvorak desktop layout screen_check.log_in gave the session
    dvorak = "dvorak" in screen_check.VARIANT
    polkit_confirm_check.press(guest.vm, polkit_confirm_check.key_names(guest.password, dvorak=dvorak))
    time.sleep(10)
    facts["after"] = status()
    facts["person"] = guest.marked("U /usr/libexec/nisse/nisse-ssh-setup status").strip()
    guest.vm.shot("52-on.png")
    say(f"changed: {facts['after']}")

    facts["second_box"] = asked_by_clicking("53-box-again.png")
    facts["closed"] = leave()
    facts["after_escape"] = status()
    guest.vm.shot("54-not-changed.png")

    guest.run("nisse-choices change sudo-mode limited")
    facts["mode"] = guest.marked("/usr/sbin/nisse-sudo-mode status").strip()
    facts["limited_box"] = asked_by_clicking("55-box-limited.png")
    facts["limited_closed"] = leave()
    facts["after_limited"] = status()

    said = guest.marked(FORMATTED).split()
    asking("after a request with formatting in it")
    facts["formatted"] = "refused" if said == ["0", "rc=127"] else f"not refused before a box: {said}"
    if said[:1] != ["0"]:
        leave()

    # a drop-down that followed the wheel would ask for a password; the page scrolls instead
    before = guest.marked("/usr/libexec/nisse/nisse-sunshine-setup status start").strip()
    asking("before the wheel")
    start_at = seen("start-sunshine")
    if not start_at:
        facts["wheel"] = "the Start Sunshine choice was not in view"
        return
    # its drop-down sits under the label; At Login is the first option, so a followed notch would change it
    scroll((DROP_DOWN_X, start_at + 28), 2)
    time.sleep(5)
    asked = bool(asking("after the wheel"))
    after = guest.marked("/usr/libexec/nisse/nisse-sunshine-setup status start").strip()
    guest.vm.shot("56-scrolled.png")
    moved = seen("start-sunshine") != start_at
    facts["wheel"] = ("a change was asked for" if asked else f"{before} became {after}" if after != before
                      else "nothing" if moved else "the page did not scroll")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshots")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"choices_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user, "steps": []}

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
        guest = screen_check.Guest(vm, user, password)
        time.sleep(30)              # the setup is still starting when the console is ready
        stages = [(name, do, screen_check.PASSED.get(name, lambda facts: True)) for name, do in (
            ("setup", lambda: screen_check.walk(guest, facts, say)),
            ("login", lambda: screen_check.log_in(guest, facts)),
            ("choices", lambda: drive(guest, facts, say)))]
        screen_check.run_stages(stages, facts, say)
    finally:
        vm.close()
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: the Choices section in Settings turned SSH login on with the password in the system's box (the choices action), "
          "showed it on as the person, left it alone on Escape in both sudo modes, refused a request with formatting in "
          "it before any box, and scrolling changed nothing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
