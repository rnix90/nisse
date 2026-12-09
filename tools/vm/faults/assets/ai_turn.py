#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage 8 fault scenarios: one turn through nisse's daemon, as the panel sends it, in the person's session (run as the person).

    python3 ai_turn.py MESSAGE OUT [--timeout SECONDS] [--session ID | --same-as EARLIER_OUT]

Sends MESSAGE in a new session (or the one given, or the one an earlier run used) and waits for the turn's done event. Prints
one line each: "SESSION id", "ERROR: message" for every error event, "TEXT: the answer", then "TURN DONE" or "TURN NOT DONE"
(no done event in time) or "REFUSED: why" (the daemon would not take the message). Writes OUT (JSON: session and events) and
OUT.txt (the printed lines). Exit 0 when the turn ended (done), 1 otherwise.
"""
import argparse
import json
import os
import sys
import time

from gi.repository import Gio, GLib

if "DBUS_SESSION_BUS_ADDRESS" not in os.environ:
    os.environ["DBUS_SESSION_BUS_ADDRESS"] = f"unix:path=/run/user/{os.getuid()}/bus"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("message")
    ap.add_argument("out")
    ap.add_argument("--timeout", type=float, default=900)
    ap.add_argument("--session")
    ap.add_argument("--same-as")
    args = ap.parse_args()
    lines = []

    def say(text):
        print(text, flush=True)
        lines.append(text)

    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)

    def call(method, values=None, sig=None):
        v = bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", method,
                          GLib.Variant(sig, values) if sig else None, None, Gio.DBusCallFlags.NONE, -1, None)
        return v.unpack() if v is not None else ()

    session = args.session
    if args.same_as:
        session = json.load(open(args.same_as))["session"]
    if not session:
        session = call("NewSession")[0]
    say(f"SESSION {session}")
    # the events already there are not this turn's
    page = json.loads(call("EventsSince", (session, 0, 1000), "(stu)")[0])
    seq = page.get("last_seq", 0) if isinstance(page, dict) else 0
    try:
        call("SendMessage", (session, args.message), "(ss)")
    except GLib.Error as e:
        say(f"REFUSED: {e.message}")
        json.dump({"session": session, "events": [], "refused": e.message}, open(args.out, "w"))
        open(args.out + ".txt", "w").write("\n".join(lines) + "\n")
        return 1
    events, text, done = [], [], False
    end = time.time() + args.timeout
    while time.time() < end and not done:
        page = json.loads(call("EventsSince", (session, seq, 200), "(stu)")[0])
        for e in page.get("events", []) if isinstance(page, dict) else page:
            events.append(e)
            seq = max(seq, e.get("seq", seq))
            if e.get("type") == "error":
                say("ERROR: " + e.get("message", ""))
            elif e.get("type") == "chunk":
                text.append(e.get("text", ""))
            elif e.get("type") == "done":
                done = True
        time.sleep(1)
    if text:
        say("TEXT: " + "".join(text).replace("\n", " ")[:500])
    say("TURN DONE" if done else "TURN NOT DONE")
    json.dump({"session": session, "events": events}, open(args.out, "w"))
    open(args.out + ".txt", "w").write("\n".join(lines) + "\n")
    return 0 if done else 1


if __name__ == "__main__":
    sys.exit(main())
