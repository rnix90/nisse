# SPDX-License-Identifier: GPL-2.0-or-later
"""The judgment of ota_check.py."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ota_check import judge  # noqa: E402

GOOD = {"user": "tester", "name": "tester", "joined": True, "after_update": "state=running\nstate=pending-verify\n", "after_start": "state=idle\nlast=verified\n", "behind": "", "failed_units": ""}


class Judge(unittest.TestCase):
    def test_a_good_run_passes(self):
        self.assertEqual(judge(GOOD), [])

    def test_a_failed_update_says_why_and_nothing_else(self):
        self.assertEqual(judge({**GOOD, "after_update": "state=failed\nmessage=dnf failed\n"}), ["the update did not end well: dnf failed"])

    def test_not_joined_undone_and_behind_are_faults(self):
        self.assertIn("did not join", judge({"joined": False, "join_said": "the key is not nisse's"})[0])
        self.assertIn("not verified", judge({**GOOD, "after_start": "state=idle\nlast=rolled-back\n"})[0])
        self.assertIn("still behind", judge({**GOOD, "behind": "nisse-shell 0.1-18"})[0])


if __name__ == "__main__":
    unittest.main()
