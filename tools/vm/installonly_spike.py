# SPDX-License-Identifier: GPL-2.0-or-later
"""N-901e spike: what does the live session cost at 4 GB, and what would an install-only start save?

Boots the nisse ISO under QEMU with 4096 MB (the mini PC's memory), then measures, in the live session:
  A  the idle desktop: memory in use (MemTotal - MemAvailable) and the biggest processes, and the time from power-on to the desktop;
  B  with the installer window open (liveinst: Anaconda's WebUI, cockpit and a Firefox kiosk window);
  C  B with the Plasma-only processes stopped (plasmashell, krunner, baloo, the panel, the daemon and the other session helpers): a proxy
     for a start that runs only a compositor and the installer. It is not a real install-only session, only what that would free.
No install is made. Usage: python tools/vm/installonly_spike.py ISO OUTDIR(no spaces in the path)
"""
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402

# the session-only processes an install-only start would not run (the compositor, SDDM and the installer stay)
PLASMA_ONLY = ("plasmashell", "krunner", "baloo_file", "baloo_file_extractor", "kdeconnectd", "kalendarac", "xdg-desktop-portal-kde",
               "nisse-panel", "nisse-daemon", "nisse-tour", "kactivitymanagerd", "org_kde_powerdevil", "kscreen_backend_launcher",
               "polkit-kde-authentication-agent-1", "evolution-data-server", "akonadi_control", "kwalletd6", "ksmserver", "kaccess",
               "klipper", "kdeconnect-indicator", "ksystemstats", "kded6")


def sh(vm, cmd, timeout=120):
    """The output of a command on the guest (livevm.Vm.run returns the output and the exit code)."""
    return vm.run(cmd, timeout)[0]


def used_mb(vm):
    out = sh(vm, "grep -E '^(MemTotal|MemAvailable):' /proc/meminfo")
    vals = {k: int(v) for k, v in re.findall(r"(MemTotal|MemAvailable):\s+(\d+) kB", out)}
    return (vals["MemTotal"] - vals["MemAvailable"]) // 1024, vals["MemTotal"] // 1024


def top(vm, n=12):
    return sh(vm, f"ps -eo rss=,comm= --sort=-rss | head -{n} | awk '{{printf \"%6d MB  %s\\n\", $1/1024, $2}}'")


def main(iso, out):
    t0 = time.time()
    vm = livevm.Vm(iso, out, mem=4096)
    try:
        vm.login()
        vm.prepare_session()
        t_desktop = time.time() - t0
        time.sleep(30)                                   # let the session settle
        a, total = used_mb(vm)
        print(f"A idle desktop: {a} MB used of {total} MB; power-on to desktop {t_desktop:.0f} s", flush=True)
        print(top(vm), flush=True)
        t1 = time.time()
        vm.bg("liveinst >/tmp/liveinst.log 2>&1")
        for _ in range(60):
            time.sleep(5)
            if sh(vm, "pgrep -f 'firefox|webui-desktop' | head -1").strip().isdigit():
                break
        time.sleep(40)                                   # the page loads
        t_installer = time.time() - t1
        b, _ = used_mb(vm)
        print(f"B with the installer open: {b} MB used ({b - a:+d} MB); the installer took {t_installer:.0f} s to be up", flush=True)
        print(top(vm), flush=True)
        vm.shot("installer.png")
        freed = sh(vm, "for p in " + " ".join(PLASMA_ONLY) + "; do pkill -x $p 2>/dev/null; done; sleep 8; true")
        time.sleep(10)
        c, _ = used_mb(vm)
        print(f"C installer with the Plasma-only processes stopped: {c} MB used ({c - b:+d} MB against B, {c - a:+d} MB against A)", flush=True)
        print(top(vm), flush=True)
        vm.shot("installer-alone.png")
        print("installer log tail:", sh(vm, "tail -3 /tmp/liveinst.log"), flush=True)
    finally:
        vm.close()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
