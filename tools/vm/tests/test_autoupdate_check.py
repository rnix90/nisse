# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of autoupdate_check.py (N-704)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import autoupdate_check  # noqa: E402


def passing():
    return {"idle_written": True, "idle_cleared": True, "counted": "security=1 other=0", "busy_skipped": True,
            "applied": {"probe": "2.0", "state": "pending-verify"}, "verified": {"state": "idle", "last": "verified"},
            "broken_applied": {"probe": "4.0", "state": "pending-verify"}, "guest_rebooted": True,
            "rolled_back": {"probe": "2.0", "last": "rolled-back"}}


def test_a_full_run_passes():
    assert autoupdate_check.judge(passing()) == []


def test_each_step_is_named_when_it_fails():
    cases = [
        ("idle_written", False, "idle file"),
        ("idle_cleared", False, "came back"),
        ("counted", "security=0 other=0", "count"),
        ("busy_skipped", False, "busy"),
        ("applied", {"probe": "1.0", "state": "idle"}, "not applied"),
        ("verified", {"state": "pending-verify", "last": ""}, "not verified"),
        ("broken_applied", {"probe": "2.0", "state": "idle"}, "broken"),
        ("guest_rebooted", False, "watchdog"),
        ("rolled_back", {"probe": "4.0", "last": "verified"}, "rolled back"),
    ]
    for key, value, words in cases:
        f = passing()
        f[key] = value
        problems = autoupdate_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)


def test_a_run_that_stopped_early_fails():
    assert autoupdate_check.judge({}) != []
