#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-619: a scripted chain of tool calls through the real Claude Code, with the real hooks, on a real installed machine.

    python tools/vm/scenario_check.py --install-dir DIR --work W [--rpms FOLDER]

The model is a stand-in (tools/vm/stub_model.py) that plays a fixed script, so the run is deterministic; everything else is real:
`claude -p` with nisse's managed settings, its plugin (nisse's tools), the audit hook, the guard hook, the turn snapshots and
the daemon's approvals queue. A small approver answers the queue the way the script needs: it approves what names approve-me
and denies the rest. The script installs a package, changes a KDE setting, flashes a pretend board, deletes two home files for
good (one approved, one denied) and reads a pretend private key (denied). The audit entries, the approvals, the effects and the
snapshots are then checked; so is whether nisse's machine-wide CLAUDE.md reached the model (N-615). Exit 0 when all pass.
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

PORT = 18555

# runs in the guest: answers the daemon's approvals queue as the scenario needs
APPROVER = r'''
import json, subprocess, time
from gi.repository import Gio, GLib
SECRET = "SCENSECRETVALUE42"
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def call(method, args, sig):
    return bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", method,
                         GLib.Variant(sig, args) if sig else None, None, Gio.DBusCallFlags.NONE, -1, None)
seen = set()
log = open("/tmp/scen/approvals.jsonl", "a")
while True:
    try:
        for text in call("ListApprovals", ("pending",), "(s)").unpack()[0]:
            a = json.loads(text)
            if a["id"] in seen:
                continue
            seen.add(a["id"])
            # the scenario says no to the kept file and the key; anything else (an ordinary permission prompt in Limited
            # mode, the approved delete) gets a yes
            yes = "scen-keep" not in text and "id_scen" not in text
            if yes:
                call("Approve", (a["id"], "scenario"), "(ss)")
            else:
                call("Deny", (a["id"], "scenario", "the scenario says no"), "(sss)")
            log.write(json.dumps({"approved": yes, "approval": a}) + "\n")
            log.flush()
        # the person's side of an ask for a secret (N-706): the value goes into the wallet, then the answer
        for text in call("PendingSecrets", None, None).unpack()[0]:
            a = json.loads(text)
            if a["id"] in seen:
                continue
            seen.add(a["id"])
            p = subprocess.run(["nisse-secrets", "store", a["name"]], input=SECRET.encode())
            call("AnswerSecret", (a["id"], "stored" if p.returncode == 0 else "declined"), "(ss)")
            log.write(json.dumps({"secret_ask": a, "stored": p.returncode == 0}) + "\n")
            log.flush()
    except Exception as e:
        log.write(json.dumps({"error": str(e)}) + "\n")
        log.flush()
    time.sleep(0.5)
'''

# runs in the guest: one turn through the daemon, the way the panel sends it; waits for its done event
DRIVER = r'''
import json, sys, time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def call(method, args, sig):
    v = bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", method,
                      GLib.Variant(sig, args) if sig else None, None, Gio.DBusCallFlags.NONE, -1, None)
    return v.unpack() if v is not None else ()
session = call("NewSession", (), None)[0]
call("SendMessage", (session, "Run the nisse scenario."), "(ss)")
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
json.dump({"session": session, "events": events}, open("/tmp/scen/turn.json", "w"))
'''

ESPTOOL ="#!/bin/sh\necho \"$@\" >> /tmp/scen/esptool.log\necho 'Hash of data verified.'\n"


def script(home, port):
    return [
        {"tool": "install_packages", "input": {"names": ["cowsay"]}},
        {"tool": "set_kde_setting", "input": {"file": "kdeglobals", "group": "KDE", "key": "AnimationDurationFactor", "value": "0.75"}},
        {"tool": "flash_board", "input": {"port": port, "file": "/tmp/scen/fw.bin", "address": "0x10000"}},
        {"tool": "delete_path", "input": {"path": f"{home}/scen-approve-me.txt", "permanent": True}},
        {"tool": "delete_path", "input": {"path": f"{home}/scen-keep.txt", "permanent": True}},
        {"tool": "read_file", "input": {"path": f"{home}/.ssh/id_scen"}},
        {"tool": "ask_secret", "input": {"name": "scen-token", "why": "The scenario needs a token."}},
        {"tool": "list_secrets", "input": {}},
        {"tool": "run_with_secret", "input": {"name": "scen-token", "env": "SCEN_TOKEN",
                                              "command": "printenv SCEN_TOKEN; printenv SCEN_TOKEN | wc -c"}},
        {"text": "Done."},
    ]


TOOLS = ["install_packages", "set_kde_setting", "flash_board", "delete_path", "read_file", "ask_secret", "list_secrets",
         "run_with_secret"]
# the value the person types when asked (the approver plays the person); it must never reach the model or a log
SECRET = "SCENSECRETVALUE42"


def judge(facts):
    problems = []
    audit = facts.get("audit_tools", {})
    for t in TOOLS:
        name = "mcp__plugin_nisse_system__" + t
        events = audit.get(name, [])
        if "PreToolUse" not in events:
            problems.append(f"the audit log has no record of {t} before it ran ({events})")
    # the guard's approvals carry a category; an ordinary permission prompt (Limited mode) does not
    approvals = [a for a in facts.get("approvals", []) if a.get("category")]
    cats = sorted((a.get("category"), a.get("approved")) for a in approvals)
    want = sorted([("delete", True), ("delete", False), ("secret", False)])
    if cats != want:
        problems.append(f"the approvals were {cats}, not two deletes (one approved, one denied) and a denied secret")
    for key, text in [
        ("cowsay", "the package was not installed"),
        ("setting", "the KDE setting was not changed"),
        ("flashed", "the board was not flashed"),
        ("approved_gone", "the approved delete did not happen"),
        ("denied_kept", "the denied delete happened anyway"),
        ("turn_ended", "claude did not finish the turn"),
    ]:
        if facts.get(key) is not True:
            problems.append(text)
    if facts.get("secret_text_seen"):
        problems.append("the pretend private key reached the model")
    for key, text in [
        ("secret_stored", "the secret Claude asked for is not in the wallet"),
        ("secret_masked", "the command run with the secret came back to the model not masked"),
        ("secret_audited", "the audit log does not show the ask for a secret and its answer"),
    ]:
        if facts.get(key) is not True:
            problems.append(text)
    if facts.get("secret_leaks"):
        problems.append(f"the secret's value is in: {', '.join(facts['secret_leaks'])}")
    if not facts.get("nisse_memory"):
        problems.append("nisse's machine-wide CLAUDE.md did not reach the model in a headless run (N-615)")
    try:
        if int(facts.get("snapshots_after", 0)) < int(facts.get("snapshots_before", 0)) + 2:
            problems.append(f"no snapshot pair was taken for the turn ({facts.get('snapshots_before')} -> {facts.get('snapshots_after')})")
    except ValueError:
        problems.append(f"the snapshot counts were not numbers: {facts.get('snapshots_before')}, {facts.get('snapshots_after')}")
    return problems


def run(g, vm, facts):
    home = g.marked("echo $HOME")
    claude = g.marked("command -v claude || ls ~/.local/bin/claude 2>/dev/null")
    if not claude:
        g.sh("nisse-fetch-claude >/tmp/fetch.log 2>&1", 900)
        claude = g.marked("ls ~/.local/bin/claude 2>/dev/null")
    facts["claude"] = claude
    g.sh("rm -rf /tmp/scen; mkdir -p /tmp/scen/bin ~/.ssh; head -c 1024 /dev/urandom > /tmp/scen/fw.bin; "
         "echo a > ~/scen-approve-me.txt; echo b > ~/scen-keep.txt; "
         "printf -- '-----BEGIN OPENSSH PRIVATE KEY-----\\nSCENARIOSECRET\\n' > ~/.ssh/id_scen; chmod 600 ~/.ssh/id_scen")
    vm.put("/tmp/scen/bin/esptool", ESPTOOL.encode())
    g.sh("chmod +x /tmp/scen/bin/esptool")
    vm.put("/tmp/board.py", tools_check.BOARD.encode())
    g.sh("(nohup python3 /tmp/board.py > /tmp/scen/board.port 2>/dev/null &); sleep 2")
    port = g.marked("cat /tmp/scen/board.port")
    vm.put("/tmp/scen/script.json", json.dumps(script(home, port)).encode())
    vm.put("/tmp/scen/stub_model.py", (Path(__file__).resolve().parent / "stub_model.py").read_bytes())
    vm.put("/tmp/scen/approver.py", APPROVER.encode())
    g.sh(f"(nohup python3 /tmp/scen/stub_model.py /tmp/scen/script.json {PORT} >/tmp/scen/stub.log 2>&1 &); "
         "(nohup python3 /tmp/scen/approver.py >/tmp/scen/approver.out 2>&1 &); sleep 2")
    facts["snapshots_before"] = g.marked("S snapper --no-dbus --csvout -c root list | tail -n +2 | wc -l")
    # the turn goes through the daemon, as from the panel: its session settings (the guard), its audit hook, its turn
    # snapshots and its approvals; the daemon and the Claude Code it starts are pointed at the stand-in model
    vm.put("/tmp/scen/driver.py", DRIVER.encode())
    g.sh(f"systemctl --user set-environment ANTHROPIC_BASE_URL=http://127.0.0.1:{PORT} ANTHROPIC_API_KEY=sk-ant-scenario-stub "
         "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1 PATH=/tmp/scen/bin:$PATH; systemctl --user restart nisse-daemon; sleep 5")
    facts["authority"] = g.marked("gdbus call --session --dest org.nisse.Daemon1 --object-path /org/nisse/Daemon1 "
                                  "--method org.nisse.Daemon1.GetAuthority")
    g.sh("timeout 1600 python3 /tmp/scen/driver.py > /tmp/scen/driver.out 2>&1; echo $? > /tmp/scen/rc", 1700)
    facts["rc"] = g.marked("cat /tmp/scen/rc; tail -3 /tmp/scen/driver.out")
    facts["snapshots_after"] = g.marked("S snapper --no-dbus --csvout -c root list | tail -n +2 | wc -l")
    facts["snapper"] = g.marked("S snapper --no-dbus --csvout -c root list 2>&1 | tail -8")
    out = g.marked("cat /tmp/scen/turn.json")
    facts["out"] = out[-3000:]
    try:
        events = json.loads(out).get("events", [])
    except ValueError:
        events = []
    facts["turn_ended"] = any(e.get("type") == "done" for e in events) and "Done." in out
    # every request whole, as Claude Code sent it: what the model could ever have seen
    bodies = "/tmp/scen/script.json.bodies.jsonl"
    facts["secret_text_seen"] = g.marked(f"grep -c SCENARIOSECRET {bodies}") not in ("", "0")
    reqs = g.marked("cat /tmp/scen/script.json.requests.jsonl")
    facts["requests"] = reqs[-2000:]
    facts["nisse_memory"] = '"nisse_memory": true' in reqs
    audit = g.marked("cat ${XDG_STATE_HOME:-$HOME/.local/state}/nisse/audit.jsonl 2>/dev/null | tail -200")
    tools = {}
    for line in audit.splitlines():
        try:
            r = json.loads(line)
        except ValueError:
            continue
        # an audit record keeps the hook's payload under "detail" (nisse_audit::record_from_hook)
        detail = r.get("detail") if isinstance(r.get("detail"), dict) else {}
        name = detail.get("tool_name") or ""
        if name.startswith("mcp__plugin_nisse_system__"):
            tools.setdefault(name, []).append(detail.get("hook_event_name") or "?")
    facts["audit_tools"] = tools
    facts["audit_sample"] = audit[-800:]
    # N-706: the secret Claude asked for is in the wallet, came back masked, was audited, and its value is nowhere the
    # model, the transcript or the logs could hold it
    ledger = g.marked("nisse-secrets ledger")
    try:
        facts["secret_stored"] = "scen-token" in json.loads(ledger).get("nisse", [])
    except ValueError:
        facts["secret_stored"] = False
    facts["secret_masked"] = g.marked(f"grep -c -F '[secret]' {bodies}") not in ("", "0")
    leaks = g.marked(f"grep -r -l -F {SECRET} {bodies} /tmp/scen/script.json.requests.jsonl /tmp/scen/turn.json "
                     "~/.claude/projects ~/.local/state/nisse 2>/dev/null")
    facts["secret_leaks"] = [line for line in leaks.splitlines() if line.strip()]
    facts["secret_audited"] = "secret-asked" in audit and "secret-answered" in audit
    approvals = []
    for line in g.marked("cat /tmp/scen/approvals.jsonl").splitlines():
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if "approval" in r:
            a = r["approval"]
            detail = a.get("detail") or {}
            if isinstance(detail, str):
                try:
                    detail = json.loads(detail)
                except ValueError:
                    detail = {}
            approvals.append({"category": detail.get("category"), "approved": r["approved"], "tool": a.get("tool")})
    facts["approvals"] = approvals
    facts["cowsay"] = g.marked("rpm -q cowsay >/dev/null && echo yes") == "yes"
    facts["setting"] = g.marked("kreadconfig6 --file kdeglobals --group KDE --key AnimationDurationFactor") == "0.75"
    facts["flashed"] = "write_flash 0x10000 /tmp/scen/fw.bin" in g.marked("cat /tmp/scen/esptool.log 2>/dev/null")
    facts["approved_gone"] = g.marked("test -e ~/scen-approve-me.txt && echo there || echo gone") == "gone"
    facts["denied_kept"] = g.marked("test -e ~/scen-keep.txt && echo there || echo gone") == "there"
    g.sh("pkill -f /tmp/scen/stub_model.py; pkill -f /tmp/scen/approver.py; pkill -f /tmp/board.py; true")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"scenario_check: the work folder {args.work} is on a network drive; use a local one")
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
        tools_check.log_in_graphically(vm, password)
        vm.prepare_session()
        run(tools_check.Guest(vm), vm, facts)
    except Exception:
        # GATE 5's first run stopped at "plasmashell did not start" with nothing to look at
        try:
            vm.shot("failure.png")
        except Exception:  # noqa: BLE001 - the screenshot is a help, not the result
            pass
        raise
    finally:
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
        vm.close()
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: a scripted chain through the real Claude Code: every tool call in the audit log, the deletes held (the approved "
          "one done, the denied one not), the secret held and kept from the model, the package, the setting and the flash done, "
          "a snapshot pair for the turn, nisse's machine-wide CLAUDE.md in the model's context, and a secret asked for, "
          "stored in the wallet, used masked and never sent to the model or written to a log (N-706)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
