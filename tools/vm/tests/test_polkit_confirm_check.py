# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of polkit_confirm_check.py (N-812a)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import polkit_confirm_check  # noqa: E402

REFUSED = {"error": True, "text": ["invalid: A confirmation box is waiting for the person, so nothing was done."]}


def passing():
    return {"marker_gone": "gone", "screen_tools": [REFUSED, REFUSED, REFUSED],
            "twice": [{"ok": True, "seconds": 30.1}, {"ok": True, "seconds": 0.0}],
            "escaped": [{"ok": False, "error": "AccessDenied: The confirmation was cancelled, so nothing was done.", "seconds": 9.0}],
            "unanswered": [{"ok": False, "error": "AccessDenied: The password box was not answered in time.", "seconds": 90.0}]}


def test_a_full_run_passes():
    assert polkit_confirm_check.judge(passing()) == []


def test_each_part_is_named_when_it_fails():
    cases = [
        ("marker_gone", "present", "marker"),
        ("screen_tools", [REFUSED, {"error": False, "text": ["Done."]}, REFUSED], "screen tools"),
        ("twice", [{"ok": False, "error": "x", "seconds": 30.0}, {"ok": True, "seconds": 0.0}], "typed password"),
        ("twice", [{"ok": True, "seconds": 30.0}, {"ok": True, "seconds": 25.0}], "asked again"),
        ("twice", [{"ok": True, "seconds": 0.1}, {"ok": True, "seconds": 0.0}], "wait for the box"),
        ("escaped", [{"ok": False, "error": "not confirmed", "seconds": 0.0}], "Escape"),
        ("unanswered", [{"ok": True, "seconds": 1.0}], "nobody answered"),
    ]
    for key, value, words in cases:
        f = passing()
        f[key] = value
        problems = polkit_confirm_check.judge(f)
        assert len(problems) == 1 and words in problems[0], (key, problems)


def test_the_password_is_typed_on_the_machines_own_keyboard():
    # the screen service refuses every act while the box is up (N-812d), so the person's keys come from QEMU's keyboard
    assert polkit_confirm_check.key_names("aZ9") == ["a", "shift-z", "9", "ret"]
    # QEMU sends key positions; under US Dvorak (screen_check's desktop layout) the key that makes a letter is another one
    # (seen 2026-12-10: choices_check's password arrived wrong and the box said Authentication failure)
    assert polkit_confirm_check.key_names("aZs9eo", dvorak=True) == ["a", "shift-slash", "semicolon", "9", "d", "s", "ret"]
    dvorak = polkit_confirm_check.key_names("abcdefghijklmnopqrstuvwxyz", dvorak=True)[:-1]
    assert len(set(dvorak)) == 26
    for bad in ("a b", "x-y", chr(233)):
        try:
            polkit_confirm_check.key_names(bad)
        except ValueError:
            continue
        raise AssertionError(bad)
