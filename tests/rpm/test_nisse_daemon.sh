#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-daemon RPM. Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-daemon
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-daemon-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || fail "nisse-daemon RPM not found (run tools/rpm/build-rpm.sh nisse-daemon)"
member() { local t; t="$(mktemp)"; rpm2cpio "$rpmf" | cpio -i --to-stdout --quiet "./$1" > "$t"; cat "$t"; rm -f "$t"; }   # through a file: "member | grep -q" would cut cpio off (SIGPIPE)

files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-daemon /usr/bin/nisse-audit-hook /usr/lib/systemd/user/nisse-daemon.service \
         /usr/share/dbus-1/services/org.nisse.Daemon1.service /usr/share/nisse/claude-settings.json; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "RPM lacks $f"
done

rpm -qp --requires "$rpmf" | grep -q 'nisse-release-common' || fail "nisse-daemon must require nisse-release-common (owner of /usr/share/nisse)"
# N-306: the daemon takes a snapshot pair around each AI turn through sudo and the nisse-snapshots helper (a soft dependency:
# without them a turn still runs and the audit log says why there is no snapshot)
recs="$(rpm -qp --recommends "$rpmf")"
for r in nisse-snapshots sudo nisse-sudo; do grep -qx "$r" <<< "$recs" || fail "nisse-daemon must recommend $r"; done
# N-311: the undo list and the undo itself run nisse-rollback (package nisse-update) through sudo
grep -qx 'nisse-update' <<< "$recs" || fail "nisse-daemon must recommend nisse-update (the undo list and the undo run nisse-rollback)"
member usr/share/nisse/claude-settings.json | grep -q '/usr/bin/nisse-audit-hook' || fail "settings must register nisse-audit-hook"
settings="$(member usr/share/nisse/claude-settings.json)"
for event in PreToolUse PostToolUse; do
    grep -q "\"$event\"" <<< "$settings" || fail "settings must hook $event (a command that wedges the machine never reaches PostToolUse)"
done
python3 -c 'import json,sys; d=json.loads(sys.stdin.read()); assert all(d["hooks"][e][0]["hooks"][0]["command"]=="/usr/bin/nisse-audit-hook" for e in ("PreToolUse","PostToolUse"))' <<< "$settings" || fail "both hooks must run /usr/bin/nisse-audit-hook"
# N-204: the guardrail hold is in the daemon's own settings, before any call runs, with a timeout longer than the longest
# approval wait (a hook that times out lets the call run), and only on PreToolUse.
printf '%s\n' "$files" | grep -qxF /usr/bin/nisse-guard-hook || fail "RPM lacks /usr/bin/nisse-guard-hook"
python3 - "$settings" <<'PY' || fail "daemon settings must hold the guard hook on PreToolUse only, with a timeout of at least 1200"
import json, sys
d = json.loads(sys.argv[1])
pre = [h for g in d["hooks"]["PreToolUse"] for h in g["hooks"]]
guards = [h for h in pre if h["command"] == "/usr/bin/nisse-guard-hook"]
assert len(guards) == 1 and guards[0]["timeout"] >= 1200, guards
assert all(h["command"] != "/usr/bin/nisse-guard-hook" for g in d["hooks"]["PostToolUse"] for h in g["hooks"])
PY
# N-226: audit every claude run on the machine (terminal sessions too), but never limit one.
printf '%s\n' "$files" | grep -qxF "/etc/claude-code/managed-settings.json" || fail "RPM lacks /etc/claude-code/managed-settings.json"
managed="$(member etc/claude-code/managed-settings.json)"
python3 - "$managed" <<'PY' || fail "managed settings must hold only the --managed audit hooks and the turn snapshot hook (N-306b)"
import json, sys
d = json.loads(sys.argv[1])
# only things that add: the hooks and the screen tools' plugin (N-621). No allowManagedHooksOnly, no permissions.
assert set(d) == {"hooks", "extraKnownMarketplaces", "enabledPlugins"}, sorted(d)
assert d["enabledPlugins"] == {"nisse@nisse": True}, d["enabledPlugins"]
assert d["extraKnownMarketplaces"] == {"nisse": {"source": {"source": "directory", "path": "/usr/share/nisse/claude-plugins"}}}
assert set(d["hooks"]) == {"PreToolUse", "PostToolUse", "UserPromptSubmit", "Stop"}, sorted(d["hooks"])
def cmds(event):
    return [h["command"] for g in d["hooks"][event] for h in g["hooks"]]
audit, turn = "/usr/bin/nisse-audit-hook --managed", "/usr/bin/nisse-turn-hook"
assert cmds("PreToolUse") == [audit, turn], cmds("PreToolUse")      # the audit record first, then the turn's note of a mutating tool
assert cmds("PostToolUse") == [audit], cmds("PostToolUse")
assert cmds("UserPromptSubmit") == [turn] and cmds("Stop") == [turn], (cmds("UserPromptSubmit"), cmds("Stop"))
# a hook that times out is only an error, but a short timeout could skip a slow snapshot: 90 s covers the helper's 60 s limit
for event in ("UserPromptSubmit", "Stop"):
    assert all(h.get("timeout", 600) >= 90 for g in d["hooks"][event] for h in g["hooks"]), event
PY
printf '%s\n' "$files" | grep -qxF /usr/bin/nisse-turn-hook || fail "RPM lacks /usr/bin/nisse-turn-hook"
# N-223: the guardrail never goes into the machine-wide file, so a terminal session is never held or blocked.
! grep -q 'guard' <<< "$managed" || fail "managed settings must not hold the guardrail hook (terminal sessions are never limited)"
grep -q 'allowManagedHooksOnly' <<< "$managed" && fail "managed settings must not set allowManagedHooksOnly (it would switch off the daemon's own hook)"
rpm -qp -c "$rpmf" | grep -qxF /etc/claude-code/managed-settings.json || fail "managed settings must be a config file (edits survive upgrades)"
# The daemon's own settings keep the plain hook: a daemon session is recorded by it, and the managed hook skips daemon sessions.
! grep -q -- '--managed' <<< "$settings" || fail "the daemon's own settings must not use --managed"
# N-621: the plugin the managed settings name is really there, and starts the screen package's program.
plugins=usr/share/nisse/claude-plugins
for f in .claude-plugin/marketplace.json screen/.claude-plugin/plugin.json screen/.mcp.json; do
    printf '%s
' "$files" | grep -qxF "/$plugins/$f" || fail "RPM lacks /$plugins/$f"
    member "$plugins/$f" | python3 -c 'import json,sys; json.load(sys.stdin)' || fail "$f is not JSON"
done
member "$plugins/screen/.mcp.json" | python3 -c 'import json,sys; assert json.load(sys.stdin)["mcpServers"]["screen"]["command"]=="/usr/bin/nisse-screen-mcp"'     || fail "the plugin must start /usr/bin/nisse-screen-mcp"
# Stage 6 (N-601 to N-603): nisse's own tools are the plugin's "system" server, so the model sees mcp__plugin_nisse_system__*,
# the prefix nisse-guard-hook reads each tool's own guardrail class for
member "$plugins/screen/.mcp.json" | python3 -c 'import json,sys; assert json.load(sys.stdin)["mcpServers"]["system"]["command"]=="/usr/bin/nisse-tools-mcp"' \
    || fail "the plugin must start /usr/bin/nisse-tools-mcp as its system server"
printf '%s\n' "$files" | grep -qxF /usr/bin/nisse-tools-mcp || fail "RPM lacks /usr/bin/nisse-tools-mcp"
printf '%s\n' "$files" | grep -qxF /usr/bin/nisse-jobs || fail "RPM lacks /usr/bin/nisse-jobs (N-701)"
printf '%s\n' "$files" | grep -qxF /usr/bin/nisse-secrets || fail "RPM lacks /usr/bin/nisse-secrets (N-706)"
printf '%s\n' "$files" | grep -qxF /usr/share/nisse/setup-preamble.md || fail "RPM lacks the setup preamble RunSetup reads (N-707, N-708)"
# N-517b: export and import: the tool, the first-login wallet import (as the person, the passwords unsealed by systemd),
# the narrow polkit rule, the login autostart and the first-boot package baseline
for f in /usr/bin/nisse-machine /usr/lib/systemd/system/nisse-import@.service /usr/lib/systemd/system/nisse-baseline.service \
         /usr/share/polkit-1/rules.d/50-nisse-import.rules /etc/xdg/autostart/nisse-import-first-login.desktop \
         /usr/lib/systemd/system-preset/87-nisse-transfer.preset; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "RPM lacks $f (N-517b)"
done
# N-812a: the password box before the person-only methods: the action (password kept for the asking process) and the rule that
# lets the live session through without a box
for f in /usr/share/polkit-1/actions/org.nisse.confirm.policy /usr/share/polkit-1/rules.d/12-nisse-confirm.rules; do
    printf '%s
' "$files" | grep -qxF "$f" || fail "RPM lacks $f (N-812a)"
done
member usr/share/polkit-1/actions/org.nisse.confirm.policy | grep -qF '<allow_active>auth_self_keep</allow_active>'     || fail "org.nisse.confirm must ask the person's own password and keep it (N-812a)"
member usr/share/polkit-1/actions/org.nisse.confirm.policy | grep -qF '<allow_any>no</allow_any>' || fail "org.nisse.confirm must refuse any other caller (N-812a)"
crule="$(member usr/share/polkit-1/rules.d/12-nisse-confirm.rules)"
grep -qF 'rd.live.image' <<< "$crule" || fail "the confirm rule must name the live session (N-812a)"
grep -qF 'subject.active' <<< "$crule" || fail "the confirm rule must answer only for the active session (N-812a)"
# the sealed passwords' folder: entered but not listed, so the person's first-login autostart finds their own file
rpm -qplv "$rpmf" 2>/dev/null | grep -E ' /var/lib/nisse/import$' | grep -q '^drwx--x--x' \
    || fail "/var/lib/nisse/import must be 0711 (N-517b)"
# the polkit rule allows the person's own import instance only, never the setup account's; the unit runs finish for that name
rule="$(member usr/share/polkit-1/rules.d/50-nisse-import.rules)"
grep -qF '"nisse-import@" + subject.user + ".service"' <<< "$rule" || fail "the import rule must name the person's own instance (N-517b)"
grep -qF 'subject.user != "nisse-setup"' <<< "$rule" || fail "the import rule must refuse the setup account (N-517b)"
grep -qF '"nisse-import-apps@" + subject.user + ".service"' <<< "$rule" || fail "the import rule must name the person's own apps retry (N-517c)"
member usr/lib/systemd/system/nisse-import-apps@.service | grep -qxF 'ExecStart=/usr/bin/nisse-machine retry-apps --user %i'     || fail "nisse-import-apps@.service must run nisse-machine retry-apps for its instance (N-517c)"
member usr/lib/systemd/system/nisse-import@.service | grep -qxF 'ExecStart=/usr/bin/nisse-machine finish --user %i' \
    || fail "nisse-import@.service must run nisse-machine finish for its instance (N-517b)"
tmcp="$(mktemp -d)"; rpm2cpio "$rpmf" | (cd "$tmcp" && cpio -idm --quiet ./usr/bin/nisse-tools-mcp 2>/dev/null)
said="$(printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | timeout 10 "$tmcp/usr/bin/nisse-tools-mcp")"
rm -rf "$tmcp"
for t in search_packages install_packages remove_packages update_packages; do
    grep -q "\"$t\"" <<< "$said" || fail "nisse-tools-mcp does not list $t: $said"
done
echo "ok   the tools server answers a real MCP handshake and lists the package tools"
# N-615 (Bert, N-614: the shell stays): every Claude session on the machine is told to use nisse's tools where one exists, and
# not to go around a refused approval through the shell; Claude Code reads this managed memory file for all users
printf '%s\n' "$files" | grep -qxF /etc/claude-code/CLAUDE.md || fail "RPM lacks /etc/claude-code/CLAUDE.md"
mem="$(member etc/claude-code/CLAUDE.md)"
grep -qF "mcp__plugin_nisse_system__" <<< "$mem" || fail "CLAUDE.md does not point at nisse's tools"
grep -qi "refused" <<< "$mem" && grep -qi "shell" <<< "$mem" || fail "CLAUDE.md does not say a refused approval is not to be gone around through the shell"
if LC_ALL=C grep -qP '[^\x00-\x7F]' <<< "$mem"; then fail "CLAUDE.md is not plain ASCII"; fi
echo "ok   the machine-wide CLAUDE.md points every session at nisse's tools"
grep -qx 'nisse-screen' <<< "$recs" || fail "nisse-daemon must recommend nisse-screen (the program its plugin starts)"
# N-940d: the port for Sync is open in the private networks' zone alone, and it is the port the daemon opens
zone="$(member usr/lib/firewalld/zones/nisse-private.xml)"
for i in tailscale0 CloudflareWARP; do
    grep -qF "<interface name=\"$i\"/>" <<< "$zone" || fail "the private zone lacks the interface $i"
    grep -qF "\"$i\"" services/crates/nisse-daemon/src/syncport.rs || fail "the daemon does not listen on $i"
done
grep -qF '<service name="nisse-sync"/>' <<< "$zone" || fail "the private zone does not open the port for Sync"
if grep -qF '<service name="ssh"/>' <<< "$zone"; then fail "the private zone opens SSH, which has its own switch"; fi
port="$(sed -n 's/^pub const PORT: u16 = \([0-9]*\);$/\1/p' services/crates/nisse-daemon/src/syncport.rs)"
member usr/lib/firewalld/services/nisse-sync.xml | grep -qF "port=\"$port\"" || fail "the firewall service is not for the daemon's port ($port)"
echo "ok   the port for Sync is open on Tailscale and Cloudflare WARP only"
# N-220: the contract schema ships with the daemon, as valid JSON that describes the types
printf '%s\n' "$files" | grep -qxF /usr/share/nisse/daemon-protocol.schema.json || fail "RPM lacks the daemon protocol schema"
member usr/share/nisse/daemon-protocol.schema.json | python3 -c 'import json,sys; d=json.load(sys.stdin)["definitions"]; assert {"Session","Approval","AuditRecord","Event","EventsPage"} <= set(d)' || fail "the shipped schema does not describe the protocol types"
member usr/share/dbus-1/services/org.nisse.Daemon1.service | grep -qx 'SystemdService=nisse-daemon.service' || fail "D-Bus service must activate the user unit"
member usr/lib/systemd/user/nisse-daemon.service | grep -qx 'BusName=org.nisse.Daemon1' || fail "unit must claim org.nisse.Daemon1"
[ "$(rpm -qp --qf '%{LICENSE}' "$rpmf")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"

out="$(rpmlint -r tests/rpm/nisse-daemon.rpmlintrc "$rpmf" 2>&1 || true)"
echo "$out" | tail -3
errors="$(echo "$out" | grep -oE '[0-9]+ errors' | tail -1 | cut -d' ' -f1)"
[ "${errors:-0}" = "0" ] || fail "rpmlint reported $errors errors"
echo "PASS: nisse-daemon"
