#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A new person's way in, on an installed disk: the whole setup clicked through with every default, the login, and the first desktop, judged and photographed.

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/new_person_check.py --install-dir DIR --work W [--rpms FOLDER]

It exists because nothing else looked here: on 2026-12-25 AI Native, the default, came up on no installed computer (its service was never enabled, and every live check switched it on
by hand), then KDE's desktop crashed at the first login, and a permission box of Sunshine's covered the setup. Judged: the setup ends and hands over to the login screen; the desktop
is the one picked; Plasma's shell started once and no program crashed. The pictures in W are to be looked at.
"""
import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import screen_check  # noqa: E402
import vmserver  # noqa: E402

BEGIN = "act click 640 396"
PAGES = 22          # more than there are: it stops when the setup says it is done
DONE = "[ -e /etc/nisse-setup-done ] && echo yes"
PACKAGE = {"ai-native": "org.nisse.shell", "traditional": "org.kde.plasma.desktop", "handheld": "org.kde.plasma.desktop"}
STARTS = "journalctl -b --no-pager -o cat _UID=$(id -u $NAME) | grep -c 'Started plasma-plasmashell.service'"
CRASHES = "coredumpctl list --no-legend --no-pager 2>/dev/null | awk '{print $NF, $(NF-1)}'"


def judge(facts):
    """What is wrong with a run, one line each; empty when it passed."""
    problems = []
    if not facts.get("setup_done"):
        return ["the setup did not reach its end"]
    if facts.get("after_setup") != "greeter":
        problems.append(f"the setup did not hand over to the login screen ({facts.get('after_setup')})")
    if facts.get("name") != facts.get("user"):
        return problems + [f"the person was not logged in ({facts.get('name')})"]
    want = PACKAGE.get(facts.get("mode", ""))
    if want is None:
        problems.append(f"the setup left no answer about the desktop ({facts.get('mode')!r})")
    elif (facts.get("package") or PACKAGE["traditional"]) != want:
        problems.append(f"{facts['mode']} was picked, and {facts.get('package') or 'the plain desktop'} is what started")
    if facts.get("starts") != 1:
        problems.append(f"Plasma's shell started {facts.get('starts')} times at the first login")
    if facts.get("crashes"):
        problems.append("crashed: " + facts["crashes"].replace("\n", ", "))
    return problems


def walk(guest, facts):
    guest.screen("observe")
    for page in range(PAGES):
        guest.vm.shot(f"{page:02}.png")
        if guest.marked(DONE).endswith("yes"):
            break
        guest.screen(BEGIN if page == 0 else screen_check.NEXT)
        time.sleep(6)
    time.sleep(45)
    facts["setup_done"] = guest.marked(DONE).endswith("yes")
    facts["after_setup"] = guest.active().get("Class")


def first_desktop(guest, facts):
    guest.screen("observe")
    guest.screen("act click 640 400")   # the clock gives way to the password box
    time.sleep(4)
    guest.vm.shot("30-login.png")
    guest.screen("observe")
    guest.type_password()
    time.sleep(60)                      # longer than the watcher waits before it would switch the desktop itself
    guest.vm.shot("40-desktop.png")
    facts["name"] = guest.active().get("Name")
    facts["mode"] = guest.marked("nisse-shell-mode system-status").strip()
    facts["package"] = guest.marked("U kreadconfig6 --file plasmashellrc --group Shell --key ShellPackage").strip()
    starts = guest.marked(STARTS).strip()
    facts["starts"] = int(starts) if starts.isdigit() else starts
    facts["crashes"] = guest.marked(CRASHES).strip()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the pictures")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first (a service they newly enable is not enabled by an update)")
    ap.add_argument("--mem", type=int, default=4096)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"new_person_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    vm = start()
    try:
        if args.rpms:
            firstboot_check.login(vm, user, password)
            firstboot_check.install_rpms(vm, args.rpms)
            vm.close()                  # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
        guest = screen_check.Guest(vm, user, password)
        time.sleep(40)                  # the setup is still starting when the console is ready
        walk(guest, facts)
        if facts["setup_done"]:
            first_desktop(guest, facts)
    finally:
        vm.close()
    print("facts:", facts)
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: the setup ran to its end, and the first login came up in the desktop that was picked, started once, with nothing crashed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
