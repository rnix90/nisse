#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-905: "Update nisse" in the menu (nisse-update-now): looks, installs through safe-apply, says how it ended and offers the restart. Stand-in programs; runs anywhere with bash.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
stub() { printf '#!/bin/sh\n%s\n' "$2" > "$w/$1"; chmod +x "$w/$1"; }
stub dnf 'echo "$*" >> "$W/dnf-calls"; exit "$(cat "$W/dnf-rc")"'
stub pkexec 'echo "$*" >> "$W/pkexec-calls"; [ -e "$W/state-after" ] && cp "$W/state-after" "$W/state"; exit "$(cat "$W/pkexec-rc")"'
stub notify 'echo "$*" >> "$W/notes"; case "$*" in *--print-id*) echo 7 ;; *--action*) cat "$W/answer" 2>/dev/null ;; esac'
stub busctl 'echo "$*" >> "$W/busctl-calls"'
export W="$w"
run() { # DNF-RC PKEXEC-RC STATE-AFTER ANSWER
    rm -f "$w"/{notes,dnf-calls,pkexec-calls,busctl-calls,state-after}; echo "$1" > "$w/dnf-rc"; echo "$2" > "$w/pkexec-rc"; [ -n "$3" ] && printf '%b\n' "$3" > "$w/state-after"; echo "$4" > "$w/answer"
    NISSE_STATE_DIR="$w" NISSE_DNF="$w/dnf" NISSE_PKEXEC="$w/pkexec" NISSE_NOTIFY="$w/notify" NISSE_BUSCTL="$w/busctl" bash packaging/rpm/nisse-update/nisse-update-now
}
said() { grep -q -- "$1" "$w/notes" 2>/dev/null; }

echo "state=idle" > "$w/state"; run 0 0 "" ""
said "No Updates to Install" && [ ! -e "$w/pkexec-calls" ] && ok "nothing waits: it says so and asks for no password" || bad "nothing waiting: $(cat "$w/notes")"
grep -q -- '--refresh' "$w/dnf-calls" && ok "it looks at the channel now, not at yesterday's list" || bad "a stale look: $(cat "$w/dnf-calls")"
echo "state=idle" > "$w/state"; run 1 0 "" ""
said "Couldn't Look for Updates" && [ ! -e "$w/pkexec-calls" ] && ok "no network is not up to date" || bad "a failed look: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 100 0 "state=pending-verify" later
[ "$(cat "$w/pkexec-calls")" = "/usr/bin/nisse-apply-updates run" ] && ok "it runs the one command polkit lets through" || bad "command: $(cat "$w/pkexec-calls")"
said "Updates Installed" && [ ! -e "$w/busctl-calls" ] && ok "installed: Later restarts nothing" || bad "installed: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 100 0 "state=pending-verify" restart
grep -q 'org.kde.Shutdown.*logoutAndReboot' "$w/busctl-calls" && ok "Restart Now goes through Plasma, so open work is asked about" || bad "restart: $(cat "$w/busctl-calls" 2>&1)"
echo "state=pending-verify" > "$w/state"; run 100 0 "" restart
said "Restart to Finish" && [ ! -e "$w/pkexec-calls" ] && [ ! -e "$w/dnf-calls" ] && ok "an update that waits for its restart: that first" || bad "pending: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 100 126 "" ""
said "Not Installed" && bad "a closed password box is not a failure" || ok "a closed password box says nothing"
echo "state=idle" > "$w/state"; run 100 127 "" ""
said "Updates Not Installed" && said "administrator" && ok "not being allowed is said" || bad "refused: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 0 0 "" ""
grep "No Updates to Install" "$w/notes" | grep -q -- '--urgency=critical' && ok "how it ended is shown in AI Native too, which holds ordinary notices back" || bad "the end could go unseen: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 100 1 "state=failed\nmessage=not enough free space" ""
said "Updates Not Installed" && said "not enough free space" && ok "a failure is said with its reason" || bad "failure: $(cat "$w/notes")"
echo "state=idle" > "$w/state"; run 100 0 "state=idle\nlast=nothing-to-do" ""
said "No Updates to Install" && ok "only updates that nisse holds back: up to date" || bad "held back: $(cat "$w/notes")"
[ "$failures" = 0 ] && { echo "PASS: nisse-update-now"; exit 0; } || { echo "FAIL: nisse-update-now ($failures)"; exit 1; }
