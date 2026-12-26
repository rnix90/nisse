# SPDX-License-Identifier: GPL-2.0-or-later
"""The judgment of first_login_check.py, on what Bert's mini PC did (2026-12-26) and on what it should do."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from first_login_check import judge  # noqa: E402

GOOD = {"network": "warp", "too_narrow": True, "running": [], "offer_over_setup": False, "asked_team": True,
        "notices": 'string "AI Native Can\'t Start on This Screen"\nstring "You picked it in setup. To do it later, ..."'}


class Judge(unittest.TestCase):
    def test_a_quiet_first_login_passes(self):
        self.assertEqual(judge(GOOD), [])

    def test_the_mini_pc_as_it_was(self):
        said = " ".join(judge({"network": "warp", "too_narrow": True, "running": ["konsole", "pkexec", "warp-taskbar"], "notices": ""}))
        for part in ("konsole", "pkexec", "warp-taskbar", "AI Native", "sign-in"):
            self.assertIn(part, said)

    def test_a_notice_over_the_setup_window_fails(self):
        self.assertEqual(len(judge({**GOOD, "offer_over_setup": True})), 1)

    def test_nothing_picked_and_a_wide_screen_need_no_notice(self):
        self.assertEqual(judge({"network": "none", "too_narrow": False, "running": [], "notices": ""}), [])


if __name__ == "__main__":
    unittest.main()
