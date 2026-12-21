#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage 6 (N-603 to N-611): nisse's own AI tools on a real installed machine, called through the real MCP server.

    python tools/vm/tools_check.py --install-dir DIR --work W [--rpms FOLDER]

DIR is an install_disk.py --wizard folder (its disk is only read, through an overlay; W must be on a local disk). With --rpms the
RPMs of FOLDER are installed first (a build without a new ISO). The first-boot setup is marked done, the machine restarted, the
harness user logged in to Plasma through nisse-screen, and then every tool area is called as Claude Code calls it: one
nisse-tools-mcp process per call, given the session's environment, an initialize and a tools/call on its standard input. The
effects are read back with the system's own commands. The guardrail and the audit, which are Claude Code hooks, are N-619's.
Exit 0 when everything passes, 1 when not.
"""
import argparse
import base64
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import vmserver  # noqa: E402

# runs in the guest: python3 /tmp/mcp.py TOOL BASE64-JSON-ARGS -> one line "RESULT {isError, text}"
MCP = r'''
import base64, json, subprocess, sys
tool, args = sys.argv[1], json.loads(base64.b64decode(sys.argv[2]))
msgs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}},
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": tool, "arguments": args}}]
p = subprocess.run(["/usr/bin/nisse-tools-mcp"], input="".join(json.dumps(m) + "\n" for m in msgs),
                   capture_output=True, text=True, timeout=600)
for line in p.stdout.splitlines():
    m = json.loads(line)
    if m.get("id") == 2:
        r = m["result"]
        print("RESULT " + json.dumps({"isError": r["isError"], "text": r["content"][0]["text"]}))
        break
else:
    print("RESULT " + json.dumps({"isError": True, "text": "no answer: " + p.stderr[-400:]}))
'''

# runs in the guest: a pretend board on a pseudo-terminal that says hello every half second; prints its port
BOARD = r'''
import os, pty, sys, time
master, slave = pty.openpty()
print(os.ttyname(slave), flush=True)
sys.stdout.close()
while True:
    os.write(master, b"hello from the board\r\n")
    time.sleep(0.5)
'''


class Guest:
    def __init__(self, vm):
        self.vm = vm
        self.replies = []    # every tool reply, kept in facts.json so a failure shows why

    def sh(self, cmd, timeout=120):
        return self.vm.sh(cmd, timeout)[0]

    def marked(self, cmd, timeout=120):
        """The output of cmd between two markers, so the echo of the command line is not in it."""
        # the console echoes the command line first, which holds the markers too: the printed ones are the last begin marker
        # and the end marker after it
        out = self.sh(f"echo __B__; {cmd}; echo __E__", timeout)
        return out.rsplit("__B__", 1)[-1].split("__E__", 1)[0].strip("\r\n")

    def tool(self, name, args=None, timeout=600):
        b64 = base64.b64encode(json.dumps(args or {}).encode()).decode()
        out = self.sh(f"python3 /tmp/mcp.py {name} {b64}", timeout)
        for line in out.splitlines():
            if line.startswith("RESULT "):
                r = json.loads(line[7:])
                try:
                    body = json.loads(r["text"])
                except ValueError:
                    body = r["text"]
                self.replies.append({"tool": name, "args": args, "error": r["isError"], "body": body})
                return {"error": r["isError"], "body": body}
        self.replies.append({"tool": name, "args": args, "error": True, "body": "no RESULT line: " + out[-300:]})
        return {"error": True, "body": "no RESULT line: " + out[-300:]}


def run_areas(g, facts, say=print):
    def step(name, fn):
        try:
            facts[name] = fn()
        except Exception as e:  # one area failing must not hide the others
            facts[name] = {"crashed": repr(e)}
        say(f"{name}: {json.dumps(facts[name])[:300]}")

    # ---- packages: a dnf transaction, its snapshot pair, then its removal (N-603)
    def packages():
        before = g.marked("S snapper --no-dbus --csvout -c root list | tail -n +2 | wc -l")
        found = g.tool("search_packages", {"query": "cowsay"})
        installed = g.tool("install_packages", {"names": ["cowsay"]})
        present = g.marked("rpm -q cowsay >/dev/null && echo yes || echo no")
        middle = g.marked("S snapper --no-dbus --csvout -c root list | tail -n +2 | wc -l")
        removed = g.tool("remove_packages", {"names": ["cowsay"]})
        gone = g.marked("rpm -q cowsay >/dev/null && echo no || echo yes")
        after = g.marked("S snapper --no-dbus --csvout -c root list | tail -n +2 | wc -l")
        raw = g.marked("S snapper --no-dbus --csvout -c root list 2>&1 | tail -8")
        bad = g.tool("install_packages", {"names": ["--setopt=x"]})
        return {"found": not found["error"] and any(p.get("name") == "cowsay" for p in found["body"]["packages"]),
                "installed": not installed["error"] and present == "yes", "removed": not removed["error"] and gone == "yes",
                "snapshots": [before, middle, after], "snapper": raw, "refused_option": bad["error"]}

    # ---- services (N-604): sshd is on in a new install since N-901j (the SSH choice starts On); start it (a no-op), see it, stop it
    def services():
        listed = g.tool("list_services")
        start = g.tool("change_service", {"unit": "sshd.service", "action": "start"})
        on = g.marked("systemctl is-active sshd")
        stop = g.tool("change_service", {"unit": "sshd.service", "action": "stop"})
        off = g.marked("systemctl is-active sshd")
        # a service never started is not loaded, so it is in the unit files rather than the loaded units
        body = listed["body"] if isinstance(listed["body"], dict) else {}
        return {"listed": not listed["error"] and any(s.get("unit_file") == "sshd.service" for s in body.get("unit_files", [])),
                "started": not start["error"] and on == "active", "stopped": not stop["error"] and off != "active"}

    # ---- files (N-605): write, read, move, to the trash
    def files():
        w = g.tool("write_file", {"path": "/tmp/nisse-tool.txt", "content": "garden\n"})
        r = g.tool("read_file", {"path": "/tmp/nisse-tool.txt"})
        m = g.tool("move_path", {"from": "/tmp/nisse-tool.txt", "to": "/tmp/nisse-tool2.txt"})
        home = g.marked("echo $HOME")
        g.sh("printf x > ~/nisse-trash-me.txt")
        d = g.tool("delete_path", {"path": f"{home}/nisse-trash-me.txt"})
        trashed = g.marked("test -e ~/.local/share/Trash/files/nisse-trash-me.txt && test ! -e ~/nisse-trash-me.txt && echo yes")
        s = g.tool("write_file", {"path": "/etc/nisse-tool-test.conf", "content": "a=1\n", "as_root": True})
        sys_file = g.marked("cat /etc/nisse-tool-test.conf")
        return {"write_read": not w["error"] and not r["error"] and r["body"]["text"] == "garden\n",
                "moved": not m["error"] and g.marked("cat /tmp/nisse-tool2.txt") == "garden",
                "trashed": not d["error"] and trashed == "yes", "as_root": not s["error"] and sys_file == "a=1"}

    # ---- network (N-606): status, DNS on the wired connection and back, a WireGuard import
    def network():
        status = g.tool("network_status")
        conn = g.marked("nmcli -t -f NAME,TYPE connection show --active | grep ethernet | head -1 | cut -d: -f1")
        dns = g.tool("set_dns", {"connection": conn, "servers": ["9.9.9.9"]})
        seen = g.marked(f"nmcli -g ipv4.dns connection show '{conn}'")
        g.sh(f"nmcli connection modify '{conn}' ipv4.dns '' ipv4.ignore-auto-dns no; nmcli connection up '{conn}' >/dev/null 2>&1")
        key = base64.b64encode(b"\x11" * 32).decode()
        conf = f"[Interface]\nPrivateKey = {key}\nAddress = 10.99.0.2/32\n\n[Peer]\nPublicKey = {key}\nAllowedIPs = 10.99.0.0/24\nEndpoint = 127.0.0.1:51820\n"
        g.vm.put("/tmp/nissewg.conf", conf.encode())
        imp = g.tool("vpn", {"action": "import", "file": "/tmp/nissewg.conf", "kind": "wireguard"})
        there = g.marked("nmcli -t -f NAME connection show | grep -x nissewg")
        g.sh("nmcli connection delete nissewg >/dev/null 2>&1")
        return {"status": not status["error"] and len(status["body"]["devices"]) > 0, "connection": conn,
                "dns": not dns["error"] and "9.9.9.9" in seen, "vpn_import": not imp["error"] and there == "nissewg"}

    # ---- hardware (N-607): what a VM has (no Bluetooth adapter, no battery)
    def hardware():
        devices = g.tool("list_hardware")
        audio = g.tool("audio_status")
        vol = g.tool("set_volume", {"percent": 30})
        got = g.marked("wpctl get-volume @DEFAULT_AUDIO_SINK@")
        disp = g.tool("display_info")
        outputs = disp["body"].get("outputs", []) if isinstance(disp["body"], dict) else []
        name = outputs[0]["name"] if outputs else ""
        scale = g.tool("set_display", {"output": name, "scale": 1.25}) if name else {"error": True}
        after = g.tool("display_info")
        scaled = [o.get("scale") for o in after["body"].get("outputs", [])] if isinstance(after["body"], dict) else []
        if name:
            g.tool("set_display", {"output": name, "scale": 1})
        power = g.tool("power_status")
        return {"devices": not devices["error"] and len(devices["body"]["pci"]) > 0, "audio": not audio["error"],
                "volume": not vol["error"] and "0.30" in got, "display": bool(name),
                "scale": not scale["error"] and 1.25 in scaled, "power": not power["error"]}

    # ---- KDE settings (N-608): change one, see it, put it back
    def kde():
        before = g.marked("kreadconfig6 --file kdeglobals --group KDE --key AnimationDurationFactor")
        s = g.tool("set_kde_setting", {"file": "kdeglobals", "group": "KDE", "key": "AnimationDurationFactor", "value": "0.5"})
        during = g.marked("kreadconfig6 --file kdeglobals --group KDE --key AnimationDurationFactor")
        r = g.tool("restore_kde_setting")
        after = g.marked("kreadconfig6 --file kdeglobals --group KDE --key AnimationDurationFactor")
        return {"set": not s["error"] and during == "0.5", "restored": not r["error"] and after == before, "before": before}

    # ---- windows (N-609): launch Kate, see it, close it
    def windows():
        launch = g.tool("launch_app", {"app": "org.kde.kate"})
        time.sleep(12)
        listed = g.tool("list_windows")
        seen = [t for t in listed["body"].get("windows", [])] if isinstance(listed["body"], dict) else []
        close = g.tool("window_action", {"window": "Kate", "action": "close"})
        time.sleep(5)
        gone = g.marked("pgrep -x kate >/dev/null && echo running || echo gone")
        desk = g.tool("switch_desktop", {"number": 1})
        return {"launched": not launch["error"] and any("Kate" in t for t in seen), "windows": seen[:6],
                "closed": not close["error"] and gone == "gone", "desktop": not desk["error"]}

    # ---- dev (N-610): a repository, a commit, a push to a local bare repository
    def dev():
        g.sh("rm -rf /tmp/nr /tmp/nr.git; git init -q /tmp/nr; git init -q --bare /tmp/nr.git; cd /tmp/nr && git config user.email t@e && "
             "git config user.name t && echo x > a && git add a && git commit -qm one && git remote add origin /tmp/nr.git; cd ~")
        st = g.tool("git", {"repo": "/tmp/nr", "args": ["status", "--short", "--branch"]})
        push = g.tool("git", {"repo": "/tmp/nr", "args": ["push", "origin", "HEAD"]})
        landed = g.marked("git --git-dir=/tmp/nr.git log --oneline | wc -l")
        chains = g.tool("list_toolchains")
        return {"status": not st["error"], "pushed": not push["error"] and landed == "1",
                "toolchains": sorted(chains["body"].get("toolchains", {}).keys()) if isinstance(chains["body"], dict) else []}

    # ---- devices (N-611): a pretend board on a pseudo-terminal
    def devices():
        g.vm.put("/tmp/board.py", BOARD.encode())
        g.sh("rm -f /tmp/board.port; (nohup python3 /tmp/board.py > /tmp/board.port 2>/dev/null &); sleep 2")
        port = g.marked("cat /tmp/board.port")
        read = g.tool("read_serial", {"port": port, "seconds": 3})
        ports = g.tool("list_serial_ports")
        g.sh("pkill -f /tmp/board.py; true")
        return {"port": port, "read": not read["error"] and "hello from the board" in str(read["body"]),
                "listed": not ports["error"]}

    # ---- jobs (N-701, N-702): a job that works and one that fails, made and run through the tools; the daemon's list (what the
    # panel shows) has both with their last result; the tray says a job failed; removing them clears it
    def jobs():
        made_ok = g.tool("create_job", {"name": "check-ok", "purpose": "A job that works.", "schedule": "daily",
                                        "command": "echo all-good > /tmp/job-ok.txt"})
        made_bad = g.tool("create_job", {"name": "check-bad", "purpose": "A job that fails.", "schedule": "weekly",
                                         "command": "echo disk-is-full >&2; exit 4"})
        timers = g.marked("systemctl --user list-timers --all --no-pager | grep -c nisse-job-check")
        g.tool("run_job", {"name": "check-ok"})
        g.tool("run_job", {"name": "check-bad"})
        time.sleep(8)
        listed = g.tool("list_jobs")
        by = {j["name"]: j for j in listed["body"].get("jobs", [])} if isinstance(listed["body"], dict) else {}
        daemon = g.marked("gdbus call --session --dest org.nisse.Daemon1 --object-path /org/nisse/Daemon1 "
                          "--method org.nisse.Daemon1.ListJobs")
        ran = g.marked("cat /tmp/job-ok.txt 2>/dev/null")
        # the panel reads the jobs once a minute; then its tray item's tooltip names the failure
        time.sleep(70)
        tip = g.marked("for i in $(gdbus call --session --dest org.kde.StatusNotifierWatcher --object-path /StatusNotifierWatcher "
                       "--method org.freedesktop.DBus.Properties.Get org.kde.StatusNotifierWatcher RegisteredStatusNotifierItems "
                       "| grep -o \"[^'\\\"]*StatusNotifierItem[^'\\\"]*\"); do s=${i%%/*}; p=/${i#*/}; [ \"$s\" = \"$i\" ] && p=/StatusNotifierItem; "
                       "gdbus call --session --dest $s --object-path $p --method org.freedesktop.DBus.Properties.Get "
                       "org.kde.StatusNotifierItem ToolTip 2>/dev/null; done")
        g.tool("remove_job", {"name": "check-ok"})
        gone = g.tool("remove_job", {"name": "check-bad"})
        left = g.marked("systemctl --user list-timers --all --no-pager | grep -c nisse-job-check")
        return {"made": not made_ok["error"] and not made_bad["error"] and timers == "2",
                "ran_ok": ran == "all-good" and (by.get("check-ok", {}).get("last") or {}).get("result") == "ok",
                "failed_seen": (by.get("check-bad", {}).get("last") or {}).get("result") == "failed"
                               and "disk-is-full" in str(by.get("check-bad", {}).get("last")),
                "daemon_lists": "check-ok" in daemon and "check-bad" in daemon,
                "tray_says": "Job Failed" in tip, "tip": tip[-300:],
                "removed": not gone["error"] and left == "0"}

    for name, fn in [("packages", packages), ("services", services), ("files", files), ("network", network),
                     ("hardware", hardware), ("kde", kde), ("windows", windows), ("dev", dev), ("devices", devices),
                     ("jobs", jobs)]:
        step(name, fn)


EXPECT = {
    "packages": ["found", "installed", "removed", "refused_option"],
    "services": ["listed", "started", "stopped"],
    "files": ["write_read", "moved", "trashed", "as_root"],
    "network": ["status", "dns", "vpn_import"],
    "hardware": ["devices", "audio", "volume", "display", "scale", "power"],
    "kde": ["set", "restored"],
    "windows": ["launched", "closed", "desktop"],
    "dev": ["status", "pushed"],
    "devices": ["read", "listed"],
    "jobs": ["made", "ran_ok", "failed_seen", "daemon_lists", "tray_says", "removed"],
}


def judge(facts):
    problems = []
    for area, keys in EXPECT.items():
        got = facts.get(area)
        if not isinstance(got, dict):
            problems.append(f"{area}: not run")
            continue
        if "crashed" in got:
            problems.append(f"{area}: the check crashed: {got['crashed']}")
            continue
        for k in keys:
            if got.get(k) is not True:
                problems.append(f"{area}: {k} failed ({json.dumps(got)[:200]})")
    snaps = facts.get("packages", {}).get("snapshots")
    if isinstance(snaps, list) and len(snaps) == 3:
        try:
            a, b, c = (int(x) for x in snaps)
            if not (b >= a + 2 and c >= b + 2):
                problems.append(f"packages: each dnf transaction should add a snapshot pair (counts {a}, {b}, {c})")
        except ValueError:
            problems.append(f"packages: the snapshot counts were not numbers: {snaps}")
    return problems


def log_in_graphically(vm, password):
    """The login screen through nisse-screen (its own pointer and keyboard), as the person would."""
    pw = base64.b64encode(password.encode()).decode()
    vm.run("nisse-screen observe >/dev/null 2>&1; nisse-screen act click 640 400 >/dev/null 2>&1; sleep 2; "
           f"nisse-screen observe >/dev/null 2>&1; echo {pw} | base64 -d | nisse-screen act type --text-stdin >/dev/null 2>&1; "
           "nisse-screen observe >/dev/null 2>&1; nisse-screen act key --key Return >/dev/null 2>&1; history -c", 90)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"tools_check: the work folder {args.work} is on a network drive; use a local one")
    install, work = Path(args.install_dir), Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    user, password = (install / "harness-login.txt").read_text().split()
    overlay = vmserver.make_overlay(install / "target.qcow2", work / "overlay.qcow2")
    (work / "OVMF_VARS.fd").write_bytes((install / "install" / "OVMF_VARS.fd").read_bytes())

    def start():
        return livevm.Vm(None, work, mem=args.mem, disks=[overlay], fresh_vars=False)

    facts = {}
    vm = start()
    try:
        firstboot_check.login(vm, user, password)
        if args.rpms:
            firstboot_check.install_rpms(vm, args.rpms)
        vm.run("S touch /etc/nisse-setup-done; sync", 60)
        vm.close()                  # a guest restart hangs under WHPX (N-307): power-cycle
        time.sleep(3)
        vm = start()
        firstboot_check.login(vm, user, password)
        time.sleep(20)
        log_in_graphically(vm, password)
        vm.prepare_session()
        vm.put("/tmp/mcp.py", MCP.encode())
        vm.shot("session.png")
        guest = Guest(vm)
        run_areas(guest, facts)
        facts["replies"] = guest.replies
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
        vm.close()
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: nisse's tools did their work on a real machine: packages (with a snapshot pair each), services, files (to the "
          "trash, and a system file through sudo), network (DNS, a WireGuard import), hardware (volume, display scale), a KDE "
          "setting changed and put back, a window launched and closed, a git push to a local repository, a board read")
    return 0


if __name__ == "__main__":
    sys.exit(main())
