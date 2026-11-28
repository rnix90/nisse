# SPDX-License-Identifier: GPL-2.0-or-later
"""The checks of the 2026-11-28 batch on the rebuilt ISO, in one live Plasma session (N-515, N-515a, N-515c, N-516, N-516b, N-517, N-507b).

    1  sshd is not enabled and nothing listens on port 22 (N-517)
    2  the live desktop has the Install Claude Code and Install to Hard Drive launchers (N-515a)
    3  Chromium is the default for web links, as the system-wide mimeapps.list says (N-507b)
    4  the welcome tour did not open by itself on live media (N-515)
    5  the Claude Code setup window opens from the desktop launcher's command; KWin names its window (N-515c, N-516b)
    6  the installer window (liveinst): its text says nisse, and KWin names its window, so a taskbar match can be judged (N-516, N-516b)
    Pictures: the desktop, the setup window, the installer, in OUTDIR.

Usage: python tools/vm/newiso_check.py ISO OUTDIR(no spaces in the path)
"""
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402


def main(iso, out):
    vm = livevm.Vm(iso, out)
    results = []
    notes = []

    def check(name, ok, detail=""):
        results.append((name, ok, detail))
        print(("ok   " if ok else "FAIL ") + name + (f"  [{detail}]" if detail and not ok else ""), flush=True)

    try:
        vm.login()
        vm.prepare_session()
        vm.true_colors()
        time.sleep(10)  # the autostart entries of the session have run by now

        text, _ = vm.sh("systemctl is-enabled sshd.service 2>&1; echo listening=$(ss -Hltn 2>/dev/null | grep -Ec ':22[[:space:]]')", 30)
        check("sshd is not enabled", re.search(r"^(disabled|masked|not-found)", text, re.M) is not None, text.strip()[-80:])
        check("nothing listens on port 22", "listening=0" in text, text.strip()[-80:])

        text, _ = vm.sh("ls ~/Desktop 2>&1", 30)
        check("the live desktop has the Install Claude Code launcher", "nisse-install-claude-code.desktop" in text, text.strip()[-120:])
        check("and Install to Hard Drive beside it", "liveinst.desktop" in text, text.strip()[-120:])
        vm.shot("desktop.png")

        text, _ = vm.sh("gio mime x-scheme-handler/https 2>&1 | head -3; grep -c chromium-browser /etc/xdg/mimeapps.list", 30)
        check("Chromium is the default for web links", "chromium" in text.lower(), text.strip()[-160:])

        text, _ = vm.sh("pgrep -fa 'nisse-welcome' | grep -v pgrep | head -3; echo n=$(pgrep -fc 'nisse-welcome --tour')", 30)
        check("the welcome tour did not open by itself on live media", "n=0" in text, text.strip()[-120:])

        # KWin's own description of every window (class, desktop file name, caption), through the bus; saved whole so it can be read afterwards
        kwin = (
            "busctl --user call org.kde.KWin /KWin org.kde.KWin supportInformation > /tmp/kwin.raw 2>&1; "
            "sed 's/\\\\n/\\n/g' /tmp/kwin.raw > /tmp/kwin.txt; wc -l < /tmp/kwin.txt; "
            "grep -n -i -E 'desktopFile|resourceClass|caption' /tmp/kwin.txt | head -80"
        )

        vm.bg("nisse-welcome --claude")
        time.sleep(12)
        vm.shot("claude-setup.png")
        text, _ = vm.sh(kwin, 60)
        notes.append("KWin about the windows with the setup window open:\n" + text)
        check("the setup window is open and KWin knows it", "Claude Code Setup" in text, text.strip()[-200:])
        m = re.search(r"desktopFileName[^\n]*?(nisse-claude-setup)", text)
        check("its desktop file name is nisse-claude-setup (what the taskbar matches)", m is not None, "see the KWin notes below")
        vm.sh("pkill -x nisse-welcome", 20)

        vm.bg("nisse-welcome --tour")
        time.sleep(12)
        vm.shot("tour.png")
        vm.sh("pkill -x nisse-welcome", 20)

        vm.bg("liveinst")
        time.sleep(60)
        vm.shot("installer.png")
        text, _ = vm.sh(kwin, 60)
        notes.append("KWin about the windows with the installer open:\n" + text)
        text2, _ = vm.sh("zcat /usr/share/cockpit/anaconda-webui/index.js.gz | grep -c 'Welcome to nisse'", 30)
        check("the installer's page bundle says nisse in its welcome title", re.search(r"^[1-9]\d*\s*$", text2, re.M) is not None, text2.strip()[-80:])
    finally:
        vm.close()
    print()
    for n in notes:
        print(n)
    failed = [r for r in results if not r[1]]
    print(f"\n{len(results) - len(failed)} of {len(results)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
