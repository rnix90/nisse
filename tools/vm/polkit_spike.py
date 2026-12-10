#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""N-812a spike: what polkit does for a user-session process that asks "may this process do X?" (CheckAuthorization on the system
bus, subject = the process), on a throwaway copy of the installed disk.

    python tools/vm/polkit_spike.py --install-dir DIR --work W

Questions, each answered in facts.json (a spike, not a gate):
  1. a user process may ask about itself and gets "not authorized, challenge" without interaction (flags 0);
  2. with interaction (flags 1) the desktop's polkit agent shows a box; the screenshot is kept; the person's password typed into it
     authorizes the call;
  3. a second ask from the SAME process, soon after, is answered without a box (auth_self_keep);
  4. a different process of the same user, right after, is challenged again (the keep is per process);
  5. an action with no interaction allowed answers a flag-0 ask with the same "challenge", and a rule that says YES for the person
     makes the harness able to run the other checks without a box (the test rule).
Nothing here is shipped.
"""
import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import transfer_check  # noqa: E402
import vmserver  # noqa: E402

POLICY = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE policyconfig PUBLIC "-//freedesktop//DTD PolicyKit Policy Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/PolicyKit/1/policyconfig.dtd">
<policyconfig>
  <vendor>nisse</vendor>
  <action id="org.nisse.spike">
    <description>Spike</description>
    <message>nisse spike: confirm with your password.</message>
    <defaults>
      <allow_any>no</allow_any>
      <allow_inactive>no</allow_inactive>
      <allow_active>auth_self_keep</allow_active>
    </defaults>
  </action>
</policyconfig>
"""

# runs as the person in the guest
CHECK = r'''import os, sys, time, json
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)


def start_time(pid):
    return int(open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split()[19])


def check(flags):
    pid = os.getpid()
    subject = GLib.Variant("(sa{sv})", ("unix-process", {"pid": GLib.Variant("u", pid),
                                                          "start-time": GLib.Variant("t", start_time(pid))}))
    args = GLib.Variant.new_tuple(subject, GLib.Variant("s", "org.nisse.spike"), GLib.Variant("a{ss}", {}),
                                  GLib.Variant("u", flags), GLib.Variant("s", ""))
    t0 = time.time()
    try:
        r = bus.call_sync("org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority",
                          "org.freedesktop.PolicyKit1.Authority", "CheckAuthorization", args, None,
                          Gio.DBusCallFlags.NONE, 150000, None)
        authorized, challenge, details = r.unpack()[0]
        return {"authorized": authorized, "challenge": challenge, "seconds": round(time.time() - t0, 1)}
    except Exception as e:
        return {"error": str(e)[:200], "seconds": round(time.time() - t0, 1)}


mode = sys.argv[1]
if mode == "zero":
    print("RESULT " + json.dumps(check(0)))
elif mode == "twice":
    first = check(1)
    time.sleep(2)
    second = check(0)
    print("RESULT " + json.dumps({"first": first, "second_same_process": second}))
'''


# The serial console's shell is a login session of its own with no seat: polkit says "not active" and refuses outright. The panel
# and the daemon are user services, which polkit places in the person's display session, so the asks run as one.
USER = "systemd-run --user --collect -q --pipe --wait "


def run(m, facts):
    g, vm = m.g, m.vm
    facts["sessions"] = g.marked("loginctl list-sessions --no-legend; loginctl show-session $(loginctl show-user $(id -u) -p Display --value) -p Active -p State -p Type -p Remote 2>&1")
    facts["agent"] = g.marked("pgrep -a -f polkit-kde | head -3; rpm -q polkit polkit-kde 2>&1 | head -3")
    vm.put("/tmp/org.nisse.spike.policy", POLICY.encode())
    vm.put("/tmp/pk.py", CHECK.encode())
    g.sh("S cp /tmp/org.nisse.spike.policy /usr/share/polkit-1/actions/org.nisse.spike.policy; sleep 2")
    facts["pkaction"] = g.marked("pkaction --action-id org.nisse.spike --verbose 2>&1 | head -12")

    def result(text):
        for line in text.splitlines():
            if line.startswith("RESULT "):
                return json.loads(line[7:])
        return text[-400:]

    facts["q1_zero"] = result(g.marked(USER + "python3 /tmp/pk.py zero 2>&1", 120))
    # q2 to q3: the same process asks twice; the first ask shows the agent's box
    g.sh("rm -f /tmp/twice.out; (" + USER + "python3 /tmp/pk.py twice > /tmp/twice.out 2>&1 &) ; sleep 8")
    vm.shot("box.png")
    # N-812d: what root can see while the box is up (the screen service is root and has no accessibility tree)
    HELPERS = ("ps -eo user,pid,ppid,lstart,args | grep -i 'polkit-agent-helper' | grep -v grep; "
               "systemctl list-units --all 'polkit-agent-helper*' --no-legend --no-pager; ls -l /run/polkit 2>&1 | head")
    facts["helpers_while_box"] = g.marked(HELPERS)
    facts["q2_windows"] = g.marked("nisse-screen observe 2>&1 | head -c 600")
    vm.put("/tmp/pw", m.password.encode())
    g.sh("nisse-screen act type --text-stdin </tmp/pw >/dev/null; nisse-screen act key --key Return >/dev/null; rm -f /tmp/pw; sleep 6")
    vm.shot("after-password.png")
    facts["helpers_after"] = g.marked(HELPERS)
    facts["q2_q3_twice"] = result(g.marked("cat /tmp/twice.out", 60))
    # q4: a new process of the same user, right after
    facts["q4_other_process"] = result(g.marked(USER + "python3 /tmp/pk.py zero 2>&1", 120))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--install-dir", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--mem", type=int, default=6144)
    args = ap.parse_args(argv)
    if vmserver.is_network_path(args.work):
        sys.exit(f"polkit_spike: the work folder {args.work} is on a network drive; use a local one")
    work = Path(args.work)
    facts = {}
    try:
        m = transfer_check.Machine(args.install_dir, work, None, args.mem)
        try:
            m.desktop()
            run(m, facts)
        finally:
            m.close()
    finally:
        work.mkdir(parents=True, exist_ok=True)
        (work / "facts.json").write_text(json.dumps(facts, indent=1))
    print(json.dumps(facts, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
