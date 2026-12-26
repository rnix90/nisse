# SPDX-License-Identifier: GPL-2.0-or-later
"""The parts of schedule_check.py that need no computer: the calendar it draws and how it reads the daemon's answer. Run: python tools/vm/tests/test_schedule_check.py"""
import datetime
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1]))
import schedule_check as sc  # noqa: E402

NEW_YORK = datetime.timezone(datetime.timedelta(hours=-5))


class Week(unittest.TestCase):
    shown, wanted = sc.week(datetime.date(2026, 12, 27))

    def test_the_calendar_has_the_days_ahead_and_what_is_to_be_left_out(self):
        text = sc.as_text(self.shown)
        self.assertTrue(text.startswith("Mon 28\n10:00 AM - 11:00 AM\nBudget review\nConference Room 4\n"), text)
        self.assertIn("Fri 1\n", text)
        for left_out in ("Dana Reed - PTO", "Lunch", "Sam birthday"):
            self.assertIn(left_out, text)
            self.assertIn(left_out.encode(), sc.as_page(self.shown))
            self.assertNotIn(left_out, str(self.wanted))
        text.encode("ascii")

    def test_what_the_daemon_lists_is_read_in_the_same_form(self):
        timed = {"title": "Budget review", "all_day": False, "start_ms": 1798470000000, "end_ms": 1798473600000, "first_day": "", "recurring": False}
        days = {"title": "Offsite in Boston", "all_day": True, "start_ms": 0, "end_ms": 0, "first_day": "2026-12-30", "recurring": False}
        seen = sc.as_seen([timed, days], NEW_YORK)
        self.assertEqual(len(seen), 2)
        self.assertLessEqual(seen, self.wanted)


if __name__ == "__main__":
    unittest.main()
