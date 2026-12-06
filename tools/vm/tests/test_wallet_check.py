# SPDX-License-Identifier: GPL-2.0-or-later
"""N-515e: what the machine check of the wallet takes for a pass."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import wallet_check  # noqa: E402


def good():
    return {
        "login": "user",
        "default": True,
        "page": 1, "boxes": 0,
        "open": True, "header": [0, 1, 3, 2], "secret": "nisse-secret",
        "second_login": "user", "second_boxes": 0, "second_secret": "nisse-secret",
    }


def test_a_first_login_that_made_and_opened_the_wallet_without_a_box_passes():
    assert wallet_check.judge(good(), "installed") == []


def test_each_thing_that_can_go_wrong_is_said():
    wrong = {
        "login": "greeter",
        "default": False,
        "page": 0,
        "boxes": 1,
        "open": False,
        # a wallet made another way (GnuPG) cannot be opened by the login password
        "header": [0, 1, 2, 0],
        "second_login": "greeter",
        "second_boxes": 2,
        "second_secret": "",
    }
    for key, value in wrong.items():
        problems = wallet_check.judge({**good(), key: value}, "installed")
        assert len(problems) >= 1, key


def test_the_control_must_see_a_wallet_window_opened_on_purpose():
    facts = {"login": "user", "boxes": 1}
    assert wallet_check.judge(facts, "control") == []
    assert wallet_check.judge({**facts, "boxes": 0}, "control")
    assert wallet_check.judge({**facts, "boxes": "ERR"}, "control")
    assert wallet_check.judge({**facts, "login": "greeter"}, "control")


def test_the_live_setting_must_show_a_page_and_no_box():
    facts = {"login": "user", "default": True, "page": 1, "boxes": 0, "live_rc": "Enabled=false"}
    assert wallet_check.judge(facts, "live") == []
    for key, value in (("boxes", 1), ("page", 0), ("live_rc", "")):
        assert wallet_check.judge({**facts, key: value}, "live"), key


def test_a_check_that_broke_off_fails():
    assert wallet_check.judge({"broke": "login (TimeoutError)"}, "installed")
    assert wallet_check.judge({}, "installed")


def test_a_password_change_is_reported_not_judged_but_a_failed_login_still_fails():
    assert wallet_check.judge({"login": "user"}, "password") == []
    assert wallet_check.judge({"login": "greeter"}, "password")
