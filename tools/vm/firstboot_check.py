#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-306f, N-306g: a REAL first boot of an installed nisse disk, judged. Does the setup get every choice, ask for no password and
run alone?

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/firstboot_check.py --install-dir DIR --work W   (as often as wanted: the disk is only read, through an overlay)
    ... --rpms FOLDER    first install the RPMs of FOLDER in the guest and start it again, to test a fix without a new ISO

The setup wizard starts by itself before any login. This logs in on the serial console beside it, waits for the line the choices
page writes ("loaded N choices") and refuses: fewer choices than the image has first-boot manifests, a listing that failed or
timed out, a password box (polkit's helper running), a failed authorization by the setup's user, and anything meant for a person
that was started for it (a nisse service or program, KDE Connect, Discover's update notifier). A screenshot is saved as
firstboot.png in the work folder. W must be on a local disk. Exit 0 when the first boot passes, 1 when not.
"""
import argparse
import functools
import http.server
import re
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import livevm  # noqa: E402
import vmserver  # noqa: E402

SETUP_USER = "nisse-setup"
LOADED = re.compile(r"loaded (\d+) choices")
FAILED_LISTING = re.compile(r'No install choices: "([^"]*)"')
PASSWORD_HELPER = "polkit-agent-helper"
JOURNAL = ("journalctl -b --no-pager -o short-monotonic | grep -E "
           "'No install choices|loaded [0-9]+ choices|FAILED to authenticate' | cut -c1-400")
PROCESSES = "ps -eo user:14,pid,etimes,args | grep '[p]olkit-agent-helper' | cut -c1-200"
STARTED = ("journalctl -b --no-pager -o short-monotonic _UID=$(id -u nisse-setup) | grep -E 'Start(ed|ing) ' | cut -c1-300")
RUNNING = "ps -u nisse-setup -o user:14,pid,args --no-headers | cut -c1-200"
UNIT = re.compile(r"Start(?:ed|ing) (\S+?\.(?:service|scope))")
NOT_FOR_THE_SETUP = ("nisse", "kdeconnect", "discover", "Sunshine")      # in a unit's name
OF_THE_SETUP = ("app-nisse\\x2dsetup@", "org.nisse.setup")      # the wizard's own units
PROGRAMS_OF_THE_SETUP = ("nisse-setup", "nisse-choices", "nisse-extras")
OTHER_PROGRAMS = ("kdeconnectd", "DiscoverNotifier", "sunshine")
COUNT = "grep -l '^stage = \"firstboot\"' /usr/share/nisse/choices.d/*.toml | wc -l"


def strays(started, running):
    """What was started for the setup's account that is meant for a person. `started` is that account's journal lines about units
    starting (a service that ran and exited shows only there); `running` its processes (a program started over D-Bus may have no
    unit of its own)."""
    units = set()
    for unit in UNIT.findall(started):
        if any(word in unit for word in NOT_FOR_THE_SETUP) and not any(own in unit for own in OF_THE_SETUP):
            units.add(unit)
    programs = set()
    for line in running.splitlines():
        for word in line.split()[2:]:
            name = word.rsplit("/", 1)[-1]
            wanted = name.startswith("nisse-") and not name.startswith(PROGRAMS_OF_THE_SETUP)
            if wanted and word.startswith("/") or name in OTHER_PROGRAMS:
                programs.add(name)
    return ([f"the setup account started {unit}" for unit in sorted(units)]
            + [f"{name} is running in the setup account" for name in sorted(programs)])


def judge(journal, processes, expected, started="", running=""):
    """The problems with a first boot (empty when it passed). `journal` and `processes` are the guest's own output."""
    problems = []
    if expected < 1:
        return ["the image has no first-boot choice manifests to expect: the check is looking in the wrong place"]
    for why in FAILED_LISTING.findall(journal):
        problems.append(f"the setup could not list the choices: {why}")
    loaded = [int(n) for n in LOADED.findall(journal)]
    if not loaded:
        problems.append("the setup never said how many choices it loaded")
    elif any(n != expected for n in loaded):
        problems.append(f"the setup loaded {min(loaded)} of {expected} choices")
    if PASSWORD_HELPER in processes:
        problems.append("a password box is open during the setup (polkit's password helper is running)")
    for line in journal.splitlines():
        if "FAILED to authenticate" in line and f"unix-user:{SETUP_USER})" in line:
            problems.append("the setup asked for an authorization nobody gave: " + line.split("action ", 1)[-1].split(" ")[0])
    return problems + strays(started, running)


def read_count(output):
    """The number a `wc -l` printed on the serial console, among the echo of the command and the prompt."""
    numbers = [line.strip() for line in output.splitlines() if line.strip().isdigit()]
    return int(numbers[-1]) if numbers else 0


def login(vm, user, password, boot_timeout=600):
    vm.expect("login:", boot_timeout)
    vm.send(f"{user}\n")
    vm.expect("assword", 60)
    time.sleep(1)
    vm.send(f"{password}\n")
    time.sleep(6)
    vm.run(f"PW='{password}'; S(){{ printf '%s\\n' \"$PW\" | sudo -S -p '' \"$@\"; }}; history -c", 60)


def serve_folder(folder):
    """A loopback web server for FOLDER; the guest reaches it as 10.0.2.2. Returns the server."""
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(folder))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def install_rpms(vm, folder, say=print):
    rpms = sorted(Path(folder).glob("*.rpm"))
    if not rpms:
        raise FileNotFoundError(f"no RPMs in {folder}")
    server = serve_folder(folder)
    try:
        url = f"http://10.0.2.2:{server.server_address[1]}"
        names = " ".join(f"'{r.name}'" for r in rpms)
        output, code = vm.run(f"mkdir -p /tmp/rpms && cd /tmp/rpms && for f in {names}; do curl -sSfO \"{url}/$f\" || break; done "
                              f"&& S rpm -Uvh --force {names}; r=$?; cd ~; (exit $r)", 600)
        if code != 0:
            raise RuntimeError("the RPMs did not install:\n" + output[-1500:])
        say(f"installed {len(rpms)} RPMs in the guest")
        vm.run("sync", 60)
    finally:
        server.shutdown()


def check(vm, work, wait=240, settle=20, say=print):
    """Wait for the setup to list its choices, give a late password box or refusal time to appear, then judge."""
    expected = read_count(vm.run(COUNT, 60)[0])
    end = time.time() + wait
    while True:
        journal = vm.run(f"S {JOURNAL}", 90)[0]
        if LOADED.search(journal) or time.time() >= end:
            break
        time.sleep(5)
    processes = vm.run(PROCESSES, 60)[0]
    time.sleep(settle)
    journal = vm.run(f"S {JOURNAL}", 90)[0]
    processes += vm.run(PROCESSES, 60)[0]
    started = vm.run(f"S {STARTED}", 90)[0]
    running = vm.run(f"S {RUNNING}", 60)[0]
    say(f"screenshot: {vm.shot('firstboot.png')}")
    # the console echoes the commands back: only the guest's own lines count
    journal = "\n".join(line for line in journal.splitlines() if line.startswith("["))
    processes = "\n".join(line for line in processes.splitlines() if line.startswith("root "))
    started = "\n".join(line for line in started.splitlines() if line.startswith("["))
    running = "\n".join(line for line in running.splitlines() if line.startswith(SETUP_USER + " "))
    if not started or not running:
        return expected, ["could not read what the setup account started: the check is looking in the wrong place"]
    return expected, judge(journal, processes, expected, started, running)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the screenshot")
    ap.add_argument("--rpms", help="a folder of RPMs to install in the guest first")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"firstboot_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    vm = livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)
    try:
        login(vm, user, password)
        if args.rpms:
            install_rpms(vm, args.rpms)
            vm.close()              # a guest restart hangs under WHPX (N-307): power-cycle, which the setup, unfinished, starts again after
            time.sleep(3)
            vm = livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)
            login(vm, user, password)
        expected, problems = check(vm, work)
    finally:
        vm.close()
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print(f"PASS: the first-boot setup loaded all {expected} choices, asked for no password and ran nothing meant for a person")
    return 0


if __name__ == "__main__":
    sys.exit(main())
