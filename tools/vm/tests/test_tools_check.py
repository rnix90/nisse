# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of tools_check.py (Stage 6): every area's checks must be true, and each dnf transaction adds a snapshot pair."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import tools_check  # noqa: E402


def passing():
    facts = {area: {k: True for k in keys} for area, keys in tools_check.EXPECT.items()}
    facts["packages"]["snapshots"] = ["4", "6", "8"]
    return facts


def test_all_true_with_two_snapshot_pairs_passes():
    assert tools_check.judge(passing()) == []


def test_a_false_check_is_named_with_its_area():
    facts = passing()
    facts["kde"]["restored"] = False
    problems = tools_check.judge(facts)
    assert len(problems) == 1 and problems[0].startswith("kde: restored failed")


def test_a_missing_or_crashed_area_is_a_problem():
    facts = passing()
    del facts["windows"]
    facts["dev"] = {"crashed": "TimeoutError()"}
    problems = " | ".join(tools_check.judge(facts))
    assert "windows: not run" in problems and "dev: the check crashed" in problems


def test_a_transaction_without_its_snapshot_pair_fails():
    facts = passing()
    facts["packages"]["snapshots"] = ["4", "6", "6"]
    assert any("snapshot pair" in p for p in tools_check.judge(facts))
