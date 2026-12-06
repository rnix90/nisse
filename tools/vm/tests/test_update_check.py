# SPDX-License-Identifier: GPL-2.0-or-later
"""N-308a: what the machine check of an installed nisse's update takes for a pass."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import update_check  # noqa: E402

BEFORE = {
    "qt6-qtbase": "6.10.2-2.fc44", "plasma-workspace": "6.6.4-1.fc44", "plasma-keyboard": "6.6.4-1.fc44.nisse1",
    "systemd": "259.5-1.fc44", "openssl-libs": "3.5.5-1.fc44", "kernel": "6.19.10-300.fc44.x86_64",
}
AFTER = {**BEFORE, "systemd": "259.10-1.fc44", "openssl-libs": "3.5.9-1.fc44", "kernel": "7.3.6-200.fc44.x86_64"}


def good():
    return {
        "before": dict(BEFORE),
        "run": "snapshot 3 taken: the way back\nupdate applied: 958 packages changed (kernel changed: yes)\nrc=0",
        "pending": "state=pending-verify\nsnapshot=3",
        "status": "state=idle\nlast=verified\napplied-at=1",
        "after": dict(AFTER),
        "failed_before": [], "failed_after": [],
        "libraries": "",
        "panel": True,
        "logins": ["user"] * 6,
        "second": "nothing to update\nrc=0",
        "second_status": "state=idle\nlast=nothing-to-do\napplied-at=2",
        "snapshots": ["7", "7"],
        "still_offered": "300",
    }


def test_an_update_that_was_taken_and_verified_passes():
    assert update_check.judge(good()) == []


def test_each_thing_that_can_go_wrong_is_said():
    wrong = {
        "run": "dnf upgrade failed: Failed to resolve the transaction\nrc=1",
        "pending": "state=failed",
        # what the watchdog leaves after undoing the update
        "status": "state=idle\nlast=rolled-back",
        "failed_after": ["nisse-daemon.service"],
        "libraries": "/usr/bin/nisse-panel: undefined symbol: _ZN7QObject",
        "panel": False,
        "logins": ["user", "user", "greeter", "user", "user", "user"],
        "second": "update applied: 3 packages changed\nrc=0",
        "second_status": "state=pending-verify",
        # a no-op run that leaves its snapshot behind
        "snapshots": ["7", "8"],
    }
    for key, value in wrong.items():
        problems = update_check.judge({**good(), key: value})
        assert len(problems) == 1, (key, problems)


def test_qt_plasma_and_the_patched_keyboard_stay_while_the_rest_moves():
    for name, value in (("qt6-qtbase", "6.11.2-1.fc44"), ("plasma-workspace", "6.8.4-1.fc44"),
                        ("plasma-keyboard", "6.6.4-1.fc44"), ("systemd", BEFORE["systemd"]),
                        ("openssl-libs", BEFORE["openssl-libs"]), ("kernel", BEFORE["kernel"])):
        problems = update_check.judge({**good(), "after": {**AFTER, name: value}})
        assert len(problems) == 1, (name, problems)


def test_a_disk_without_the_patched_keyboard_cannot_show_it_was_kept():
    facts = good()
    facts["before"]["plasma-keyboard"] = facts["after"]["plasma-keyboard"] = "6.6.4-1.fc44"
    assert update_check.judge(facts)


def test_a_check_that_broke_off_fails():
    assert update_check.judge({"broke": "update (TimeoutError)"})
    assert update_check.judge({})
