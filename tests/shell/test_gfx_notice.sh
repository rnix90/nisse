#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901d: nisse-gfx-notice, the notice that says why basic graphics is on. Started at every graphical login (an autostart entry), as the
# person; reads /run/nisse-gfx (written by nisse-boot gfx sync) and says it once per start. No real notification service here.
set -u
cd "$(dirname "$0")/../.."
tool="packaging/rpm/nisse-boot/nisse-gfx-notice"
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
[ -f "$tool" ] || { echo "FAIL: $tool does not exist"; exit 1; }

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
mkdir -p "$work/run" "$work/state"
printf '#!/bin/sh\nprintf "%%s|" "$@" >> "%s/notified"; echo >> "%s/notified"\n' "$work" "$work" > "$work/notify"; chmod +x "$work/notify"
run() { NISSE_RUN_DIR="$work/run" NISSE_NOTIFY="$work/notify" NISSE_SLEEP=true XDG_STATE_HOME="$work/state" sh "$tool"; }

# nothing to say: normal graphics, or basic by choice (no reason), or a missing state file
rm -f "$work/notified"
run; [ ! -e "$work/notified" ] && ok "no state file: nothing said" || bad "said something with no state"
printf 'mode=normal\nrunning=normal\nwhy=\n' > "$work/run/nisse-gfx"; run
[ ! -e "$work/notified" ] && ok "normal graphics: nothing said" || bad "said something in normal mode"
printf 'mode=basic\nrunning=basic\nwhy=\n' > "$work/run/nisse-gfx"; run
[ ! -e "$work/notified" ] && ok "basic by choice (no reason): nothing said" || bad "said something for a chosen basic mode"
printf 'mode=basic\nrunning=normal\nwhy=cutshort\n' > "$work/run/nisse-gfx"; run
[ ! -e "$work/notified" ] && ok "a reason but not running basic (a stale file): nothing said" || bad "said something while not running basic"

# GRUB switched by itself: say why, once
printf 'mode=basic\nrunning=basic\nwhy=cutshort\n' > "$work/run/nisse-gfx"
run; rc=$?
[ "$rc" = 0 ] && [ "$(wc -l < "$work/notified")" = 1 ] && ok "cut-short starts: one notice" || bad "notice count: rc=$rc $(cat "$work/notified" 2>&1)"
grep -q 'Basic Graphics Mode' "$work/notified" && grep -q 'cut short' "$work/notified" && grep -q 'Settings' "$work/notified" && ok "the notice says what happened, why and where to undo it (Settings)" || bad "notice text: $(cat "$work/notified")"
LC_ALL=C grep -q '[^ -~|]' "$work/notified" && bad "the notice has non-ASCII" || ok "the notice is ASCII"
run; [ "$(wc -l < "$work/notified")" = 1 ] && ok "the same start is not told twice (the person's own marker)" || bad "told twice: $(cat "$work/notified")"
# a later start with the same reason is a new event: the state file is written again, with a new marker value
printf 'mode=basic\nrunning=basic\nwhy=cutshort\nboot=2\n' > "$work/run/nisse-gfx"; run
[ "$(wc -l < "$work/notified")" = 2 ] && ok "a later start (a new boot id) is told again" || bad "later start not told: $(cat "$work/notified")"
# a failed notification service is retried, and nothing is remembered until it was sent
rm -rf "$work/state" "$work/notified"; mkdir -p "$work/state"
printf '#!/bin/sh\nn=$(cat "%s/n" 2>/dev/null || echo 0); n=$((n+1)); echo $n > "%s/n"; [ $n -ge 3 ] || exit 1; echo sent >> "%s/notified"\n' "$work" "$work" "$work" > "$work/notify"; chmod +x "$work/notify"
run; [ "$(cat "$work/n")" = 3 ] && [ -s "$work/notified" ] && ok "a notification service that is not up yet is tried again until it takes the notice" || bad "retry: n=$(cat "$work/n" 2>&1)"

[ "$failures" = 0 ] && { echo "PASS: gfx notice"; exit 0; } || { echo "$failures failed"; exit 1; }
