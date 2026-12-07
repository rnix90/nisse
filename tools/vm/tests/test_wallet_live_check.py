# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515e: the judge of tools/vm/wallet_live_check.py (a real live session of the ISO: the wallet is switched off for the live
person even though KDE writes its own kwalletrc at login, and the first browser start opens no wallet window)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import wallet_live_check as w  # noqa: E402

GOOD_RC = "[Migration]\nalreadyMigrated=true\n\n[Wallet]\nEnabled=false\n"


def test_a_switched_off_wallet_and_no_box_passes():
    assert w.judge({"rc": GOOD_RC, "boxes": 0, "page": 1}) == []


def test_kdes_own_file_without_the_switch_fails():
    problems = w.judge({"rc": "[Migration]\nalreadyMigrated=true\n", "boxes": 0, "page": 1})
    assert len(problems) == 1 and "switched off" in problems[0]


def test_enabled_false_outside_the_wallet_group_does_not_count():
    assert w.judge({"rc": "[Other]\nEnabled=false\n", "boxes": 0, "page": 1})


def test_a_wallet_window_fails():
    problems = w.judge({"rc": GOOD_RC, "boxes": 1, "page": 1})
    assert len(problems) == 1 and "wallet window" in problems[0]


def test_a_page_that_did_not_load_fails():
    assert w.judge({"rc": GOOD_RC, "boxes": 0, "page": 0})


def test_a_count_kwin_could_not_give_fails():
    assert w.judge({"rc": GOOD_RC, "boxes": "ERR", "page": 1})


def test_wallet_enabled_reads_the_wallet_group_only():
    assert w.wallet_enabled(GOOD_RC) is False
    assert w.wallet_enabled("[Migration]\nalreadyMigrated=true\n") is None
    assert w.wallet_enabled("[Wallet]\nFirst Use=false\nEnabled=true\n") is True
