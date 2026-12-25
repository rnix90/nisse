# SPDX-License-Identifier: GPL-2.0-or-later
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import new_person_check  # noqa: E402

GOOD = {"user": "ana", "setup_done": True, "after_setup": "greeter", "name": "ana", "mode": "ai-native", "package": "org.nisse.shell", "starts": 1, "crashes": ""}


def test_the_desktop_that_was_picked_started_once_passes():
    assert new_person_check.judge(GOOD) == []
    assert new_person_check.judge({**GOOD, "mode": "traditional", "package": ""}) == []


def test_the_first_login_of_2026_12_25_is_refused_both_ways():
    never_enabled = new_person_check.judge({**GOOD, "package": ""})
    assert len(never_enabled) == 1 and "ai-native was picked" in never_enabled[0]
    crashed = new_person_check.judge({**GOOD, "starts": 2, "crashes": "1.4M /usr/bin/plasmashell"})
    assert len(crashed) == 2 and "2 times" in crashed[0] and "plasmashell" in crashed[1]


def test_a_setup_that_stops_or_a_login_that_fails_says_so():
    assert new_person_check.judge({**GOOD, "setup_done": False}) == ["the setup did not reach its end"]
    assert "not logged in" in new_person_check.judge({**GOOD, "name": "plasmalogin"})[0]
    assert "no answer" in new_person_check.judge({**GOOD, "mode": ""})[0]
