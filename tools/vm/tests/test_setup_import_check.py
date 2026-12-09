# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of setup_import_check.py (N-517b)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import setup_import_check  # noqa: E402


def passing():
    return {"kept": True, "choice_after": '"screen-remote": true', "setup_done": True, "app": True, "ssh_key": True,
            "ssh_private": True, "chromium_login": True, "wallet_password": True, "chromium_key": True, "kept_gone": True}


def test_a_full_run_passes():
    assert setup_import_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    for key, value, words in [("kept", False, "keep the file"), ("choice_after", "", "choice"), ("setup_done", False, "finish"),
                              ("app", False, "app"), ("ssh_private", False, "SSH key"), ("chromium_login", False, "Chromium"),
                              ("chromium_key", False, "wallet"), ("kept_gone", False, "still there")]:
        f = passing()
        f[key] = value
        problems = setup_import_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)
