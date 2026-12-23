# SPDX-License-Identifier: GPL-2.0-or-later
"""N-901e / N-901n: boot the ISO's "Install nisse" row (hotkey i) and check that the session is the installer ALONE, not the live Plasma desktop.

Found 2026-12-23 on a real USB stick: the row started the live desktop, because nisse-install-mode only knew /etc/sddm.conf and the image uses Plasma Login Manager.
This checks the real thing on a booted image: after pressing i at the boot menu and waiting for the session, plasmashell must NOT run, kwin_wayland and the installer
(liveinst / the Anaconda WebUI) must, and a screenshot is saved for a person to look at.

Usage: python tools/vm/install_row_check.py ISO OUTDIR(no spaces in the path)
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402


def running(vm, pattern):
    out, _ = vm.run(f"pgrep -f '{pattern}' | head -3", 20)
    return [line.strip() for line in out.splitlines() if line.strip().isdigit()]


def main(iso, out):
    vm = livevm.Vm(iso, out, mem=4096)
    verdict = 1
    try:
        vm.expect("BdsDxe: starting", 90)
        s = vm._connect(vm.mon_port)
        time.sleep(3)
        s.sendall(b"sendkey i\n")  # the hotkey of the "Install nisse" row
        time.sleep(1)
        s.close()
        vm.expect("login:", 420)
        vm.send("liveuser\n")
        time.sleep(4)
        vm.run("export HOME=/home/liveuser; cd ~", 30)
        cmdline, _ = vm.run("cat /proc/cmdline", 20)
        has_word = "nisse.install" in cmdline
        print("kernel line has nisse.install:", has_word, flush=True)
        time.sleep(90)  # the installer's WebUI takes a while to come up
        vm.shot("install-row.png")
        plasma = running(vm, "^plasmashell")
        kwin = running(vm, "^kwin_wayland")
        installer = running(vm, "liveinst") + running(vm, "anaconda") + running(vm, "slitherer")
        sess, _ = vm.run("grep -h '^Session=' /etc/plasmalogin.conf 2>&1; ls /usr/share/wayland-sessions | tr '\\n' ' '", 20)
        print("plasmashell:", plasma, "kwin_wayland:", kwin, "installer:", installer, flush=True)
        print("login config session:", sess.strip().replace("\n", " | "), flush=True)
        ok = has_word and not plasma and bool(kwin) and bool(installer)
        print("RESULT:", "PASS: the Install row starts the installer alone" if ok else "FAIL", flush=True)
        verdict = 0 if ok else 1
    finally:
        vm.close()
    sys.exit(verdict)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
