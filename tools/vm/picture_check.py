# SPDX-License-Identifier: GPL-2.0-or-later
"""N-940f on a live system: a watched app that gives the accessibility bus no text (Chromium, which has its tree off) still yields an item, read from a picture of its window by
the packed-in model, even with another window on top of it. And a program that is not the daemon gets no picture from KWin.

Usage: python tools/vm/picture_check.py ISO OUTDIR(no spaces) NSROOT.tgz   (NSROOT.tgz: the usr/ trees of nisse-daemon and nisse-local-model)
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
PAGE = b"""<!doctype html><meta charset=ascii><title>Chat</title>
<body style="font:28px sans-serif;margin:40px;background:#fff;color:#111">
<h1>Project chat</h1><p><b>Dana Reed</b>, 2:14 PM</p>
<p>Can you send me the budget report by 5 PM today? The client is waiting for it.</p>
"""
failed = 0


def say(*what):
    print("[picture_check]", *(str(w).encode("ascii", "backslashreplace").decode() for w in what), flush=True)


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    say("ok  " if good else "FAIL", name, "" if good else seen)


def main(iso, out, tarball):
    serve = Path(tempfile.mkdtemp(prefix="picserve"))
    shutil.copy(ownfiles.tarball(tarball, "home"), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8769), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=6144)
    sh = vm.detached
    try:
        vm.login()
        vm.prepare_session(600)
        vm.sh("curl -sf http://10.0.2.2:8769/ns.tgz -o /tmp/ns.tgz; mkdir -p ~/ns && tar xzf /tmp/ns.tgz -C ~/ns; rm /tmp/ns.tgz", 300)
        say("files:", sh("systemctl --user stop nisse-daemon.service; pkill -x nisse-daemon; cd ~/ns/usr && sudo -n cp bin/nisse-daemon /usr/bin/ && sudo -n cp share/applications/org.nisse.Daemon1.desktop /usr/share/applications/"
                         " && sudo -n cp lib/systemd/system/nisse-local-model* /usr/lib/systemd/system/ && sudo -n cp libexec/nisse/nisse-local-model-* /usr/libexec/nisse/"
                         " && sudo -n restorecon -RF /usr/bin/nisse-daemon /usr/libexec/nisse /usr/lib/systemd/system /usr/share/applications && sudo -n systemctl daemon-reload"
                         " && sudo -n systemctl restart nisse-local-model.socket; echo $?; kbuildsycoca6 2>/dev/null; mkdir -p ~/.config/nisse/shell; echo on > ~/.config/nisse/shell/ai-native; systemctl --user daemon-reload; systemctl --user restart nisse-daemon.service; sleep 3; pgrep -x nisse-daemon", 120).split())
        vm.put("/tmp/chat.html", PAGE)
        browser = sh("ls /usr/share/applications | grep -i chromium").strip()
        say("browser:", browser)
        vm.bg("chromium-browser --no-first-run --no-default-browser-check --password-store=basic --new-window file:///tmp/chat.html")
        time.sleep(25)
        vm.bg("konsole")  # on top: the picture is of the window, not of what is seen
        time.sleep(8)
        vm.shot("covered.png")
        windows = sh("busctl --user --json=short call org.kde.KWin /WindowsRunner org.kde.krunner1 Match s chromium")
        say("KWin finds:", windows[:300])
        uuid = windows.split("0_")[1].split('"')[0] if "0_" in windows else ""
        info = sh(f"busctl --user --json=short call org.kde.KWin /KWin org.kde.KWin getWindowInfo s '{uuid}'")
        name = json.loads(info)["data"][0].get("desktopFile", {}).get("data", "") if info.startswith("{") else ""
        say("its desktop file:", name)
        stranger = sh(f"python3 -c \"import os,dbus; r,w=os.pipe(); dbus.SessionBus().get_object('org.kde.KWin','/org/kde/KWin/ScreenShot2').CaptureWindow('{uuid}',{{}},dbus.types.UnixFd(w),dbus_interface='org.kde.KWin.ScreenShot2')\" 2>&1 | tail -1")
        check("another program gets no picture", "NoAuthorized" in stranger or "not authorized" in stranger.lower(), stranger)
        sh(f"{BUS} SetCloudWatching b false")
        sh(f"{BUS} WatchApp s '{name}'")
        say("reads:", sh(f"{BUS} GetWatchMode").strip())
        start, items = time.time(), []
        while time.time() - start < 1500 and not items:
            time.sleep(20)
            items = [i for i in json.loads(json.loads(sh(f"{BUS} ListItems s '[\"new\"]'"))["data"][0]) if i["source"] == name]
        say(f"after {round(time.time() - start)} s:", items)
        check("the message in the window became an item", any("report" in i["summary"].lower() for i in items), sh("journalctl --user -u nisse-daemon -b --no-pager | tail -5"))
        denied = sh("sudo -n journalctl -b --no-pager | grep -a 'avc:  denied' | tail -5")
        say("SELinux:", denied.strip() or "nothing refused since the start but the old socket" if "11436" in denied else denied.strip())
        say("PASS" if not failed else f"{failed} FAILED")
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:4])
    sys.exit(1 if failed else 0)
