#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-704: tests nisse-auto-update (check, tick) against a fake dnf, loginctl and nisse-apply-updates. Per N-703 security
# updates apply by themselves when every graphical session has been idle (the panel's idle-since file) or there is none,
# and nothing is pending; the rest are only counted, for the panel's offer. No root, no network.
set -u
cd "$(dirname "$0")/../.."
tool="$PWD/packaging/rpm/nisse-update/nisse-auto-update"
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

fresh() {
    work="$(mktemp -d)"
    mkdir -p "$work/state" "$work/run"
    export NISSE_STATE_DIR="$work/state"
    export NISSE_DNF="$work/dnf"
    export NISSE_LOGINCTL="$work/loginctl"
    export NISSE_APPLY="$work/apply"
    export NISSE_RUNTIME_ROOT="$work/run"
    export NISSE_NOW=1700000000
    export STUB_DIR="$work"
    : > "$work/calls"
    : > "$work/sessions"
    unset DNF_SECURITY DNF_ALL DNF_FAIL APPLY_FAIL
    # dnf: the Transaction Summary of a dry run, as dnf5 prints it (spike 2026-12-09), or "Nothing to do."
    cat > "$work/dnf" <<'STUB'
#!/bin/sh
printf 'dnf %s\n' "$*" >> "$STUB_DIR/calls"
[ -n "${DNF_FAIL:-}" ] && { echo "Failed to download metadata" >&2; exit 1; }
case " $* " in *" --security "*) n="${DNF_SECURITY:-0}" ;; *) n="${DNF_ALL:-0}" ;; esac
if [ "$n" = 0 ]; then echo "Nothing to do."; exit 0; fi
printf 'Transaction Summary:\n Installing:         2 packages\n Upgrading:        %s packages\n Replacing:        %s packages\n' "$n" "$n"
echo "Operation aborted by the user."
exit 1
STUB
    # loginctl: list-sessions and show-session from $work/sessions lines "ID TYPE UID"
    cat > "$work/loginctl" <<'STUB'
#!/bin/sh
case "$1" in
    list-sessions) awk '{print $1, $3, "user", "seat0", "-"}' "$STUB_DIR/sessions" ;;
    show-session)
        line=$(awk -v id="$2" '$1 == id' "$STUB_DIR/sessions")
        set -- $line
        printf 'Type=%s\nUser=%s\nClass=%s\n' "$2" "$3" "${4:-user}" ;;
esac
STUB
    cat > "$work/apply" <<'STUB'
#!/bin/sh
printf 'apply %s\n' "$*" >> "$STUB_DIR/calls"
# as the real one: --dnf-arg takes its value as the next word (found on a real machine: "unknown option: --dnf-arg=--security")
for a in "$@"; do case "$a" in --dnf-arg=*) echo "nisse-apply-updates: unknown option: $a" >&2; exit 2 ;; esac; done
[ -n "${APPLY_FAIL:-}" ] && exit 1
exit 0
STUB
    chmod +x "$work/dnf" "$work/loginctl" "$work/apply"
}

available() { printf 'security=%s\nother=%s\nchecked-at=1699990000\n' "$1" "$2" > "$work/state/available"; }
state() { printf 'state=%s\n' "$1" > "$work/state/state"; }
session() { echo "$1 $2 $3 ${4:-user}" >> "$work/sessions"; }
idle_since() { mkdir -p "$work/run/$1/nisse"; echo "$2" > "$work/run/$1/nisse/idle-since"; }
applied() { grep -q '^apply run --dnf-arg --security$' "$work/calls"; }

# ---- check
fresh
DNF_SECURITY=3 DNF_ALL=10 "$tool" check >/dev/null 2>&1
if grep -qx 'security=3' "$work/state/available" && grep -qx 'other=7' "$work/state/available" \
    && grep -qx 'checked-at=1700000000' "$work/state/available"; then
    ok "check counts the security updates and the rest"
else bad "check wrote: $(cat "$work/state/available" 2>&1)"; fi
grep -q -- '--refresh' "$work/calls" && grep -q -- '--assumeno' "$work/calls" && ok "check refreshes and only dry-runs" \
    || bad "check ran: $(cat "$work/calls")"

fresh
"$tool" check >/dev/null 2>&1
grep -qx 'security=0' "$work/state/available" && grep -qx 'other=0' "$work/state/available" \
    && ok "nothing waiting counts as none" || bad "nothing waiting wrote: $(cat "$work/state/available" 2>&1)"

fresh
available 5 5
if DNF_FAIL=1 "$tool" check >/dev/null 2>&1; then bad "a failed check said ok"; else ok "a failed check fails"; fi
grep -qx 'security=5' "$work/state/available" && ok "a failed check keeps the last count" || bad "a failed check lost the count"

# ---- tick
fresh
"$tool" tick >/dev/null 2>&1
applied && bad "applied with nothing counted yet" || ok "nothing counted yet: nothing applied"

fresh; available 0 4; state idle
"$tool" tick >/dev/null 2>&1
applied && bad "applied with no security updates" || ok "no security updates: nothing applied (the rest waits for the person)"

fresh; available 2 4; state idle
"$tool" tick >/dev/null 2>&1
applied && ok "nobody logged in: security updates applied" || bad "nobody logged in, not applied: $(cat "$work/calls")"

fresh; available 2 4
"$tool" tick >/dev/null 2>&1
applied && ok "no state file yet counts as idle" || bad "no state file: not applied"

fresh; available 2 4; state idle; session 3 wayland 1000; idle_since 1000 $((NISSE_NOW - 1000))
"$tool" tick >/dev/null 2>&1
applied && ok "a session idle for over 15 minutes: applied" || bad "idle session, not applied"

fresh; available 2 4; state idle; session 3 wayland 1000; idle_since 1000 $((NISSE_NOW - 100))
"$tool" tick >/dev/null 2>&1
applied && bad "applied while the person was only briefly away" || ok "idle under 15 minutes: not applied"

fresh; available 2 4; state idle; session 3 wayland 1000
"$tool" tick >/dev/null 2>&1
applied && bad "applied for a session that never said it was idle" || ok "a session without the idle file counts as busy"

fresh; available 2 4; state idle; session 3 wayland 1000; idle_since 1000 $((NISSE_NOW - 2000)); session 5 x11 1001
"$tool" tick >/dev/null 2>&1
applied && bad "applied while one of two sessions was busy" || ok "every graphical session must be idle"

# the login screen is a Wayland session too (SDDM's greeter, found on a real machine): only a person's own sessions count
fresh; available 2 4; state idle; session 1 wayland 977 greeter
"$tool" tick >/dev/null 2>&1
applied && ok "the login screen alone does not hold the update" || bad "the greeter session blocked the update"

fresh; available 2 4; state idle; session 2 tty 1000
"$tool" tick >/dev/null 2>&1
applied && ok "a text login is not a desktop in use" || bad "a tty session blocked the update"

for s in running pending-verify; do
    fresh; available 2 4; state "$s"
    "$tool" tick >/dev/null 2>&1
    applied && bad "applied while the update state was $s" || ok "state $s: nothing applied"
done

fresh; available 2 4; state idle
if APPLY_FAIL=1 "$tool" tick >/dev/null 2>&1; then bad "a failed apply said ok"; else ok "a failed apply fails the tick"; fi

# one try for each count: a failed apply (no network, say) is not tried every 15 minutes, only after the next daily check
fresh; available 2 4; state idle
APPLY_FAIL=1 "$tool" tick >/dev/null 2>&1
state failed
: > "$work/calls"
"$tool" tick >/dev/null 2>&1
applied && bad "tried again before the next count" || ok "one try for each count"
DNF_SECURITY=2 DNF_ALL=6 NISSE_NOW=$((NISSE_NOW + 86400)) "$tool" check >/dev/null 2>&1
NISSE_NOW=$((NISSE_NOW + 86400)) "$tool" tick >/dev/null 2>&1
applied && ok "tried again after the next count" || bad "not tried after the next count: $(cat "$work/calls")"

fresh
if "$tool" nonsense >/dev/null 2>&1; then bad "a bad command said ok"; else ok "a bad command is refused"; fi

[ "$failures" -eq 0 ] && echo "PASS: nisse-auto-update" || { echo "$failures failure(s)"; exit 1; }
