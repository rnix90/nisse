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
    print(f"[shell_check] {name}: {value}".encode("ascii", "backslashreplace").decode(), flush=True)


def pid_of(vm, name):
    out, _ = vm.sh(f"pgrep -x {name} | head -1", 20)
    for line in out.splitlines():
        if line.strip().isdigit():
            return line.strip()
    return ""


def busctl(vm, text, timeout=40):
    out, _ = vm.sh(text, timeout)
    lines = [line for line in out.strip().splitlines() if line.strip() and "echo __D" not in line and not line.startswith("[liveuser")]
    return lines[-1].strip() if lines else ""


def notify(vm, who, what):
    vm.sh(
        "gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications "
        f"--method org.freedesktop.Notifications.Notify Teams 0 '' '{who}' '{what}' '[]' '{{}}' 0",
        30,
    )


def main(iso, out, tarball):
    import http.server, shutil, tempfile, threading, functools
    serve = Path(tempfile.mkdtemp(prefix="nsserve"))
    shutil.copy(tarball, serve / "ns.tgz")
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve))
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8765), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=4096)
    try:
        vm.login()
        vm.prepare_session()
        vm.bg("konsole")
        time.sleep(8)
        term0 = pid_of(vm, "konsole")
        vm.shot("1-stock.png")
        # the tarball is several MB: the serial line is too slow for it, so the guest fetches it from a small web server on the host (QEMU's user network)
        vm.sh("curl -sf http://10.0.2.2:8765/ns.tgz -o /tmp/ns.tgz; ls -la /tmp/ns.tgz", 180)
        vm.sh(
            "mkdir -p ~/ns ~/.local/share/plasma ~/.local/share/nisse/shell/sections && tar xzf /tmp/ns.tgz -C ~/ns"
            " && cp -r ~/ns/usr/share/plasma/* ~/.local/share/plasma/ && cp -r ~/ns/usr/share/nisse/shell/widgets ~/.local/share/nisse/shell/sections/",
            60,
        )
        # the person's preference first, so the daemon keeps what arrives
        vm.sh("$HOME/ns/usr/bin/nisse-shell-mode set ai; true", 30)
        vm.sh("kwriteconfig6 --file plasmashellrc --group Shell --key ShellPackage org.nisse.shell", 30)
        vm.run(
            ". /tmp/env.sh; export QML_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml QML2_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml;"
            " (setsid nohup plasmashell --replace > /tmp/ps-ai.log 2>&1 &) ; sleep 1",
            30,
        )
        time.sleep(30)
        note("plasmashell alive", pid_of(vm, "plasmashell") or "NO")
        term1 = pid_of(vm, "konsole")
        note("terminal survived the switch", f"{term0}->{term1} same={term0 == term1 and bool(term1)}")
        # what the accessibility reader sees of the terminal that is open now (the watcher's own reader)
        vm.sh("kill " + term1, 20) if False else None
        for name in ("nisse-daemon", "nisse-panel"):
            pid = pid_of(vm, name)
            if pid:
                vm.sh(f"kill {pid}", 20)
        time.sleep(2)
        vm.bg("$HOME/ns/usr/bin/nisse-daemon")
        time.sleep(5)
        # the first read turns the accessibility status on; Qt apps register themselves a moment later, so the second read is the one that can see konsole
        vm.sh("$HOME/ns/usr/bin/nisse-daemon --read-app konsole 2>&1 | head -3", 60)
        time.sleep(10)
        reading, _ = vm.sh("$HOME/ns/usr/bin/nisse-daemon --read-app konsole 2>&1 | head -12", 60)
        note("reader on konsole", " | ".join(l for l in reading.splitlines() if l.strip() and "echo __D" not in l)[:1500])
        note("WatchApp", busctl(vm, "busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 WatchApp s konsole 2>&1"))
        note("ListWatched", busctl(vm, "busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 ListWatched 2>&1"))
        note("GetWatchMode", busctl(vm, "busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 GetWatchMode 2>&1"))
        # the terminal covers the columns now: the toast rule lets toasts through
        # what the toast rule did, in Plasma's own settings and log (the screenshot only shows whether a toast came)
        dnd, _ = vm.sh("grep -A3 -i donotdisturb ~/.config/plasmanotifyrc 2>&1 | head -6; echo ---; tail -4 /tmp/ps-ai.log | cut -c1-160; journalctl --user -b --no-pager 2>/dev/null | grep -a -i 'plasmashell.*qml.*\\(error\\|warn\\|TypeError\\)' | tail -6 | cut -c1-200", 30)
        note("toast rule state with a window open", " | ".join(l for l in dnd.splitlines() if l.strip() and "echo __D" not in l)[:1500])
        notify(vm, "Ana (Teams)", "Toast while a window covers the columns")
        time.sleep(4)
        vm.shot("2-covered-toast.png")
        if term1:
            vm.sh(f"kill {term1}", 20)
        time.sleep(4)
        vm.bg("$HOME/ns/usr/bin/nisse-panel --background --pinned")
        time.sleep(10)
        note("panel IsPinned", busctl(vm, "busctl --user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel IsPinned 2>&1"))
        notify(vm, "Ana (Teams)", "Can you review the deck by 3?")
        notify(vm, "Calendar", "Standup in 10 minutes")
        time.sleep(8)
        vm.shot("3-columns-no-toast.png")
        items, _ = vm.sh("busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 ListItems s '[\\\"new\\\"]' 2>&1 | cut -c1-500", 40)
        note("ListItems", " | ".join(l for l in items.splitlines() if l.strip() and "echo __D" not in l)[:600])
        # N-940h: Meta. Plasma's Activate Application Launcher shortcut (what the Meta key runs) reaches the columns' containment, which puts the cursor in the Applications filter
        vm.sh("busctl --user call org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell activateLauncherMenu 2>&1", 30)
        time.sleep(3)
        vm.shot("4-meta-filter.png")
        # with a window covering the columns, the same call minimizes it first
        vm.bg("konsole")
        time.sleep(8)
        before = pid_of(vm, "konsole")
        vm.shot("5a-window-covers.png")
        vm.sh("busctl --user call org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell activateLauncherMenu 2>&1", 30)
        time.sleep(3)
        vm.shot("5-meta-over-window.png")
        note("Meta with a window open", f"konsole {before} still running={pid_of(vm, 'konsole') == before}")
        vm.sh(f"kill {before}", 20)
        time.sleep(3)
        # N-940g: the look file. Actions first, roomy spacing, bigger text and a blue accent, read when the shell starts
        vm.sh("mkdir -p ~/.local/share/nisse/shell/sections/layout && printf '%s' '{\"order\":[\"actions\",\"applications\"],\"applicationsShare\":0.8,\"actionsShare\":1.2,\"textScale\":1.2,\"spacing\":\"roomy\",\"accent\":\"#4fa3d9\"}' > ~/.local/share/nisse/shell/sections/layout/look.json; cat ~/.local/share/nisse/shell/sections/layout/look.json", 30)
        vm.run(
            ". /tmp/env.sh; export QML_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml QML2_IMPORT_PATH=$HOME/ns/usr/lib64/qt6/qml;"
            " (setsid nohup plasmashell --replace > /tmp/ps-look.log 2>&1 &) ; sleep 1",
            30,
        )
        time.sleep(25)
        vm.shot("6-look-file.png")
        note("plasmashell alive with a look file", pid_of(vm, "plasmashell") or "NO")
        vm.sh("rm -f ~/.local/share/nisse/shell/sections/layout/look.json", 30)
        note("DND while the columns show", busctl(vm, "kreadconfig6 --file plasmanotifyrc --group DoNotDisturb --key NotificationsInhibitedUntil 2>&1"))
    finally:
        server.shutdown()
        try:
            Path(out, "shell-check-results.json").write_text(json.dumps(results, indent=1))
        finally:
            vm.close()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
