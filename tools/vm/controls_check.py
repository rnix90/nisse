#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-612: the AI's screen tools press a button by its name, on a throwaway copy of the installed disk.

    python tools/vm/controls_check.py --install-dir DIR --work W --rpms FOLDER

A yes/no dialog (kdialog) is opened in the person's session while accessibility is still off, as a fresh session has it. The AI's
screen tools, started as the plugin says, then observe: the answer must list the dialog's Yes and No by name, and accessibility
is on afterwards. With the kill switch on, a press of Yes is refused and the dialog stays open; a control that is not there is
named back as an error; then a press of Yes answers the dialog with yes, and the screen service's journal names the control.
Last (N-812b), the focus: a text box is not a password field, so a password act is refused; a password box is one.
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

# Run as the person after the first observe: every app on the accessibility bus, its windows with their states and how many
# named controls each holds, so a failure shows which window the tree calls active (the first run listed nothing although
# the dialog had focus on the screen).
TREE = r"""import json
from gi.repository import Gio, GLib
s = Gio.bus_get_sync(Gio.BusType.SESSION, None)
addr = s.call_sync("org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress", None, None, 0, 5000, None).unpack()[0]
b = Gio.DBusConnection.new_for_address_sync(addr, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
def call(d, p, i, m, a=None, sig=None):
    v = b.call_sync(d, p, i, m, GLib.Variant(sig, a) if sig else None, None, 0, 3000, None)
    return v.unpack() if v is not None else ()
def name(d, p):
    return call(d, p, "org.freedesktop.DBus.Properties", "Get", ("org.a11y.atspi.Accessible", "Name"), "(ss)")[0]
def kids(d, p):
    return call(d, p, "org.a11y.atspi.Accessible", "GetChildren")[0]
BITS = {1: "active", 12: "focused", 25: "showing", 30: "visible", 16: "modal"}
def count(n, depth=0):
    if depth > 30:
        return []
    d, p = n
    try:
        role = call(d, p, "org.a11y.atspi.Accessible", "GetRoleName")[0]
        nm = name(d, p)
        out = [role + ": " + nm] if nm.strip() and role in ("push button", "button", "check box", "menu item", "page tab", "link") else []
        for c in kids(d, p):
            out += count(c, depth + 1)
        return out
    except Exception as e:
        return ["error " + str(e)[:80]]
apps = []
for (d, p) in kids("org.a11y.atspi.Registry", "/org/a11y/atspi/accessible/root"):
    try:
        app = {"app": name(d, p), "windows": []}
        for (wd, wp) in kids(d, p):
            st = call(wd, wp, "org.a11y.atspi.Accessible", "GetState")[0]
            bits = [w for k, w in BITS.items() if (st[k // 32] >> (k % 32)) & 1]
            role = call(wd, wp, "org.a11y.atspi.Accessible", "GetRoleName")[0]
            ctl = count((wd, wp))
            app["windows"].append({"role": role, "name": name(wd, wp), "states": bits, "controls": len(ctl), "first": ctl[:4]})
        apps.append(app)
    except Exception as e:
        apps.append({"error": str(e)[:120]})
print("TREE " + json.dumps(apps))
"""


def helper_source():
    """The accessibility helper as nisse-screen carries it (src/atspi.rs), to run it by hand next to the tree."""
    text = (Path(__file__).resolve().parents[2] / "services/crates/nisse-screen/src/atspi.rs").read_text()
    return text.split('r#"', 1)[1].split('"#;', 1)[0]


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
    text = str(facts.get("focus_text", "")).splitlines()
    need(bool(text) and text[0].strip() not in ("", "password text") and "rc=0" in text,
         "the tree did not name a text box's focus as something other than a password field")
    need(facts.get("password_refused") is True, "a saved password was not refused where a text box had the focus")
    need("password text" in str(facts.get("focus_password", "")), "the tree did not call a password box's focus a password text")
    need(facts.get("password_let_in") is True,
         "the screen service refused a saved password for the focus where a password box had the focus")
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
    m.vm.put("/tmp/ctl_tree.py", TREE.encode())
    m.vm.put("/tmp/ctl_helper.py", helper_source().encode())
    tree = g.marked("python3 /tmp/ctl_tree.py 2>&1", 180)
    facts["tree"] = next((json.loads(x[5:]) for x in tree.splitlines() if x.startswith("TREE ")), tree[-800:])
    facts["helper_list"] = g.marked("python3 /tmp/ctl_helper.py list 2>&1; echo rc=$?", 120)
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
    pressed = calls("press_yes", [["act", {"kind": "press", "control": "Yes"}]])
    time.sleep(3)
    m.vm.shot("after.png")
    facts["dialog_rc"] = g.marked("cat /tmp/kd.rc 2>/dev/null")
    facts["pressed"] = bool(pressed) and not pressed[0]["error"] and facts["dialog_rc"] == "rc=0"
    facts["journal"] = g.marked("S journalctl -b -u nisse-screen --no-pager | grep -F 'act press' | tail -4")
    facts["recorded"] = "act press control=Yes" in facts["journal"]
    # N-812b: a saved password is typed only where the focus is a password field. The real tree says which: a text box has a role
    # of its own and a password box says "password text"; the act itself is refused before any wallet is opened.
    g.sh("(kdialog --title 'Focus Check' --inputbox 'A name:' >/dev/null 2>&1 &); sleep 6")
    facts["focus_text"] = g.marked("python3 /tmp/ctl_helper.py focus 2>&1; echo rc=$?", 120)
    refused = calls("password_in_text", [["act", {"kind": "password", "name": "focus-check"}]])
    facts["password_refused"] = bool(refused) and refused[0]["error"] and "password field" in " ".join(refused[0]["text"])
    g.sh("pkill -x kdialog; sleep 2")
    g.sh("(kdialog --title 'Focus Check' --password 'A secret:' >/dev/null 2>&1 &); sleep 6")
    facts["focus_password"] = g.marked("python3 /tmp/ctl_helper.py focus 2>&1; echo rc=$?", 120)
    # the installed service, not the harness's copy of the helper: a password box passes the focus check (no password is saved
    # under this name, so the act ends there, with that said instead; Qt calls the field "text" and only its role's number
    # says password, seen 2026-12-10)
    let_in = calls("password_in_password", [["act", {"kind": "password", "name": "focus-check"}]])
    facts["password_let_in"] = bool(let_in) and "password field" not in " ".join(let_in[0]["text"])
    g.sh("pkill -x kdialog")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", help="a folder of RPMs to install first; without it the image's own")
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
          "names the control; a saved password was refused where a text box had the focus, and the tree called a password "
          "box's focus a password text and the service let a saved password through there")
    return 0


if __name__ == "__main__":
    sys.exit(main())
