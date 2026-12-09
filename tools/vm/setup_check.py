#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-708: setup from a written description, on an installed disk, through the daemon's RunSetup and the real Claude Code.

    python tools/vm/setup_check.py --install-dir DIR --work W --rpms FOLDER

The model is the stand-in of N-619 (tools/vm/stub_model.py) playing a fixed script: install a package, enable and start the
SSH server, then a summary. The sample description asks for exactly that. Checked: the package and the service are as asked,
the description is kept on the machine for the person alone, the model's first request has the approved preamble (N-707)
before the description, the session is titled Setup, and the turn finished. Exit 0 when all pass.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import firstboot_check  # noqa: E402
import livevm  # noqa: E402
import tools_check  # noqa: E402
import vmserver  # noqa: E402

PORT = 18556
PACKAGE = "cowsay"
SERVICE = "sshd.service"
PROMPT = f"Install {PACKAGE}, and turn on the SSH server so it starts with the computer."
SCRIPT = [
    {"tool": "install_packages", "input": {"names": [PACKAGE]}},
    {"tool": "change_service", "input": {"unit": SERVICE, "action": "enable"}},
    {"tool": "change_service", "input": {"unit": SERVICE, "action": "start"}},
    {"text": f"Done: {PACKAGE} is installed, and the SSH server is on and starts with the computer."},
]
# a line of the approved preamble (packaging/rpm/nisse-daemon/setup-preamble.md)
PREAMBLE_MARK = "You are setting up a nisse computer"

DRIVER = r'''
import json, sys, time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def call(method, args, sig):
    v = bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", method,
                      GLib.Variant(sig, args) if sig else None, None, Gio.DBusCallFlags.NONE, -1, None)
    return v.unpack() if v is not None else ()
prompt = open("/tmp/setup/prompt.txt").read()
session = call("RunSetup", (prompt,), "(s)")[0]
events, seq, end = [], 0, time.time() + 1500
while time.time() < end:
    page = json.loads(call("EventsSince", (session, seq, 200), "(stu)")[0])
    if isinstance(page, dict):
        page = page.get("events", [])
    for e in page:
        events.append(e)
        seq = max(seq, e.get("seq", seq))
    if any(e.get("type") == "done" for e in events):
        break
    time.sleep(1)
sessions = [json.loads(s) for s in call("ListSessions", None, None)[0]]
json.dump({"session": session, "events": events, "sessions": sessions}, open("/tmp/setup/turn.json", "w"))
'''


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("package") is True, f"the package {PACKAGE} was not installed")
    need(facts.get("service_active") == "active", f"the SSH server is not running: {facts.get('service_active')}")
    need(facts.get("service_enabled") == "enabled", f"the SSH server does not start with the computer: {facts.get('service_enabled')}")
    need(facts.get("saved") is True, "the description was not kept on the machine")
    need(facts.get("private") is True, "the saved description can be read by others")
    need(facts.get("preamble_first") is True, "the model's first request did not have the preamble before the description")
    need(facts.get("titled") is True, "the session is not titled Setup")
    need(facts.get("turn_ended") is True, "the setup did not finish with its summary")
    return problems


def run(g, vm, facts):
    g.sh("rm -rf /tmp/setup; mkdir -p /tmp/setup")
    vm.put("/tmp/setup/prompt.txt", PROMPT.encode())
    vm.put("/tmp/setup/script.json", json.dumps(SCRIPT).encode())
    vm.put("/tmp/setup/stub_model.py", (Path(__file__).resolve().parent / "stub_model.py").read_bytes())
    vm.put("/tmp/setup/driver.py", DRIVER.encode())
    g.sh(f"(nohup python3 /tmp/setup/stub_model.py /tmp/setup/script.json {PORT} >/tmp/setup/stub.log 2>&1 &); sleep 2")
    g.sh(f"systemctl --user set-environment ANTHROPIC_BASE_URL=http://127.0.0.1:{PORT} ANTHROPIC_API_KEY=sk-ant-setup-stub "
         "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1; systemctl --user restart nisse-daemon; sleep 5")
    g.sh("timeout 1600 python3 /tmp/setup/driver.py > /tmp/setup/driver.out 2>&1", 1700)
    facts["driver"] = g.marked("tail -3 /tmp/setup/driver.out")
    turn = g.marked("cat /tmp/setup/turn.json")
    try:
        t = json.loads(turn)
    except ValueError:
        t = {}
    events = t.get("events", [])
    facts["turn_ended"] = any(e.get("type") == "done" for e in events) and "Done:" in turn
    facts["titled"] = any(s.get("id") == t.get("session") and s.get("title") == "Setup" for s in t.get("sessions", []))
    facts["package"] = g.marked(f"rpm -q {PACKAGE} >/dev/null && echo yes") == "yes"
    facts["service_active"] = g.marked(f"systemctl is-active {SERVICE}")
    facts["service_enabled"] = g.marked(f"systemctl is-enabled {SERVICE}")
    saved = "${XDG_CONFIG_HOME:-$HOME/.config}/nisse/setup-prompt.md"
    facts["saved"] = g.marked(f"cat {saved}") == PROMPT
    facts["private"] = g.marked(f"stat -c %a {saved}") == "600"
    # the first request of the scripted conversation: the preamble first, then the description
    first = g.marked("grep -m1 -F 'You are setting up' /tmp/setup/script.json.bodies.jsonl")
    try:
        body = json.dumps(json.loads(first))
        facts["preamble_first"] = (PREAMBLE_MARK in body and PROMPT in body
                                   and body.index(PREAMBLE_MARK) < body.index(PROMPT))
    except ValueError:
        facts["preamble_first"] = False
    g.sh("pkill -f /tmp/setup/stub_model.py; true")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True)
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"setup_check: the work folder {args.work} is on a network drive; use a local one")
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
        firstboot_check.install_rpms(vm, args.rpms)
        vm.run("S touch /etc/nisse-setup-done; sync", 60)
        vm.close()                  # a guest restart hangs under WHPX (N-307): power-cycle
        time.sleep(3)
        vm = start()
        firstboot_check.login(vm, user, password)
        time.sleep(20)
        tools_check.log_in_graphically(vm, password)
        vm.prepare_session()
        run(tools_check.Guest(vm), vm, facts)
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
        vm.close()
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: a setup from a written description through the real Claude Code: the package installed, the SSH server on "
          "and enabled, the description kept for the person alone, the preamble first, the session titled Setup, a summary")
    return 0


if __name__ == "__main__":
    sys.exit(main())
