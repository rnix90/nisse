# SPDX-License-Identifier: GPL-2.0-or-later
"""A package whose spec is newer than its newest build is found before publishing (tools/release/check_built.py)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/release"))
from check_built import stale  # noqa: E402


class Stale(unittest.TestCase):
    built = {("nisse-screen", "0.1", "17.fc44"), ("nisse-shell", "0.1", "17.fc44"), ("nisse-shell", "0.1", "1.fc44"), ("nisse-release", "44", "11.fc44")}

    def test_a_spec_ahead_of_its_build_is_named(self):
        self.assertEqual(stale({"nisse-screen": ("0.1", "18")}, self.built), ["nisse-screen 0.1-18 is not built"])

    def test_the_newest_build_counts_and_1_is_not_17(self):
        self.assertEqual(stale({"nisse-shell": ("0.1", "17"), "nisse-release": (None, "11")}, self.built), [])
        self.assertEqual(len(stale({"nisse-release": (None, "1")}, self.built)), 1)


if __name__ == "__main__":
    unittest.main()
