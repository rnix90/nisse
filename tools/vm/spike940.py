# SPDX-License-Identifier: GPL-2.0-or-later
"""THROWAWAY spike driver for the AI Native shell (N-940a). Not product; delete with tools/vm/spike940/ when the design is built.

Boots an ISO, installs the spike shell package and containment into the live user's own folders, then checks (each with a screenshot):
  1  baseline: the stock desktop, plus a terminal window (konsole) to prove windows survive
  2  the spike shell package is picked up: ShellPackage set, `plasmashell --replace` -> the three columns appear
  3  KWin and the terminal survived that switch (same pids, window still there)
  4  a notification sent over D-Bus shows in the middle column (Plasma's own notification model, in process)
  5  the existing nisse panel (layer-shell sidebar) still docks on the right over the third column
  6  switching back to the stock desktop works and the terminal is still there

Usage: python tools/vm/spike940.py ISO OUTDIR(no spaces in the path)
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402

HERE = Path(__file__).parent / "spike940"
results = []


def note(name, value):
    results.append((name, value))
    print(f"[spike940] {name}: {value}", flush=True)


def first_line(text):
    for line in text.splitlines():
        line = line.strip()
        if line:
            return line
    return ""


def pid_of(vm, name):
    out, _ = vm.sh(f"pgrep -x {name} | head -1", 20)
    for line in out.splitlines():
        if line.strip().isdigit():
            return line.strip()
    return ""


def install_package(vm):
    base = "$HOME/.local/share/plasma"
    for rel in [
        "shell/org.nisse.spike/metadata.json",
        "shell/org.nisse.spike/contents/defaults",
        "shell/org.nisse.spike/contents/layout.js",
        "containment/org.nisse.spike.columns/metadata.json",
        "containment/org.nisse.spike.columns/contents/ui/main.qml",
    ]:
        kind, rest = rel.split("/", 1)
        dest = f"{base}/{'shells' if kind == 'shell' else 'plasmoids'}/{rest}"
        vm.put(dest, (HERE / rel).read_bytes())


def replace_shell(vm, package, log):
    vm.sh(f"kwriteconfig6 --file plasmashellrc --group Shell --key ShellPackage {package}", 30)
    vm.run(f". /tmp/env.sh; (setsid nohup plasmashell --replace > {log} 2>&1 &) ; sleep 1", 30)
    time.sleep(25)


def main(iso, out):
    vm = livevm.Vm(iso, out, mem=4096)
    try:
        vm.login()
        vm.prepare_session()
        info, _ = vm.sh("plasmashell --version; echo; (kscreen-doctor -o 2>/dev/null || true) | head -5", 40)
        note("versions and outputs", first_line(info))
        vm.bg("konsole")
        time.sleep(8)
        kwin0, term0 = pid_of(vm, "kwin_wayland"), pid_of(vm, "konsole")
        vm.shot("1-baseline.png")
        note("1 baseline pids", f"kwin={kwin0} konsole={term0}")

        install_package(vm)
        listing, _ = vm.sh("kpackagetool6 --type Plasma/Shell --list 2>&1 | head -20; kpackagetool6 --type Plasma/Applet --list 2>&1 | grep -i nisse", 40)
        note("2a packages seen by kpackagetool6", listing.replace("\n", " | ")[:300])

        replace_shell(vm, "org.nisse.spike", "/tmp/ps-spike.log")
        vm.shot("2-spike-shell.png")
        log, _ = vm.sh("tail -25 /tmp/ps-spike.log", 20)
        note("2b plasmashell log tail", log.replace("\n", " | ")[-700:])
        note("2c plasmashell alive", pid_of(vm, "plasmashell") or "NO")

        kwin1, term1 = pid_of(vm, "kwin_wayland"), pid_of(vm, "konsole")
        note("3 kwin and terminal survived", f"kwin {kwin0}->{kwin1} konsole {term0}->{term1} same={kwin0 == kwin1 and term0 == term1 and bool(term1)}")

        vm.sh(
            "gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications "
            "--method org.freedesktop.Notifications.Notify spike 0 '' 'Ana (Teams)' 'Can you review the deck by 3?' '[]' '{}' 0",
            30,
        )
        vm.sh(
            "gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications "
            "--method org.freedesktop.Notifications.Notify spike 0 '' 'Calendar' 'Standup in 10 minutes' '[]' '{}' 0",
            30,
        )
        time.sleep(4)
        vm.shot("4-notification.png")

        vm.bg("nisse-panel --background")
        time.sleep(6)
        out_, _ = vm.sh("busctl --user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel Show 2>&1", 30)
        note("5 panel Show reply", first_line(out_))
        time.sleep(4)
        vm.shot("5-panel-docked.png")
        vm.sh("busctl --user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel Hide 2>&1", 30)

        replace_shell(vm, "org.kde.plasma.desktop", "/tmp/ps-back.log")
        vm.shot("6-back-to-stock.png")
        kwin2, term2 = pid_of(vm, "kwin_wayland"), pid_of(vm, "konsole")
        note("6 after switching back", f"kwin {kwin0}->{kwin2} konsole {term0}->{term2} plasmashell={pid_of(vm, 'plasmashell') or 'NO'}")
        files, _ = vm.sh("ls -1 ~/.config | grep -i 'plasma.*appletsrc\\|plasmashellrc'", 20)
        note("separate layout files per shell", files.replace("\n", " | "))
    finally:
        try:
            Path(out, "spike940-results.json").write_text(json.dumps(results, indent=1))
        finally:
            vm.close()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
