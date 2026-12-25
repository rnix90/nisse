# SPDX-License-Identifier: GPL-2.0-or-later
"""Pictures of every page of the nisse panel in a live session (N-901r), with a conversation, a waiting approval and an audit log in it, made by the daemon's stand-in AI.

Usage: python tools/vm/panel_shots.py ISO OUTDIR(no spaces) NSROOT.tgz   (the usr/ trees of nisse-daemon and nisse-panel)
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

BUS = "busctl --user --json=short call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"


def main(iso, out, tarball):
    serve = Path(tempfile.mkdtemp(prefix="psserve"))
    shutil.copy(ownfiles.tarball(tarball, "root"), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8772), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=4096, tablet=True)
    sh = vm.detached
    try:
        vm.login()
        vm.prepare_session(600)
        vm.true_colors()
        vm.use_tablet()
        vm.sh("curl -sf http://10.0.2.2:8772/ns.tgz -o /tmp/ns.tgz", 180)
        vm.put("/tmp/claude", b"""#!/bin/sh
ask="$(cat)"
case "$ask" in
    *slow*) say="All twelve photos from June are now in Pictures/2026/June, and the duplicates are in the trash. Nothing else was moved."; sleep 1 ;;
    *) say="Your disk is 71 percent full. The largest folders are Videos (38 GB) and Downloads (22 GB). Downloads holds 14 installers you have already used, about 9 GB. I can move those to the trash if you like." ;;
esac
python3 -c 'import json,sys; print(json.dumps({"type":"assistant","message":{"content":[{"type":"text","text":sys.argv[1]}]}})); print(json.dumps({"type":"result","subtype":"success","is_error":False,"result":sys.argv[1]}))' "$say"
""")
        print(sh("sudo -n tar xzf /tmp/ns.tgz -C / --keep-directory-symlink; sudo -n restorecon -RF /usr/bin; chmod +x /tmp/claude; mkdir -p ~/.config/systemd/user/nisse-daemon.service.d;"
                 " printf '[Service]\\nEnvironment=NISSE_CLAUDE_BIN=/tmp/claude NISSE_NO_SNAPSHOTS=1\\n' > ~/.config/systemd/user/nisse-daemon.service.d/t.conf; systemctl --user daemon-reload; pkill -x nisse-panel;"
                 " systemctl --user restart nisse-daemon.service; sleep 3; systemctl --user is-active nisse-daemon", 120), flush=True)
        session = json.loads(sh(f"{BUS} NewSession"))["data"][0]
        for text in ("What is filling up my disk?", "Sort the June photos please, slow is fine"):
            sh(f"{BUS} SendMessage ss {session} '{text}'")
            time.sleep(4)
        sh(f"{BUS} RenameSession ss {session} 'Disk space'")
        vm.shot("0-before.png")

        def page(n, name, keys=()):
            sh("pkill -x nisse-panel; sleep 1")
            vm.bg(f"env NISSE_CLAUDE=/tmp/claude nisse-panel --windowed --page {n}")
            time.sleep(7)
            if name:
                vm.shot(f"{name}.png")
            for i, k in enumerate(keys):
                vm.monitor(f"sendkey {k}")
                time.sleep(1.2)
                vm.shot(f"{name}-{i + 1}.png")

        page(0, "chat")
        sh(f"{BUS} RequestApproval sssss {session} desktop Bash 'Move 14 installers from Downloads to the trash' '{{\"command\":\"gio trash ~/Downloads/*.rpm\"}}'")
        page(0, "chat-waiting")
        page(1, "approvals")
        page(2, "audit")
        page(3, "settings")
        for i, name in enumerate(("ai", "may", "undo", "devices", "keys", "computer", "jobs", "move")):
            page(3, "")
            vm.use_tablet()
            vm.click(600, 110 + 58 * i)
            time.sleep(2)
            vm.shot(f"set-{name}.png")
        print("DONE", flush=True)
        # stays up for looking: OUTDIR/cmd.txt takes `shot NAME`, `click X Y`, `key K`, `page N NAME`, `sh COMMAND`, `quit`
        cmd, done, end = Path(out, "cmd.txt"), 0, time.time() + 5400
        while time.time() < end:
            lines = cmd.read_text().splitlines() if cmd.exists() else []
            while done < len(lines):
                verb, _, rest = lines[done].strip().partition(" ")
                done += 1
                if verb == "quit":
                    return
                if verb == "shot":
                    vm.shot(rest)
                elif verb == "click":
                    vm.use_tablet()
                    vm.click(*(int(v) for v in rest.split()))
                elif verb == "scroll":
                    vm.scroll(steps=int(rest))
                elif verb == "key":
                    vm.monitor(f"sendkey {rest}")
                elif verb == "page":
                    page(int(rest.split()[0]), rest.split()[1])
                elif verb == "sh":
                    Path(out, "sh-out.txt").write_text(sh(rest), encoding="utf-8")
                print("did", verb, rest, flush=True)
            time.sleep(1)
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:4])
