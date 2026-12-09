#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-612: the AI's screen tools press a button by its name, on a throwaway copy of the installed disk.

    python tools/vm/controls_check.py --install-dir DIR --work W --rpms FOLDER

A yes/no dialog (kdialog) is opened in the person's session while accessibility is still off, as a fresh session has it. The AI's
screen tools, started as the plugin says, then observe: the answer must list the dialog's Yes and No by name, and accessibility
is on afterwards. With the kill switch on, a press of Yes is refused and the dialog stays open; a control that is not there is
named back as an error; then a press of Yes answers the dialog with yes, and the screen service's journal names the control.
Exit 0 when all pass.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import transfer_check  # noqa: E402
import vmserver  # noqa: E402

# Run as the person: starts the AI's screen tools exactly as the plugin says and makes the calls listed in a JSON file.
CLIENT = r"""import json, subprocess, sys
config = json.load(open("/usr/share/nisse/claude-plugins/screen/.mcp.json"))
server = next(iter(config["mcpServers"].values()))
tools = subprocess.Popen([server["command"]] + server.get("args", []), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         text=True)


def ask(number, method, params):
    tools.stdin.write(json.dumps({"jsonrpc": "2.0", "id": number, "method": method, "params": params}) + chr(10))
    tools.stdin.flush()
    return json.loads(tools.stdout.readline())["result"]


ask(1, "initialize", {})
out = []
for number, (name, arguments) in enumerate(json.load(open(sys.argv[1])), start=10):
    r = ask(number, "tools/call", {"name": name, "arguments": arguments})
    out.append({"error": bool(r.get("isError")), "text": [p["text"] for p in r["content"] if p["type"] == "text"]})
print("MCP " + json.dumps(out))
tools.stdin.close()
tools.wait(10)
"""

SWITCH = "busctl --user call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1"
A11Y = ("gdbus call --session --dest org.a11y.Bus --object-path /org/a11y/bus "
        "--method org.freedesktop.DBus.Properties.Get org.a11y.Status IsEnabled")
DIALOG_OPEN = "pgrep -x kdialog >/dev/null && echo open || echo closed"


def answer(output):
    """The client's list of tool answers, or None when it printed none."""
    for line in output.splitlines():
        if line.startswith("MCP "):
            return json.loads(line[4:])
    return None


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("listed") is True, "observe did not list the dialog's Yes and No by name")
    need(facts.get("a11y_on") is True, "accessibility was not on after the first observe")
    need(facts.get("stopped_refused") is True and facts.get("stopped_open") is True,
         "a press went through, or the dialog closed, while the kill switch was on")
    need(facts.get("unknown_refused") is True, "a control that is not there was not named back as an error")
    need(facts.get("pressed") is True, "pressing Yes by name did not answer the dialog with yes")
    need(facts.get("recorded") is True, "the screen service's journal does not name the pressed control")
    return problems


def run(m, facts):
    g = m.g
    m.vm.put("/tmp/ctl_mcp.py", CLIENT.encode())

    def calls(name, items):
        m.vm.put(f"/tmp/{name}.json", json.dumps(items).encode())
        out = g.marked(f"python3 /tmp/ctl_mcp.py /tmp/{name}.json 2>&1", 300)
        got = answer(out)
        facts[name] = got if got is not None else out[-600:]
        return got or []

    facts["a11y_before"] = g.marked(A11Y)
    g.sh("rm -f /tmp/kd.rc; (kdialog --title 'Controls Check' --yesno 'Is this a check?' ; echo rc=$? > /tmp/kd.rc) "
         ">/dev/null 2>&1 & sleep 6")
    m.vm.shot("dialog.png")
    seen = calls("observe", [["observe", {}]])
    said = "\n".join(seen[0]["text"]) if seen else ""
    facts["listed"] = "push button: Yes" in said and "push button: No" in said
    facts["a11y_on"] = "true" in g.marked(A11Y)
    # the kill switch on: the service says no, nothing is pressed
    g.sh(f"{SWITCH} EngageKillSwitch ss desktop check")
    stopped = calls("stopped", [["act", {"kind": "press", "control": "Yes"}]])
    time.sleep(2)
    facts["stopped_refused"] = bool(stopped) and stopped[0]["error"]
    facts["stopped_open"] = g.marked(DIALOG_OPEN) == "open"
    g.sh(f"{SWITCH} ReleaseKillSwitch s desktop")
    time.sleep(2)
    unknown = calls("unknown", [["act", {"kind": "press", "control": "Maybe Later"}]])
    facts["unknown_refused"] = bool(unknown) and unknown[0]["error"] and g.marked(DIALOG_OPEN) == "open"
    pressed = calls("pressed", [["act", {"kind": "press", "control": "Yes"}]])
    time.sleep(3)
    m.vm.shot("after.png")
    facts["dialog_rc"] = g.marked("cat /tmp/kd.rc 2>/dev/null")
    facts["pressed"] = bool(pressed) and not pressed[0]["error"] and facts["dialog_rc"] == "rc=0"
    facts["journal"] = g.marked("S journalctl -b -u nisse-screen --no-pager | grep -F 'act press' | tail -4")
    facts["recorded"] = "act press control=Yes" in facts["journal"]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True)
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"controls_check: the work folder {args.work} is on a network drive; use a local one")
    work = Path(args.work)
    facts = {}
    try:
        m = transfer_check.Machine(args.install_dir, work, args.rpms, args.mem)
        try:
            m.desktop()
            run(m, facts)
        finally:
            m.close()
    finally:
        work.mkdir(parents=True, exist_ok=True)
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
    problems = judge(facts)
    for p in problems:
        print("FAIL: " + p)
    if problems:
        return 1
    print("PASS: observe listed the dialog's controls by name and turned accessibility on; a press was refused while the kill "
          "switch was on and a missing control was named back; pressing Yes by name answered the dialog, and the journal "
          "names the control")
    return 0


if __name__ == "__main__":
    sys.exit(main())
