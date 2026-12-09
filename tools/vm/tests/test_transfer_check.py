# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of transfer_check.py (N-517b)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import transfer_check  # noqa: E402


def passing():
    return {"baseline": 1500, "exported": True, "clear_hits": 0, "wrong_refused": True, "wrong_left_nothing": True, "app": True,
            "ssh_key": True, "ssh_private": True, "chromium_login": True, "kept": True, "kept_clear_hits": 0,
            "nothing_unpacked": True, "choice_after": '"screen-remote": true', "wallet_password": True, "chromium_key": True,
            "kept_gone": True}


def test_a_full_run_passes():
    assert transfer_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    for key, value, words in [
        ("baseline", "No such file", "first boot"),
        ("exported", False, "export"),
        ("clear_hits", 2, "in the clear"),
        ("wrong_refused", False, "wrong passphrase"),
        ("wrong_left_nothing", False, "wrong passphrase"),
        ("app", False, "app"),
        ("ssh_key", False, "SSH key"),
        ("ssh_private", False, "SSH key"),
        ("chromium_login", False, "Chromium login"),
        ("kept", False, "sealed passphrase"),
        ("kept_clear_hits", 1, "sealed passphrase"),
        ("nothing_unpacked", False, "unpacked copy"),
        ("choice_after", "", "choice"),
        ("wallet_password", False, "wallet"),
        ("chromium_key", False, "wallet"),
        ("kept_gone", False, "kept file"),
    ]:
        f = passing()
        f[key] = value
        problems = transfer_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)
