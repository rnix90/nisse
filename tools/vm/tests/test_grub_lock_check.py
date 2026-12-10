# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of grub_lock_check.py (N-518f)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import grub_lock_check  # noqa: E402


def passing():
    return {"locked": "locked=yes", "cfg_has_superuser": True, "user_cfg_mode": "600", "unattended": True, "nisse_rows_open": True,
            "unlocked": "locked=no", "cfg_clean": True, "unattended_after": True}


def test_a_full_run_passes():
    assert grub_lock_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    for key, value, words in [("locked", "error", "lock-editing"), ("cfg_has_superuser", False, "password hash"), ("user_cfg_mode", "644", "root's alone"),
                              ("unattended", False, "nobody at the keyboard"), ("nisse_rows_open", False, "unrestricted"),
                              ("unlocked", "", "unlock-editing"), ("cfg_clean", False, "still there after unlocking"),
                              ("unattended_after", False, "after unlocking")]:
        f = passing()
        f[key] = value
        problems = grub_lock_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)
