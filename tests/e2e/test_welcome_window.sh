#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-515c: the Claude Code setup window (welcome/). Run in the Fedora build VM from the repo copy (tools/build/vm.sh sync first):
#   1. the three unit test programs (the logic against stand-ins for nisse-fetch-claude and claude, the login policy, the window's content
#      for every state);
#   2. the real nisse-welcome program started the way the login autostart starts it (--claude --auto), offscreen, with stand-in commands:
#      it does nothing on live media, nothing when Claude Code is signed in, shows its window when Claude Code is signed out or missing,
#      and does not show it a second time;
#   3. a picture of every state (out/screens/n515c-claude-setup-states.png).
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

b=out/welcome-build
rm -rf "$b"; mkdir -p "$b" out/screens
cmake -S welcome -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Debug >/dev/null 2>&1 && cmake --build "$b" >/dev/null 2>&1 || { echo "FAIL: the build failed (cmake --build $b)"; exit 1; }
chmod +x welcome/tests/fixtures/*

# 1. the unit tests
out="$(cd "$b" && QT_QPA_PLATFORM=offscreen ctest 2>&1)"
echo "$out" | grep -q "100% tests passed" && ok "unit tests: $(echo "$out" | grep -E 'tests passed')" || bad "unit tests: $out"

# 2. the real program
fx="$PWD/welcome/tests/fixtures"
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
export QT_QPA_PLATFORM=offscreen FAKE_DIR="$w" XDG_STATE_HOME="$w/state" NISSE_CLAUDE="$w/claude" NISSE_FETCH_CLAUDE="$fx/fake-fetch"
run() { timeout 6 "$b/nisse-welcome" --claude --auto >/dev/null 2>&1; echo $?; }
install -m 0755 "$fx/fake-claude" "$w/claude"

rc="$(NISSE_CMDLINE="ro rd.live.image quiet" run)"
[ "$rc" = 0 ] && [ ! -e "$w/state/nisse/claude-setup-shown" ] && ok "on live media it exits at once and leaves no marker" || bad "live media: rc=$rc"

: > "$w/loggedin"
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 0 ] && [ ! -e "$w/state/nisse/claude-setup-shown" ] && ok "signed in: it exits at once and leaves no marker" || bad "signed in: rc=$rc"
rm -f "$w/loggedin"

rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 124 ] && [ -e "$w/state/nisse/claude-setup-shown" ] && ok "signed out: the window stays open (the timeout ended it) and the marker is written" || bad "signed out: rc=$rc"

rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 0 ] && ok "a second login does not show it again" || bad "second run: rc=$rc"

rm -rf "$w/state"; rm -f "$w/claude"
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 124 ] && ok "Claude Code missing: the window opens" || bad "missing: rc=$rc"

# opened by hand it ignores the policy, even on live media
rc="$(NISSE_CMDLINE="rd.live.image" timeout 4 "$b/nisse-welcome" --claude >/dev/null 2>&1; echo $?)"
[ "$rc" = 124 ] && ok "opened by hand on live media: the window opens (the live launcher uses this)" || bad "by hand: rc=$rc"

# 3. the picture
unset NISSE_CLAUDE NISSE_FETCH_CLAUDE
png="$PWD/out/screens/n515c-claude-setup-states.png"
sed -e "s|@OUT@|$png|" -e "s|@QMLDIR@|../../welcome/qml|" welcome/tests/shots_harness.qml > "$b/shots.qml"
rm -f "$png"
/usr/lib64/qt6/bin/qml "$b/shots.qml" >/dev/null 2>&1
[ -s "$png" ] && ok "picture saved: $png" || bad "no picture"

[ "$failures" = 0 ] && { echo "PASS: welcome window"; exit 0; } || { echo "$failures failure(s)"; exit 1; }
