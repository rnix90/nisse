# SPDX-License-Identifier: GPL-2.0-or-later
"""What the check of Teams calls a fault (N-927m). The machine itself is not part of these tests."""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import teams_check  # noqa: E402

GOOD = {
    "installed": True, "version": "MSTeams_26334.1708.5530.6563_x64__8wekyb3d8bbwe", "engine": "nisse-wine", "menu": True, "window": True, "minutes_wanted": 10, "minutes_open": 10.2,
    "sign_in_page": True, "larger": True, "in_panel_after_close": True, "opened_again_from_the_menu": True, "link_opened_it": True, "unhandled": "",
    "bar_seen_through": True,
}


def test_all_there_is_no_fault():
    assert teams_check.judge(GOOD) == []


@pytest.mark.parametrize("fact, word", [
    ("window", "window"), ("sign_in_page", "sign-in"), ("larger", "larger"), ("in_panel_after_close", "panel"), ("opened_again_from_the_menu", "menu"), ("link_opened_it", "link"), ("menu", "menu"),
    ("bar_seen_through", "title bar"),
])
def test_each_thing_that_is_missing_is_one_fault(fact, word):
    found = teams_check.judge({**GOOD, fact: False})
    assert len(found) == 1 and word in found[0], found


def test_what_was_not_installed_is_the_only_fault():
    assert teams_check.judge({"installed": False, "install_said": "Microsoft Teams could not be downloaded."}) == ["Teams was not installed: Microsoft Teams could not be downloaded."]
    assert teams_check.judge({}) == ["Teams was not installed: it said nothing"]


def test_what_wine_says_all_day_is_no_crash():
    assert teams_check.crashed("037c:err:ntdll:NtQueryInformationToken Unhandled token information class TokenSecurityAttributes\n") == ""
    assert "0xc0000005" in teams_check.crashed("a\nwine: Unhandled exception 0xc0000005 in thread 24 at address 0\nb")
    assert "stack overflow" in teams_check.crashed("0024:err:virtual:virtual_setup_exception stack overflow 1234 bytes")
    assert "Aborting" in teams_check.crashed("wine: Call from 000 to unimplemented function x.dll.Y, aborting".replace("aborting", "Aborting"))


def test_a_crash_another_engine_and_a_short_life_are_faults():
    assert "crash" in teams_check.judge({**GOOD, "unhandled": "Unhandled exception"})[0]
    assert "wine" in teams_check.judge({**GOOD, "engine": "wine"})[0]
    assert "3.0 minutes" in teams_check.judge({**GOOD, "minutes_open": 3.0})[0]


def test_the_windows_of_teams_are_told_apart():
    windows = [("Microsoft Teams", 128, 229, 1024, 576), ("Sign in to Microsoft Teams", 412, 242, 456, 551), ("", 132, 229, 1016, 48), ("Plasma", 0, 0, 1920, 1080)]
    assert teams_check.main_window(windows) == (128, 229, 1024, 576)
    assert teams_check.sign_in(windows)
    assert teams_check.main_window(windows[1:]) is None and not teams_check.sign_in(windows[:1])


def test_where_to_click_goes_with_the_window():
    assert teams_check.button((128, 229, 1024, 576), "sign in") == (392, 601)
    assert teams_check.button((128, 202, 1024, 633), "sign in") == (392, 602)       # its page is in the middle
    assert teams_check.button((128, 229, 1024, 576), "larger") == (1082, 253)
    assert teams_check.button((0, 0, 1280, 1034), "close") == (1254, 24)


def test_a_black_title_bar_is_told_from_one_with_teams_color(tmp_path):
    from PIL import Image
    window = (128, 202, 1024, 633)
    for color, right in (((0, 0, 0), False), ((235, 235, 235), True), ((31, 31, 31), True)):      # the last one is Teams' dark theme
        picture = Image.new("RGB", (1920, 1080), (30, 32, 40))
        picture.paste(color, (132, 202, 1148, 250))
        picture.save(tmp_path / "p.png")
        assert teams_check.bar_seen_through(tmp_path / "p.png", window) is right, color
