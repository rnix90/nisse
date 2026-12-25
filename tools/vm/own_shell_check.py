# SPDX-License-Identifier: GPL-2.0-or-later
"""N-940g level 3 on a live system: the AI (a stand-in program that edits the file it was given) changes the AI Native desktop itself; Plasma starts again with it; No brings the
old one back; a version with an error is taken back by itself; and the recovery key brings the shipped desktop back.

Usage: python tools/vm/own_shell_check.py ISO OUTDIR(no spaces) NSROOT.tgz   (the usr/ trees of nisse-shell, nisse-daemon and nisse-panel)
The word own in the tarball's place judges the image's own files.
"""
import functools
import http.server
import json
import shutil
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402
import ownfiles  # noqa: E402

BUS = "busctl --user --json=short --timeout=60 call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
OWN = "$HOME/.local/share/plasma/plasmoids/org.nisse.columns"
failed = 0


def say(*what):
    print("[own_shell]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


def main(iso, out, tarball):
    serve = Path(tempfile.mkdtemp(prefix="osserve"))
    shutil.copy(ownfiles.tarball(tarball, "root"), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8771), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=4096)
    sh = vm.detached

    def wait_for(word, seconds=60):
        """Until the daemon said it on the bus, and what it said."""
        end = time.time() + seconds
        while time.time() < end:
            said = sh(f"""grep -a '"type":"signal".*"member":"{word}"' /tmp/bus.log""")  # the signal itself, not the monitor's asking for it
            if said.strip():
                return said
            time.sleep(1)
        return ""

    try:
        vm.login()
        vm.prepare_session(600)
        vm.sh("curl -sf http://10.0.2.2:8771/ns.tgz -o /tmp/ns.tgz", 180)
        # what the AI would do, in the folder it is confined to
        vm.put("/tmp/claude", b"""#!/bin/sh
cat > /dev/null
case "$(cat /tmp/wish)" in
    good) sed -i 's|^        color: Theme.base$|        color: "#3a1f5c"|' contents/ui/main.qml ;;
    broken) sed -i 's|GridLayout {|GridLayoutt {|' contents/ui/main.qml ;;
esac
echo '{"type":"result","subtype":"success","is_error":false,"result":"done"}'
""")
        say("files:", sh("sudo -n tar xzf /tmp/ns.tgz -C / --keep-directory-symlink; sudo -n restorecon -RF /usr/bin /usr/share/plasma /usr/share/nisse /usr/lib64/qt6/qml/Nisse; kbuildsycoca6 2>/dev/null; chmod +x /tmp/claude;"
                         " mkdir -p ~/.config/systemd/user/nisse-daemon.service.d; printf '[Service]\\nEnvironment=NISSE_CLAUDE_BIN=/tmp/claude\\n' > ~/.config/systemd/user/nisse-daemon.service.d/t.conf;"
                         " systemctl --user daemon-reload; systemctl --user restart nisse-daemon.service; nisse-shell-mode set ai; sleep 20; systemctl --user is-active plasma-plasmashell.service", 200).split()[-3:])
        vm.shot("1-shipped.png")
        sh("(busctl --user --json=short monitor org.nisse.Daemon1 > /tmp/bus.log 2>&1 &)")
        sh("echo good > /tmp/wish")
        say("asked:", sh(f"{BUS} ChangeSection ss shell 'Make it purple'").strip()[:120])
        ready = wait_for("ChangeReady")
        answered = sh(f"{BUS} KeepChange b true").strip()
        check("a Yes is taken", "true" in answered, answered)
        vm.shot("2-changed.png")
        check("Plasma reads the person's version", "3a1f5c" in sh(f"grep -r 3a1f5c {OWN}/contents/ui/main.qml"))
        check("Keep? was asked", ready != "", sh("tail -c 600 /tmp/bus.log"))
        check("the desktop runs", "active" == sh("systemctl --user is-active plasma-plasmashell.service").strip())
        sh(": > /tmp/bus.log")
        sh(f"{BUS} ChangeSection ss shell 'Something else'")
        wait_for("ChangeReady")
        say("No:", sh(f"{BUS} KeepChange b false").strip())
        time.sleep(8)
        check("a No goes back to the last one that was kept", "3a1f5c" in sh(f"cat {OWN}/contents/ui/main.qml"))
        say("Undo:", sh(f"{BUS} UndoChange s shell").strip())
        time.sleep(8)
        vm.shot("3-back.png")
        check("Undo brings the shipped one back", "gone" in sh(f"ls {OWN} 2>/dev/null || echo gone"))

        sh("echo broken > /tmp/wish; : > /tmp/bus.log")
        sh(f"{BUS} ChangeSection ss shell 'Break it'")
        said = wait_for("ChangeReverted", 90)
        time.sleep(6)
        say("said:", said.strip()[-330:])
        check("a version with an error is taken back by itself, and why", "GridLayoutt" in said and "gone" in sh(f"ls {OWN} 2>/dev/null || echo gone"), said)
        check("the desktop runs after it", "active" == sh("systemctl --user is-active plasma-plasmashell.service").strip())

        sh("echo good > /tmp/wish")
        sh(f"{BUS} ChangeSection ss shell 'Purple again'")
        wait_for("ChangeReady")
        sh(f"{BUS} KeepChange b true")
        check("kept again", "3a1f5c" in sh(f"cat {OWN}/contents/ui/main.qml"))
        sh("nisse-shell-mode restore", 60)
        time.sleep(12)
        vm.shot("4-restored.png")
        check("the recovery command brings the shipped desktop back", "gone" in sh(f"ls {OWN} 2>/dev/null || echo gone") and "active" == sh("systemctl --user is-active plasma-plasmashell.service").strip())
        keys = sh("cat ~/.config/kglobalshortcutsrc | grep -a -i -A3 'nisse-restore'; busctl --user call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel allComponents 2>/dev/null | tr ' ' '\\n' | grep -i restore")
        say("the key:", keys.strip() or "not registered in this session (a file added after the login)")
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:4])
    sys.exit(1 if failed else 0)
