#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-921e: the managed hooks nisse ships for Grok Build (packaging/rpm/nisse-daemon/grok-requirements.toml, installed as /etc/grok/requirements.toml and
# /etc/grok/managed_config.toml). Static: it parses, puts the audit and the guard in front of every tool call and the audit after it, pins nothing a person's own
# terminal Grok needs; the spec installs it both places. Whether the real Grok applies it is NOT proven (no signed-in Grok): docs/providers.md.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
f=packaging/rpm/nisse-daemon/grok-requirements.toml
python3 - "$f" <<'PY' && ok "the file parses and holds the hooks that matter" || bad "the managed file is wrong"
import sys, tomllib
d = tomllib.load(open(sys.argv[1], "rb"))
def cmds(event):
    return [h["command"] for g in d["hooks"][event] for h in g["hooks"]]
pre, post = cmds("PreToolUse"), cmds("PostToolUse")
assert pre == ["/usr/bin/nisse-audit-hook --provider", "/usr/bin/nisse-guard-hook --daemon-only"], pre
assert post == ["/usr/bin/nisse-audit-hook --provider"], post
guard = [h for g in d["hooks"]["PreToolUse"] for h in g["hooks"] if "guard" in h["command"]][0]
assert guard["timeout"] >= 1200, "the guard waits for a person: it must outlast an approval (Grok's default is 5 seconds)"
assert all(h["type"] == "command" for ev in d["hooks"].values() for g in ev for h in g["hooks"])
for key in ("sandbox", "ui", "permission", "allow_managed_hooks_only", "fail_closed"):
    assert key not in d, f"{key}: a person's own terminal Grok keeps its own settings"
PY
spec=packaging/rpm/nisse-daemon/nisse-daemon.spec
grep -q 'grok-requirements.toml' "$spec" && ok "the spec has the file as a source" || bad "not a source of the spec"
grep -q '%{buildroot}%{_sysconfdir}/grok/requirements.toml' "$spec" && ok "the spec installs /etc/grok/requirements.toml" || bad "requirements.toml not installed"
grep -q '%{buildroot}%{_sysconfdir}/grok/managed_config.toml' "$spec" && ok "the spec installs /etc/grok/managed_config.toml" || bad "managed_config.toml not installed"
grep -q '^%config(noreplace) %{_sysconfdir}/grok/requirements.toml' "$spec" && grep -q '^%config(noreplace) %{_sysconfdir}/grok/managed_config.toml' "$spec" && ok "and lists both" || bad "not in the file list"
[ "$fail" -eq 0 ] && { echo "PASS: grok requirements"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
