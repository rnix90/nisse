# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of controls_check.py (N-612)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import controls_check  # noqa: E402


def passing():
    return {"listed": True, "a11y_on": True, "stopped_refused": True, "stopped_open": True, "unknown_refused": True,
            "pressed": True, "recorded": True, "focus_text": "text\nrc=0", "password_refused": True,
            "focus_password": "password text\nrc=0", "password_let_in": True}


def test_a_full_run_passes():
    assert controls_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    for key, words in [("listed", "list"), ("a11y_on", "accessibility"), ("stopped_refused", "kill switch"),
                       ("stopped_open", "kill switch"), ("unknown_refused", "not there"), ("pressed", "Yes by name"),
                       ("recorded", "journal"), ("focus_text", "text box"), ("password_refused", "refused"),
                       ("focus_password", "password box"), ("password_let_in", "password box had the focus")]:
        f = passing()
        f[key] = False
        problems = controls_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)


def test_the_clients_answer_is_found_after_other_output():
    assert controls_check.answer('noise\nMCP [{"error": false, "text": ["x"]}]\n') == [{"error": False, "text": ["x"]}]
    assert controls_check.answer("Traceback ...") is None
