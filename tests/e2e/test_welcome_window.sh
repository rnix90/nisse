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

# the setup window waits for the welcome tour, so a first login never shows two windows
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 0 ] && [ ! -e "$w/state/nisse/claude-setup-shown" ] && ok "before the tour was shown the setup window stays away" || bad "setup window opened before the tour: rc=$rc"
mkdir -p "$w/state/nisse"; echo shown > "$w/state/nisse/welcome-tour-shown"

rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 124 ] && [ -e "$w/state/nisse/claude-setup-shown" ] && ok "signed out: the window stays open (the timeout ended it) and the marker is written" || bad "signed out: rc=$rc"

rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 0 ] && ok "a second login does not show it again" || bad "second run: rc=$rc"

rm -f "$w/state/nisse/claude-setup-shown" "$w/claude"
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 124 ] && ok "Claude Code missing: the window opens" || bad "missing: rc=$rc"

# the welcome tour
trun() { timeout 6 "$b/nisse-welcome" --tour --auto >/dev/null 2>&1; echo $?; }
rm -rf "$w/state"
rc="$(NISSE_CMDLINE="ro rd.live.image" trun)"
[ "$rc" = 0 ] && [ ! -e "$w/state/nisse/welcome-tour-shown" ] && ok "tour: on live media it does not open" || bad "tour live: rc=$rc"
rc="$(NISSE_CMDLINE="ro quiet" trun)"
[ "$rc" = 124 ] && [ -e "$w/state/nisse/welcome-tour-shown" ] && ok "tour: the first login opens it and writes the marker" || bad "tour first: rc=$rc"
rc="$(NISSE_CMDLINE="ro quiet" trun)"
[ "$rc" = 0 ] && ok "tour: the second login does not open it" || bad "tour second: rc=$rc"
rc="$(NISSE_CMDLINE="rd.live.image" timeout 4 "$b/nisse-welcome" --tour >/dev/null 2>&1; echo $?)"
[ "$rc" = 124 ] && ok "tour: opened by hand it always opens" || bad "tour by hand: rc=$rc"
# N-515g: in the boot the tour was shown in, the setup window stays away even though it decides after the tour wrote its marker
install -m 0755 "$fx/fake-claude" "$w/claude"; rm -f "$w/state/nisse/claude-setup-shown"
grep -qxF "$(cat /proc/sys/kernel/random/boot_id)" "$w/state/nisse/welcome-tour-shown" && ok "tour: the marker holds this boot's id" || bad "tour marker: $(cat "$w/state/nisse/welcome-tour-shown")"
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 0 ] && [ ! -e "$w/state/nisse/claude-setup-shown" ] && ok "the setup window stays away in the boot the tour was shown in" || bad "setup window beside the tour: rc=$rc"
echo some-earlier-boot > "$w/state/nisse/welcome-tour-shown"
rc="$(NISSE_CMDLINE="ro quiet" run)"
[ "$rc" = 124 ] && ok "a later boot shows the setup window" || bad "later boot: rc=$rc"
"$b/nisse-welcome" >/dev/null 2>&1; [ "$?" = 1 ] && ok "no mode given: it shows its help and exits 1" || bad "no mode"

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
png3="$PWD/out/screens/n921g-provider-setup-states.png"
sed -e "s|@OUT@|$png3|" -e "s|@QMLDIR@|../../welcome/qml|" welcome/tests/provider_shots_harness.qml > "$b/provider_shots.qml"
rm -f "$png3"
/usr/lib64/qt6/bin/qml "$b/provider_shots.qml" >/dev/null 2>&1
[ -s "$png3" ] && ok "picture saved: $png3" || bad "no provider picture"
png2="$PWD/out/screens/n515-welcome-tour-pages.png"
sed -e "s|@OUT@|$png2|" -e "s|@QMLDIR@|../../welcome/qml|" -e "s|@STICKER@|file://$PWD/assets/art/avatars/svg/nisse-loves-kde.svg|" welcome/tests/tour_shots_harness.qml > "$b/tour_shots.qml"
rm -f "$png2"
/usr/lib64/qt6/bin/qml "$b/tour_shots.qml" >/dev/null 2>&1
[ -s "$png2" ] && ok "picture saved: $png2" || bad "no tour picture"

[ "$failures" = 0 ] && { echo "PASS: welcome window"; exit 0; } || { echo "$failures failure(s)"; exit 1; }
