#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An installed computer takes a published test build over the air: joins the daily channel with the public command, updates, starts again, and is judged.

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/ota_check.py --install-dir DIR --work W [--joined]

It uses the real addresses, so what it proves is what a person's computer does. --joined: the image already follows daily, so the command is left out. Judged: the update ends well
and arms the way back, the next start is verified, every package of the channel that is installed is at the channel's version, and the person's desktop comes up.
"""
import argparse
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import livevm  # noqa: E402
import screen_check  # noqa: E402
import vmserver  # noqa: E402

JOIN = "curl -fsSL https://rnix90.github.io/nisse/join-daily.sh | sh"
STATE = "cat /var/lib/nisse/update/state"
BEHIND = "dnf -q --repo=nisse-daily --refresh repoquery --upgrades --qf '%{name} %{evr}\\n'"
OURS = "rpm -qa --qf '%{NAME}-%{VERSION}-%{RELEASE}\\n' 'nisse-*' | sort"


def value(text, key):
    found = re.findall(rf"^{key}=(.*)$", text, re.M)
    return found[-1].strip() if found else ""


def judge(facts):
    """What is wrong with a run, one line each; empty when it passed."""
    problems = []
    if not facts.get("joined"):
        return ["the computer did not join the channel: " + facts.get("join_said", "")[-300:]]
    if value(facts.get("after_update", ""), "state") != "pending-verify":
        return ["the update did not end well: " + (value(facts.get("after_update", ""), "message") or facts.get("after_update", "no state")[-300:])]
    if value(facts.get("after_start", ""), "last") != "verified":
        problems.append("the next start was not verified: " + facts.get("after_start", "")[-300:])
    if facts.get("behind", "?"):
        problems.append("still behind the channel: " + facts.get("behind", "?"))
    if facts.get("name") != facts.get("user"):
        problems.append("the person's desktop did not come up")
    if facts.get("failed_units"):
        problems.append("failed services: " + facts["failed_units"])
    return problems


def log_in(guest, facts):
    guest.screen("observe")
    guest.screen("act click 512 300")   # the clock gives way to the password box
    time.sleep(4)
    guest.screen("observe")
    guest.type_password()
    time.sleep(70)
    facts["name"] = guest.active().get("Name")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the pictures")
    ap.add_argument("--joined", action="store_true", help="the image follows daily by itself")
    ap.add_argument("--mem", type=int, default=4096)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"ota_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False, extra_args=("-vga", "none", "-device", "virtio-vga,xres=1024,yres=600"))

    vm = start()
    try:
        guest = screen_check.Guest(vm, user, password)
        guest.run("touch /etc/nisse-setup-done; nisse-shell-mode system ai-native")
        for _ in range(30):             # the virtual clock starts in November: signatures of today are only good once the network has set it
            if guest.marked("timedatectl show -p NTPSynchronized --value") == "yes":
                break
            time.sleep(2)
        facts["before"] = guest.marked(OURS)
        if not args.joined:
            facts["join_said"] = guest.marked(JOIN + " 2>&1 | tail -15", 900)
            print(facts["join_said"], flush=True)
        facts["joined"] = guest.marked("nisse-channel get; dnf repolist --enabled | grep -c nisse-daily").split() == ["daily", "1"]
        if facts["joined"]:
            print("updating", flush=True)
            began = time.time()
            facts["update_said"] = guest.marked("nisse-apply-updates run 2>&1 | tail -25", 3600)
            print(facts["update_said"], f"\n({(time.time() - began) / 60:.0f} minutes)", flush=True)
            facts["after_update"] = guest.marked(STATE)
            guest.run("sync")
            vm.close()                  # a guest restart hangs under WHPX (N-307): power-cycle
            time.sleep(3)
            vm = start()
            guest = screen_check.Guest(vm, user, password)
            time.sleep(25)
            log_in(guest, facts)
            vm.shot("after-update.png")
            for _ in range(30):
                facts["after_start"] = guest.marked(STATE)
                if value(facts["after_start"], "state") != "pending-verify":
                    break
                time.sleep(10)
            facts["behind"] = guest.marked(BEHIND, 300).strip()
            facts["after"] = guest.marked(OURS)
            # mcelog fails in these machines, which have no machine-check hardware (docs/install-harness.md)
            facts["failed_units"] = " ".join(guest.marked("systemctl --failed --no-legend --plain | cut -d' ' -f1 | grep -vx mcelog.service").split())
    finally:
        vm.close()
    old, new = set(facts.get("before", "").split()), set(facts.get("after", "").split())
    print("before: " + " ".join(sorted(old - new)) + "\nafter:  " + " ".join(sorted(new - old)))
    print("state:  " + facts.get("after_start", "").replace("\n", " "))
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: the test build arrived over the air, the start after it was verified, and the desktop is up")
    return 0


if __name__ == "__main__":
    sys.exit(main())
