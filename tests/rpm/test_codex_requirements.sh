#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-921c: the managed settings nisse ships for Codex (packaging/rpm/nisse-daemon/codex-requirements.toml, installed as /etc/codex/requirements.toml).
# Static: it parses, turns hooks on, and puts the audit before AND the guard in front of every tool call, the audit after it, with the flags that make
# the hooks right for Codex; the spec installs it. The live proof (the real Codex CLI held by these hooks) is tools/provider-probe/live_codex_guard.sh.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
f=packaging/rpm/nisse-daemon/codex-requirements.toml
python3 - "$f" <<'PY' && ok "the file parses and holds the hooks that matter" || bad "the managed file is wrong"
import sys, tomllib
d = tomllib.load(open(sys.argv[1], "rb"))
assert d["features"]["hooks"] is True, "hooks must be forced on"
def cmds(event):
    return [h["command"] for g in d["hooks"][event] for h in g["hooks"]]
pre, post = cmds("PreToolUse"), cmds("PostToolUse")
assert "/usr/bin/nisse-audit-hook --provider" in pre, pre
assert "/usr/bin/nisse-guard-hook --daemon-only" in pre, pre
assert post == ["/usr/bin/nisse-audit-hook --provider"], post
for ev in ("PreToolUse", "PostToolUse"):
    assert all(g["matcher"] == "*" for g in d["hooks"][ev]), "every tool call, not a pattern"
guard = [h for g in d["hooks"]["PreToolUse"] for h in g["hooks"] if "guard" in h["command"]][0]
assert guard["timeout"] >= 1200, "the guard waits for a person: it must outlast an approval"
assert d["hooks"]["managed_dir"] == "/usr/bin"
assert "allowed_approval_policies" not in d and "allowed_sandbox_modes" not in d, "a person's own terminal Codex keeps its own approvals"
PY
if grep -v '^#' "$f" | grep -q 'allow_managed_hooks_only'; then bad "it turns off the person's own hooks"; else ok "a person's own hooks still work in their terminal"; fi
spec=packaging/rpm/nisse-daemon/nisse-daemon.spec
grep -q 'codex-requirements.toml' "$spec" && ok "the spec has the file as a source" || bad "not a source of the spec"
grep -q '%{buildroot}%{_sysconfdir}/codex/requirements.toml' "$spec" && ok "the spec installs /etc/codex/requirements.toml" || bad "not installed"
grep -q '^%config(noreplace) %{_sysconfdir}/codex/requirements.toml' "$spec" && ok "and lists it" || bad "not in the file list"
grep -q 'nisse-guard-hook\b' "$spec" && grep -q 'nisse-audit-hook\b' "$spec" && ok "the two hooks it calls are in the package" || bad "the hooks are not in the package"
[ "$fail" -eq 0 ] && { echo "PASS: codex requirements"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
