# SPDX-License-Identifier: GPL-2.0-or-later
"""Live check of Sync (N-940d): boots an ISO, runs the built daemon and puts the packaged firewall files in the live system. A second network namespace plays the phone: it
is joined to the computer by two virtual cables, one whose end here is called tailscale0 (the private network) and one with an ordinary name (the home network).

  1  nothing listens while Sync is off, and it waits while there is no private network
  2  with tailscale0 up the phone pairs by the link and an archive goes both ways, and so do the events of the Schedule
  3  the same address over the ordinary cable is not answered, and the firewall has the port open in the private zone only
  4  the port closes when the private network goes away

Usage: python tools/vm/sync_check.py ISO OUTDIR(no spaces) NSROOT.tgz   (the usr/ trees of nisse-daemon, nisse-shell and nisse-panel plus usr/bin/device_probe)
The word own in the tarball's place judges the image's own files; the device_probe program is then the fourth word.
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
failed = 0


def check(name, good, seen=""):
    global failed
    failed += 0 if good else 1
    print(f"[sync_check] {'ok  ' if good else 'FAIL'} {name} {'' if good else seen}".encode("ascii", "backslashreplace").decode(), flush=True)


def main(iso, out, tarball, probe=None):
    serve = Path(tempfile.mkdtemp(prefix="syserve"))
    shutil.copy(ownfiles.tarball(tarball, "home", probe), serve / "ns.tgz")
    server = http.server.ThreadingHTTPServer(("0.0.0.0", 8767), functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(serve)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    vm = livevm.Vm(iso, out, mem=4096)

    sh = vm.detached

    def bus(call):
        text = sh(f"{BUS} {call}")
        try:
            return json.loads(text)["data"][0]
        except (ValueError, KeyError, IndexError):
            return text

    def phone(args, timeout=60):
        return sh(f"sudo -n ip netns exec phone $(ls $HOME/ns/device_probe $HOME/ns/usr/bin/device_probe 2>/dev/null | head -1) {args}", timeout)

    try:
        vm.login()
        vm.prepare_session()
        vm.sh("curl -sf http://10.0.2.2:8767/ns.tgz -o /tmp/ns.tgz; mkdir -p ~/ns && tar xzf /tmp/ns.tgz -C ~/ns", 180)
        vm.put("/tmp/net.sh", b"""#!/bin/sh
# the phone, and two cables to it
set -x
cp /home/liveuser/ns/usr/lib/firewalld/services/nisse-sync.xml /usr/lib/firewalld/services/
cp /home/liveuser/ns/usr/lib/firewalld/zones/nisse-private.xml /usr/lib/firewalld/zones/
touch /etc/nisse/confirm-off
systemctl start firewalld
firewall-cmd --reload
ip netns add phone
ip link add home0 type veth peer name p-home
ip link set p-home netns phone
ip addr add 192.0.2.1/24 dev home0
ip link set home0 up
ip netns exec phone ip addr add 192.0.2.2/24 dev p-home
ip netns exec phone ip link set p-home up
ip netns exec phone ip link set lo up
""")
        vm.put("/tmp/private.sh", b"""#!/bin/sh
set -x
ip link add tailscale0 type veth peer name p-priv
ip link set p-priv netns phone
ip addr add 100.64.0.5/24 dev tailscale0
ip link set tailscale0 up
ip netns exec phone ip addr add 100.64.0.9/24 dev p-priv
ip netns exec phone ip link set p-priv up
sleep 2
""")
        print(sh("sudo -n sh /tmp/net.sh", 90)[-400:], flush=True)
        pid = vm.sh("pgrep -x nisse-daemon | head -1", 20)[0]
        for line in pid.splitlines():
            if line.strip().isdigit():
                vm.sh(f"kill {line.strip()}", 20)
        time.sleep(2)
        vm.bg("$HOME/ns/usr/bin/nisse-daemon")
        for _ in range(10):  # the built daemon, not the image's own one that the bus may have started meanwhile
            time.sleep(3)
            first = str(bus("GetSync"))
            if first.startswith("{"):
                break
            print("[sync_check] waiting for the daemon:", first.strip()[-200:], flush=True)
            sh("pkill -x nisse-daemon; sleep 1; true")
            vm.bg("$HOME/ns/usr/bin/nisse-daemon")
        port = "ss -Hltn 'sport = :47620'"

        status = json.loads(bus("GetSync"))
        check("Sync is off at the start", status["state"] == "off", status)
        check("nothing listens", sh(port).strip() == "", sh(port))
        bus("SetSync b true")
        time.sleep(7)
        status = json.loads(bus("GetSync"))
        check("on without a private network it waits", status["state"] == "waiting" and sh(port).strip() == "", status)

        sh("sudo -n sh /tmp/private.sh", 60)
        time.sleep(7)
        status = json.loads(bus("GetSync"))
        check("with tailscale0 up it is on", status["state"] == "on" and status["networks"] == ["tailscale0"], status)
        listening = sh(port)
        check("it listens on that interface only", "100.64.0.5%tailscale0:47620" in listening and len(listening.strip().splitlines()) == 1, listening)
        zones = sh("for z in $(sudo -n firewall-cmd --get-zones); do sudo -n firewall-cmd --zone=$z --query-service=nisse-sync >/dev/null 2>&1 && echo $z; done;"
                   " sudo -n firewall-cmd --get-zone-of-interface=tailscale0; sudo -n firewall-cmd --get-zone-of-interface=home0", 120)
        print("[sync_check] zones:", zones.split(), flush=True)
        check("the port is open in the private zone and no other", zones.split()[:2] == ["nisse-private", "nisse-private"], zones)

        offer = json.loads(bus('StartPairing ss "my tablet" full'))
        check("the pairing has a link and a code to scan", offer["link"].startswith("nisse-pair:1?h=100.64.0.5&") and len(offer["qr"]) > 20, offer)
        link = offer["link"]
        home = link.replace("h=100.64.0.5", "h=192.0.2.1")
        said = phone(f"net-pair 7 '{home}'")
        check("the home network's address is not answered", "cannot be reached" in said, said)
        # Linux would answer for the private address on any cable; the port must not
        sh("sudo -n ip netns exec phone ip addr del 100.64.0.9/24 dev p-priv; sudo -n ip netns exec phone ip route add 100.64.0.5/32 via 192.0.2.1")
        said = phone(f"net-pair 7 '{link}'")
        check("the private address over the home cable is not answered", "cannot be reached" in said, said)
        sh("sudo -n ip netns exec phone ip route del 100.64.0.5/32; sudo -n ip netns exec phone ip addr add 100.64.0.9/24 dev p-priv")
        device = phone(f"net-pair 7 '{link}'").strip()
        check("over the private network it pairs", len(device) == 32, device)

        sh("$HOME/ns/usr/bin/nisse-shell-mode set ai; sleep 12; gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications"
           " --method org.freedesktop.Notifications.Notify Teams 0 '' 'Ana (Teams)' 'Can you review the deck by 3?' '[]' '{}' 0; sleep 2", 60)

        def call(method, args):
            text = phone(f"net-call 7 '{link}' {device} {method} '{json.dumps(args)}'")
            try:
                return json.loads(text)
            except ValueError:
                return {"said": text}

        page = call("ItemsSince", [0])
        item = next((i for i in page.get("items", []) if i["sender"] == "Ana (Teams)"), None)
        check("a notification here reaches the phone", item is not None, page)
        if item:
            item["state"], item["decided_ms"] = "archived", int(sh("date +%s%3N"))
            done = call("ApplyItems", [[item]])
            check("an archive on the phone is taken", done.get("updated") == 1, done)
            check("and New Messages here is empty", "Ana" not in str(bus("""ListItems s '["new"]'""")), bus("""ListItems s '["new"]'"""))
            bus(f"SetItemState ss {item['id']} todo")
            back = call("ItemsSince", [page["next"]])
            check("a to-do here reaches the phone", [i["state"] for i in back.get("items", [])] == ["todo"], back)

        # the Schedule (N-940i): an event added here reaches the phone, a Remove there takes it away here, and one added there shows here
        day = sh("date -d '+2 days' +%F").strip()
        added = str(bus(f"AddEntry ssss 'Dentist' {day} '3 PM' ''"))
        check("an event is added here", len(added) == 32, added)
        page = call("EntriesSince", [0])
        entry = next((e for e in page.get("entries", []) if e["id"] == added), None)
        check("it reaches the phone", entry is not None and entry["title"] == "Dentist" and entry["v"] == 1, page)
        if entry:
            now = int(sh("date +%s%3N"))
            entry["state"], entry["decided_ms"] = "hidden", now
            own = {"v": 1, "id": "c" * 32, "title": "Trip", "all_day": True, "first_day": day, "last_day": day, "origin": "person", "state": "shown", "changed_ms": now}
            done = call("ApplyEntries", [[entry, own]])
            check("the phone removes it and adds another", (done.get("updated"), done.get("added")) == (1, 1), done)
            listed = [e["title"] for e in json.loads(bus("ListEntries"))]
            check("and the Schedule here says the same", listed == ["Trip"], listed)

        sh("sudo -n ip link del tailscale0")
        time.sleep(7)
        status = json.loads(bus("GetSync"))
        check("without the private network the port is closed", status["state"] == "waiting" and sh(port).strip() == "", status)
        print("[sync_check]", "PASS" if not failed else f"{failed} FAILED", flush=True)
    finally:
        server.shutdown()
        vm.close()


if __name__ == "__main__":
    main(*sys.argv[1:5])
    sys.exit(1 if failed else 0)
