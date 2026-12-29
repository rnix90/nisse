# SPDX-License-Identifier: GPL-2.0-or-later
"""What the check of the new Outlook calls a fault (N-927m). The machine itself is not part of these tests."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import new_outlook_check as check  # noqa: E402

GOOD = {
    "installed": True, "version": "Microsoft.OutlookForWindows_1.2026.1201.200_x64__8wekyb3d8bbwe", "engine": "nisse-wine", "menu": True, "window": True, "minutes_wanted": 10, "minutes_open": 10.2,
    "sign_in_page": True, "larger": True, "closed": True, "opened_again_from_the_menu": True, "link_opened_it": True, "unhandled": "",
}


def test_all_there_is_no_fault():
    assert check.judge(GOOD) == []


@pytest.mark.parametrize("fact, word", [("window", "window"), ("sign_in_page", "sign-in"), ("larger", "larger"), ("closed", "close"), ("opened_again_from_the_menu", "menu"), ("link_opened_it", "link"), ("menu", "menu")])
def test_each_thing_that_is_missing_is_one_fault(fact, word):
    found = check.judge({**GOOD, fact: False})
    assert len(found) == 1 and word in found[0], found


def test_the_faults_name_the_program():
    assert check.judge({}) == ["the new Outlook was not installed: it said nothing"]
    assert "the new Outlook was gone after 3.0 minutes" in check.judge({**GOOD, "minutes_open": 3.0})


def test_its_windows_are_told_apart():
    windows = [("Outlook - Connecting to nobody@example.invalid", 415, 272, 450, 519), ("Outlook", 0, 28, 1280, 1006), ("", 0, 0, 1280, 60)]
    assert check.main_window(windows) == (0, 28, 1280, 1006)
    assert check.sign_in(windows)
    assert check.main_window(windows[:1]) is None and not check.sign_in(windows[1:])


@pytest.mark.parametrize("name, small, large", [
    ("address", (480, 419), (640, 549)), ("continue", (644, 635), (804, 765)), ("microsoft 365", (400, 273), (560, 418)),
])
def test_the_page_is_in_the_middle_of_the_window(name, small, large):
    for window, wanted in (((4, 30, 952, 741), small), ((0, 28, 1280, 1006), large)):
        x, y = check.on_the_page(window, name)
        assert abs(x - wanted[0]) <= 6 and abs(y - wanted[1]) <= 12, (window, x, y)
