# SPDX-License-Identifier: GPL-2.0-or-later
"""Live check of the AI Native shell (N-940): boots an ISO, puts the built nisse-shell files (a tarball of the RPM's /usr tree) in the live user's own folders,
switches to the shell and takes screenshots.

  1  the stock desktop with a terminal window (proves windows survive the switch)
  2  the three columns after `plasmashell --replace`, with the panel pinned over the third column
  3  two notifications sent over D-Bus (they should reach New Messages when the daemon runs with the AI Native choice on)
  4  the same terminal pid after the switch

Usage: python tools/vm/shell_check.py ISO OUTDIR(no spaces) NSROOT.tgz
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402

results = []


def note(name, value):
    results.append((name, value))
    print(f"[shell_check] {name}: {value}", flush=True)


def pid_of(vm, name):
    out, _ = vm.sh(f"pgrep -x {name} | head -1", 20)
    for line in out.splitlines():
        if line.strip().isdigit():
            return line.strip()
    return ""


def main(iso, out, tarball):
    vm = livevm.Vm(iso, out, mem=4096)
    try:
        vm.login()
        vm.prepare_session()
        vm.bg("konsole")
        time.sleep(8)
        term0 = pid_of(vm, "konsole")
        vm.shot("1-stock.png")
        vm.put("/tmp/ns.tgz", Path(tarball).read_bytes())
        vm.sh(
            "mkdir -p ~/ns ~/.local/share/plasma ~/.local/share/nisse/shell && tar xzf /tmp/ns.tgz -C ~/ns"
            " && cp -r ~/ns/usr/share/plasma/* ~/.local/share/plasma/ && cp -r ~/ns/usr/share/nisse/shell/widgets ~/.local/share/nisse/shell/",
            60,
        )
        listing, _ = vm.sh("ls ~/.local/share/plasma/shells ~/.local/share/plasma/plasmoids ~/.local/share/nisse/shell/widgets | tr '\\n' ' '", 20)
        note("installed", listing)
        vm.sh("kwriteconfig6 --file plasmashellrc --group Shell --key ShellPackage org.nisse.shell", 30)
        vm.run(
            ". /tmp/env.sh; export QML_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml QML2_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml;"
            " (setsid nohup plasmashell --replace > /tmp/ps-ai.log 2>&1 &) ; sleep 1",
            30,
        )
        time.sleep(30)
        log, _ = vm.sh("tail -30 /tmp/ps-ai.log", 20)
        note("plasmashell log tail", log.replace("\n", " | ")[-900:])
        note("plasmashell alive", pid_of(vm, "plasmashell") or "NO")
        vm.shot("2-shell-no-panel.png")
        # the terminal proved windows survive; close it so it does not cover the columns in the pictures
        term = pid_of(vm, "konsole")
        term1 = term
        note("terminal survived", f"{term0}->{term1} same={term0 == term1 and bool(term1)}")
        if term:
            vm.sh(f"kill {term}", 20)
        # the panel of this ISO may be older than the one built here: stop it (this is the throwaway live session) and start the built one pinned
        old = pid_of(vm, "nisse-panel")
        if old:
            vm.sh(f"kill {old}", 20)
            time.sleep(2)
        # the daemon of this ISO is older too: the built one feeds New Messages from the notifications
        for name in ("nisse-daemon",):
            pid = pid_of(vm, name)
            if pid:
                vm.sh(f"kill {pid}", 20)
        time.sleep(2)
        vm.sh("kwriteconfig6 --file nisse-shell.conf --group x --key y z >/dev/null 2>&1; mkdir -p ~/.config/nisse; true", 20)
        vm.bg("$HOME/ns/usr/bin/nisse-shell-mode set ai")
        vm.bg("$HOME/ns/usr/bin/nisse-daemon")
        time.sleep(4)
        vm.bg("$HOME/ns/usr/bin/nisse-panel --background --pinned")
        time.sleep(10)
        out_, _ = vm.sh("busctl --user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel IsPinned 2>&1", 30)
        note("panel IsPinned reply", out_.strip().splitlines()[-1] if out_.strip() else "")
        vm.shot("3-shell-panel-pinned.png")
        for who, what in (("Ana (Teams)", "Can you review the deck by 3?"), ("Calendar", "Standup in 10 minutes")):
            vm.sh(
                "gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications "
                f"--method org.freedesktop.Notifications.Notify Teams 0 '' '{who}' '{what}' '[]' '{{}}' 0",
                30,
            )
        time.sleep(6)
        vm.shot("4-notifications.png")
    finally:
        try:
            Path(out, "shell-check-results.json").write_text(json.dumps(results, indent=1))
        finally:
            vm.close()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
