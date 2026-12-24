# SPDX-License-Identifier: GPL-2.0-or-later
"""Live check of the title-bar watch button (N-940b): boots an ISO, puts nisse's patched Breeze decoration (under another name, so KWin loads it beside the stock one),
the KWin script and the nisse daemon in the live session, opens a window and then follows a command file so the button can be looked at and pressed.

Usage: python tools/vm/titlebar_check.py ISO OUTDIR(no spaces) TBROOT.tgz
TBROOT.tgz: the usr/ tree of nisse-shell, nisse-daemon and nisse-panel plus usr/lib64/qt6/plugins/org.kde.kdecoration3/org.kde.breezetest.so (the patched plugin).
After setup it prints READY and reads OUTDIR/cmd.txt: lines `shot NAME`, `click X Y`, `sh COMMAND` (output to OUTDIR/sh-out.txt) and `quit`. Each line is run once.
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import livevm  # noqa: E402


def main(iso, out, tarball):
    import functools, http.server, shutil, tempfile, threading
    serve = Path(tempfile.mkdtemp(prefix="tbserve"))
    shutil.copy(tarball, serve / "tb.tgz")
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve))
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8766), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=4096, tablet=True)
    try:
        vm.login()
        vm.prepare_session()
        vm.use_tablet()
        vm.sh("curl -sf http://10.0.2.2:8766/tb.tgz -o /tmp/tb.tgz; mkdir -p ~/tb && tar xzf /tmp/tb.tgz -C ~/tb; chmod +x ~/tb/usr/bin/*; ls ~/tb/usr", 180)
        # A second, nested KWin inside the live session, with the patched decoration first on its plugin path: the running KWin is left alone (a decoration is loaded once at its
        # start, and the patched plugin has the stock one's id). The nested session has its own bus, so the nisse daemon runs inside it too.
        vm.sh("mkdir -p ~/tbplug/org.kde.kdecoration3 ~/.local/share/kwin/scripts && cp ~/tb/usr/lib64/qt6/plugins/org.kde.kdecoration3/org.kde.breezetest.so ~/tbplug/org.kde.kdecoration3/org.kde.breeze.so"
              " && cp -r ~/tb/usr/share/kwin/scripts/nisse-watch-button ~/.local/share/kwin/scripts/ && ls ~/tbplug/org.kde.kdecoration3 ~/.local/share/kwin/scripts", 60)
        vm.sh("kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key library org.kde.breeze; kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme Breeze;"
              " kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnRight SIAX; kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnLeft M; kwriteconfig6 --file kwinrc --group Plugins --key nisse-watch-buttonEnabled true", 30)
        # what the script does is written to /tmp/nested.log, on lines with NW
        vm.put("/tmp/prints.sed", b"""s/    function pressed(w) {/&print("NW pressed", guarded, w.onAllDesktops, w.desktopFileName, JSON.stringify(watched));/
s/    function hook(w) {/&print("NW hook", w.desktopFileName);/
s/            watched = list;/print("NW list", reply); &/
""")
        vm.sh("sed -i -f /tmp/prints.sed ~/.local/share/kwin/scripts/nisse-watch-button/contents/code/main.js", 20)
        nested = (
            "#!/bin/sh\n. /tmp/env.sh\nexport QT_PLUGIN_PATH=$HOME/tbplug QT_LOGGING_RULES=js.debug=true\n"
            "exec dbus-run-session -- sh -c '$HOME/tb/usr/bin/nisse-daemon > /tmp/nested-daemon.log 2>&1 & sleep 3;"
            " exec kwin_wayland --width 1000 --height 640 --no-lockscreen --exit-with-session konsole'\n"
        )
        vm.put("/tmp/nested.sh", nested.encode())
        vm.sh("chmod +x /tmp/nested.sh; (nohup /tmp/nested.sh > /tmp/nested.log 2>&1 &); sleep 1", 20)
        time.sleep(25)
        vm.shot("t0-nested.png")
        print("READY", flush=True)
        cmd_file = Path(out, "cmd.txt")
        done = 0
        end = time.time() + 3600
        while time.time() < end:
            lines = cmd_file.read_text().splitlines() if cmd_file.exists() else []
            while done < len(lines):
                line = lines[done].strip()
                done += 1
                if not line:
                    continue
                verb, _, rest = line.partition(" ")
                if verb == "quit":
                    return
                if verb == "shot":
                    vm.shot(rest)
                elif verb == "click":
                    x, y = rest.split()
                    vm.click(int(x), int(y))
                elif verb == "sh":
                    text, _ = vm.sh(rest, 90)
                    Path(out, "sh-out.txt").write_text(text, encoding="utf-8")
                print("DONE", line, flush=True)
            time.sleep(1)
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
