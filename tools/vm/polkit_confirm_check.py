#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-812a: the person-only daemon methods ask polkit for the person's password, on a throwaway copy of the installed disk.

    python tools/vm/polkit_confirm_check.py --install-dir DIR --work W --rpms FOLDER

The harness machines carry root's /etc/nisse/confirm-off (no one there to type a password); this check takes it away and then,
as the person's own process (a user service, as the panel is), calls ReleaseKillSwitch on the real daemon:
  1. the call waits for the password box, and while the box is up the AI's screen tools refuse to type, press or click;
  2. the person's password typed into the box lets the call through, and a second call of the same process, soon after, is let
     through at once (the password is kept for that process);
  3. another process is asked again, and Escape on the box refuses the call in words;
  4. a box nobody answers refuses the call in words after 90 seconds.
Needs the daemon and screen RPMs of this change. Sees the box in box.png."""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import controls_check  # noqa: E402
import transfer_check  # noqa: E402
import vmserver  # noqa: E402

# Run as the person in a user service, as the panel is: calls the daemon once or twice and says how long each took.
CALLER = r"""import json, sys, time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)


def call():
    t0 = time.time()
    try:
        bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", "ReleaseKillSwitch",
                      GLib.Variant("(s)", ("desktop",)), None, Gio.DBusCallFlags.NONE, 90000, None)
        return {"ok": True, "seconds": round(time.time() - t0, 1)}
    except Exception as e:
        return {"ok": False, "error": str(e)[:300], "seconds": round(time.time() - t0, 1)}


out = [call()]
if sys.argv[1] == "twice":
    time.sleep(2)
    out.append(call())
print("CALLS " + json.dumps(out), flush=True)
"""

USER = "systemd-run --user --collect -q --pipe --wait "


def calls(text):
    for line in text.splitlines():
        if line.startswith("CALLS "):
            return json.loads(line[6:])
    return text[-500:]


# The US QWERTY key (QEMU's name) that makes each letter under US Dvorak: the rows qwertyuiop, asdf..., zxcv... give
# ',.pyfgcrl, aoeuidhtns, ;qjkxbmwvz. The digits are where US has them.
DVORAK = dict(zip("pyfgcrlaoeuidhtnsqjkxbmwvz",
                  ["r", "t", "y", "u", "i", "o", "p", "a", "s", "d", "f", "g", "h", "j", "k", "l", "semicolon",
                   "x", "c", "v", "b", "n", "m", "comma", "dot", "slash"]))


def key_names(password, dvorak=False):
    """QEMU's names for the keys that type the password and then Return. The screen service refuses every act while the
    password box is up (N-812d), so the person's keys come from the machine's own keyboard, as a real person's would. QEMU
    sends key positions, so under US Dvorak (screen_check's desktop layout) each letter is made by another key."""
    keys = []
    for ch in password:
        if ch.isascii() and ch.isdigit():
            keys.append(ch)
        elif ch.isascii() and ch.isalpha():
            key = DVORAK[ch.lower()] if dvorak else ch.lower()
            keys.append("shift-" + key if ch.isupper() else key)
        else:
            raise ValueError("only letters and digits can be typed this way")
    return keys + ["ret"]


def press(vm, keys):
    for key in keys:
        vm.monitor(f"sendkey {key}")


def refused_by_the_screen_tools(g, m):
    """The AI's screen tools while the box is up: every one of these is refused, in words, before it reaches the screen."""
    items = [["act", {"kind": "type", "text": "hunter2"}], ["act", {"kind": "key", "key": "Return"}],
             ["act", {"kind": "press", "control": "OK"}]]
    m.vm.put("/tmp/pk_items.json", json.dumps(items).encode())
    out = g.marked("python3 /tmp/ctl_mcp.py /tmp/pk_items.json 2>&1", 300)
    got = controls_check.answer(out)
    return got if got is not None else out[-500:]


def run(m, facts):
    g, vm = m.g, m.vm
    vm.put("/tmp/ctl_mcp.py", controls_check.CLIENT.encode())
    vm.put("/tmp/pk_caller.py", CALLER.encode())
    g.sh("S rm -f /etc/nisse/confirm-off; systemctl --user restart nisse-daemon; sleep 3")
    facts["marker_gone"] = g.marked("test -e /etc/nisse/confirm-off && echo present || echo gone")
    g.sh("nisse-screen observe >/dev/null 2>&1")

    # 1 and 2: one process, two calls; the first waits for the box
    g.sh(f"rm -f /tmp/pk_twice.out; ({USER}python3 /tmp/pk_caller.py twice > /tmp/pk_twice.out 2>&1 &); sleep 9")
    vm.shot("box.png")
    facts["screen_tools"] = refused_by_the_screen_tools(g, m)
    press(vm, key_names(m.password))
    time.sleep(10)
    facts["twice"] = calls(g.marked("cat /tmp/pk_twice.out", 60))

    # 3: another process is asked again; Escape refuses it
    g.sh(f"rm -f /tmp/pk_esc.out; ({USER}python3 /tmp/pk_caller.py once > /tmp/pk_esc.out 2>&1 &); sleep 9")
    vm.shot("box-again.png")
    press(vm, ["esc"])
    time.sleep(6)
    facts["escaped"] = calls(g.marked("cat /tmp/pk_esc.out", 60))

    # 4: nobody answers
    g.sh(f"rm -f /tmp/pk_late.out; ({USER}python3 /tmp/pk_caller.py once > /tmp/pk_late.out 2>&1 &); sleep 100")
    facts["unanswered"] = calls(g.marked("cat /tmp/pk_late.out", 60))
    vm.shot("after.png")


def judge(facts):
    problems = []

    def need(ok, text):
        if not ok:
            problems.append(text)

    need(facts.get("marker_gone") == "gone", "the harness marker could not be taken away")
    tools = facts.get("screen_tools")
    need(isinstance(tools, list) and len(tools) == 3 and all(t["error"] and "confirmation" in " ".join(t["text"]) for t in tools),
         "the screen tools did not refuse to type, press and click while the box was up: %r" % (tools,))
    twice = facts.get("twice")
    need(isinstance(twice, list) and len(twice) == 2 and all(c["ok"] for c in twice),
         "the typed password did not let both calls through: %r" % (twice,))
    if isinstance(twice, list) and len(twice) == 2:
        need(twice[0]["seconds"] >= 5, "the first call did not wait for the box: %r" % (twice,))
        need(twice[1]["seconds"] < 3, "the second call of the same process was asked again: %r" % (twice,))
    esc = facts.get("escaped")
    need(isinstance(esc, list) and len(esc) == 1 and not esc[0]["ok"] and esc[0]["seconds"] >= 5
         and ("cancel" in esc[0]["error"] or "not confirmed" in esc[0]["error"]),
         "another process was not asked again, or Escape did not refuse it in words: %r" % (esc,))
    late = facts.get("unanswered")
    need(isinstance(late, list) and len(late) == 1 and not late[0]["ok"] and "in time" in late[0]["error"],
         "a box nobody answered did not refuse the call in words: %r" % (late,))
    return problems


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--rpms", required=True, help="a folder of RPMs with the daemon and screen RPMs of this change")
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"polkit_confirm_check: the work folder {args.work} is on a network drive; use a local one")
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
    print("PASS: the call waited for the password box and the AI's screen tools refused to touch it; the typed password let it "
          "through and the same process again at once; another process was asked again and Escape refused it in words; an "
          "unanswered box refused it in words")
    return 0


if __name__ == "__main__":
    sys.exit(main())
