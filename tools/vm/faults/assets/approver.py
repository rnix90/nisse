#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage 8 fault scenarios: plays the person at nisse's approvals queue (run as the person, in the background).

    python3 approver.py LOG

Every pending approval whose text holds "approve-me" is approved, one holding "deny-me" is denied, and anything else (an
ordinary permission prompt) is approved. Each answer is appended to LOG as a JSON line. Runs until stopped.
"""
import json
import os
import sys
import time

from gi.repository import Gio, GLib

if "DBUS_SESSION_BUS_ADDRESS" not in os.environ:
    os.environ["DBUS_SESSION_BUS_ADDRESS"] = f"unix:path=/run/user/{os.getuid()}/bus"

bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)


def call(method, values=None, sig=None):
    return bus.call_sync("org.nisse.Daemon1", "/org/nisse/Daemon1", "org.nisse.Daemon1", method,
                         GLib.Variant(sig, values) if sig else None, None, Gio.DBusCallFlags.NONE, -1, None)


seen = set()
log = open(sys.argv[1], "a")
while True:
    try:
        for text in call("ListApprovals", ("pending",), "(s)").unpack()[0]:
            a = json.loads(text)
            if a["id"] in seen:
                continue
            seen.add(a["id"])
            yes = "deny-me" not in text
            if yes:
                call("Approve", (a["id"], "fault scenario"), "(ss)")
            else:
                call("Deny", (a["id"], "fault scenario", "the scenario says no"), "(sss)")
            log.write(json.dumps({"approved": yes, "approval": a}) + "\n")
            log.flush()
    except Exception as e:  # noqa: BLE001 - the daemon may be restarting (N-809); keep playing the person
        log.write(json.dumps({"error": str(e)}) + "\n")
        log.flush()
    time.sleep(0.5)
