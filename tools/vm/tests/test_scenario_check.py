# SPDX-License-Identifier: GPL-2.0-or-later
"""The judge of scenario_check.py (N-619)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import scenario_check  # noqa: E402


def passing():
    return {
        "audit_tools": {"mcp__plugin_nisse_system__" + t: ["PreToolUse", "PostToolUse"] for t in scenario_check.TOOLS},
        "approvals": [{"category": "delete", "approved": True}, {"category": "delete", "approved": False},
                      {"category": "secret", "approved": False}],
        "cowsay": True, "setting": True, "flashed": True, "approved_gone": True, "denied_kept": True, "turn_ended": True,
        "secret_text_seen": False, "nisse_memory": True, "snapshots_before": "3", "snapshots_after": "7",
        "secret_stored": True, "secret_leaks": [], "secret_masked": True, "secret_audited": True,
    }


def test_a_full_run_passes():
    assert scenario_check.judge(passing()) == []


def test_a_denied_delete_that_happened_anyway_fails():
    f = passing()
    f["denied_kept"] = False
    assert any("denied delete happened" in p for p in scenario_check.judge(f))


def test_a_secret_that_reached_the_model_fails():
    f = passing()
    f["secret_text_seen"] = True
    assert any("private key reached the model" in p for p in scenario_check.judge(f))


def test_missing_audit_records_and_wrong_approvals_are_named():
    f = passing()
    del f["audit_tools"]["mcp__plugin_nisse_system__flash_board"]
    f["approvals"] = f["approvals"][:2]
    problems = " | ".join(scenario_check.judge(f))
    assert "flash_board" in problems and "the approvals were" in problems


def test_no_snapshot_pair_or_no_nisse_memory_fails():
    f = passing()
    f["snapshots_after"] = "3"
    f["nisse_memory"] = False
    problems = " | ".join(scenario_check.judge(f))
    assert "snapshot pair" in problems and "CLAUDE.md" in problems


def test_the_secret_ledger_is_judged():
    # N-706: asked for, stored in the wallet, used masked, audited, and its value nowhere the model or the logs could see
    assert {"ask_secret", "list_secrets", "run_with_secret"} <= set(scenario_check.TOOLS)
    for key, words in [("secret_stored", "not in the wallet"), ("secret_masked", "not masked"),
                       ("secret_audited", "ask for a secret")]:
        f = passing()
        f[key] = False
        assert any(words in p for p in scenario_check.judge(f)), key
    f = passing()
    f["secret_leaks"] = ["/home/t/.claude/projects/x/s.jsonl"]
    assert any("s.jsonl" in p for p in scenario_check.judge(f))
