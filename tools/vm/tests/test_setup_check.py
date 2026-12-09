# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of setup_check.py (N-708)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import setup_check  # noqa: E402


def passing():
    return {"package": True, "service_active": "active", "service_enabled": "enabled", "saved": True, "private": True,
            "preamble_first": True, "titled": True, "turn_ended": True}


def test_a_full_run_passes():
    assert setup_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    for key, value, words in [
        ("package", False, "package"),
        ("service_active", "inactive", "running"),
        ("service_enabled", "disabled", "start"),
        ("saved", False, "kept"),
        ("private", False, "others"),
        ("preamble_first", False, "preamble"),
        ("titled", False, "Setup"),
        ("turn_ended", False, "finish"),
    ]:
        f = passing()
        f[key] = value
        problems = setup_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)


def test_the_script_installs_and_starts_what_the_sample_asks_for():
    steps = [s for s in setup_check.SCRIPT if "tool" in s]
    assert steps[0] == {"tool": "install_packages", "input": {"names": [setup_check.PACKAGE]}}
    assert {"tool": "change_service", "input": {"unit": setup_check.SERVICE, "action": "enable"}} in steps
    assert {"tool": "change_service", "input": {"unit": setup_check.SERVICE, "action": "start"}} in steps
    assert setup_check.PACKAGE in setup_check.PROMPT
