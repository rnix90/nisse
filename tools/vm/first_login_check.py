#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What opens by itself at a person's first login, on a small screen, with a private network picked: photographed and judged.

    python tools/vm/install_disk.py ISO --out DIR --wizard          (once: install, and leave the first boot unused)
    python tools/vm/first_login_check.py --install-dir DIR --work W --rpms FOLDER [--size 1024x600] [--mode ai-native] [--network warp]

It exists because Bert's first login on the mini PC (2026-12-26) opened a terminal, a password box and Cloudflare WARP's own window on top of each other, and AI Native, which had
been picked, was not there and nothing said why. FOLDER holds the RPMs under test and, for `warp`, Cloudflare's own package. Nobody is signed in to anything: the sign-in box is
opened, photographed and canceled. The pictures in W are to be looked at.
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

# programs whose window would be on the screen by itself; nisse's own setup window (nisse-welcome) is meant to be there
WINDOWS = ("konsole", "warp-taskbar", "kdialog", "pkexec")
RUNNING = "ps -u $NAME -o comm= ; ps -C pkexec -o comm="
# every notice of the session, title and words, from the bus itself
LISTEN = ("U sh -c 'setsid dbus-monitor --session \"interface=org.freedesktop.Notifications,member=Notify\" > /tmp/notices.txt 2>&1 &'")


def judge(facts):
    """What is wrong with a first login, one line each; empty when it passed."""
    problems = []
    for name in WINDOWS:
        if name in facts.get("running", []):
            problems.append(f"{name} was started by itself")
    notices = facts.get("notices", "")
    if facts.get("too_narrow") and "AI Native Can't Start on This Screen" not in notices:
        problems.append("nothing said why AI Native is not there")
    if facts.get("network") != "none" and "You picked it in setup" not in notices:
        problems.append("nothing offered the private network's sign-in")
    if facts.get("network") != "none" and facts.get("offer_over_setup"):
        problems.append("the private network's notice came while nisse's setup window was open")
    if facts.get("network") == "warp" and not facts.get("asked_team"):
        problems.append("the sign-in did not ask for the team")
    return problems


def prepare(vm, user, password, rpms, mode, network):
    """The new packages, and the answers setup would have left; the setup itself is walked by new_person_check.py."""
    firstboot_check.login(vm, user, password)
    server = firstboot_check.serve_folder(rpms)
    try:
        url = f"http://10.0.2.2:{server.server_address[1]}"
        names = " ".join(f"'{r.name}'" for r in sorted(Path(rpms).glob("*.rpm")))
        out, code = vm.run(f"mkdir -p /tmp/rpms && cd /tmp/rpms && for f in {names}; do curl -sSfO \"{url}/$f\" || break; done"
                           f" && S dnf -y --nogpgcheck install {names} > /tmp/dnf.log 2>&1; r=$?; tail -5 /tmp/dnf.log; cd ~; (exit $r)", 900)
        if code != 0:
            raise RuntimeError("the RPMs did not install:\n" + out[-1500:])
    finally:
        server.shutdown()
    vm.run(f"S touch /etc/nisse-setup-done; S nisse-shell-mode system {mode}; S /usr/libexec/nisse/nisse-private-network-setup {network}; S sync", 120)


def first_login(guest, facts, width, height):
    vm = guest.vm
    guest.screen("observe")
    guest.screen(f"act click {width // 2} {height // 2}")   # the clock gives way to the password box
    time.sleep(4)
    vm.shot("00-login.png")
    guest.screen("observe")
    guest.type_password()
    for _ in range(30):
        if guest.active().get("Name") == facts["user"]:
            break
        time.sleep(1)
    guest.run(LISTEN)
    seen, start = set(), time.time()
    for after in (10, 20, 35, 50, 75):
        time.sleep(max(0, start + after - time.time()))
        vm.shot(f"{after:02}-seconds.png")
        seen.update(line.strip() for line in guest.marked(RUNNING).splitlines() if line.strip())
    facts["running"] = sorted(n for n in seen if n in WINDOWS)
    facts["setup_window"] = "nisse-welcome" in seen
    if facts["setup_window"]:
        facts["offer_over_setup"] = "You picked it in setup" in guest.marked("cat /tmp/notices.txt")
        guest.run("pkill -u $NAME -x nisse-welcome")          # the person closes it
        time.sleep(12)
        vm.shot("79-first-notice.png")
        time.sleep(32)                  # the reason AI Native is not there comes after the private network's offer
    vm.shot("80-notices.png")
    facts["notices"] = guest.marked("grep string /tmp/notices.txt")


def sign_in_box(guest, facts):
    """Opens what the notice's button opens, and cancels it."""
    guest.run("U sh -c 'setsid /usr/libexec/nisse/nisse-private-network-window >/dev/null 2>&1 &'")
    time.sleep(8)
    guest.vm.shot("90-sign-in.png")
    facts["asked_team"] = "team name" in guest.marked("ps -C kdialog -o args=")
    guest.run("pkill -u $NAME -x kdialog")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True, help="the --out folder of install_disk.py --wizard")
    ap.add_argument("--work", required=True, help="a local folder for the overlay and the pictures")
    ap.add_argument("--rpms", required=True, help="the RPMs to install first, with Cloudflare's own for warp")
    ap.add_argument("--size", default="1024x600")
    ap.add_argument("--mode", default="ai-native", choices=("ai-native", "traditional"))
    ap.add_argument("--network", default="warp", choices=("none", "tailscale", "warp", "vpn"))
    ap.add_argument("--mem", type=int, default=4096)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"first_login_check: the work folder {args.work} is on a network drive; use a local one")
    width, height = (int(n) for n in args.size.split("x"))
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())
    facts = {"user": user, "network": args.network, "too_narrow": args.mode == "ai-native" and width < 1080}

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False, extra_args=("-vga", "none", "-device", f"virtio-vga,xres={width},yres={height}"))

    vm = start()
    try:
        prepare(vm, user, password, args.rpms, args.mode, args.network)
        vm.close()                      # a guest restart hangs under WHPX (N-307): power-cycle
        time.sleep(3)
        vm = start()
        guest = screen_check.Guest(vm, user, password)
        time.sleep(25)
        first_login(guest, facts, width, height)
        if args.network == "warp":
            sign_in_box(guest, facts)
    finally:
        vm.close()
    print("facts:", facts)
    problems = judge(facts)
    for problem in problems:
        print("FAIL: " + problem)
    if problems:
        return 1
    print("PASS: nothing opened by itself at the first login but nisse's own setup, and what was picked and is not there is explained")
    return 0


if __name__ == "__main__":
    sys.exit(main())
