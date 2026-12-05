#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks nisse's patched rebuild of Fedora's plasma-keyboard (ledger N-621): the keyboard takes the physical keys only when
# keyboard navigation is on, so that what the screen service types arrives as typed. Run in the Fedora build VM after:
#   tools/rpm/mock-build.sh plasma-keyboard
set -euo pipefail
cd "$(dirname "$0")/../.."

RPMS=out/rpmbuild/RPMS/x86_64
fail() { echo "FAIL: $*" >&2; exit 1; }
main="$(ls -v "$RPMS"/plasma-keyboard-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
kcm="$(ls -v "$RPMS"/kcm-plasma-keyboard-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$main" ] && [ -n "$kcm" ] || fail "plasma-keyboard RPMs not found (run tools/rpm/mock-build.sh plasma-keyboard)"

evr="$(rpm -qp --qf '%{EPOCH}:%{VERSION}-%{RELEASE}' "$main")"
case "$evr" in 1:6.6.4-*.fc44.nisse*) ;; *) fail "'$evr' does not say it is nisse's rebuild of Fedora's 1:6.6.4" ;; esac
[ "$(rpm -qp --qf '%{EPOCH}:%{VERSION}-%{RELEASE}' "$kcm")" = "$evr" ] || fail "the settings page is not from the same build"
rpm -qp --requires "$kcm" | grep -qF "plasma-keyboard = $evr" || fail "the settings page does not require this build"
echo "ok   $evr, with its settings page"

# built against the image's Qt (the release repository), not the newer updates set
rpm -qp --requires "$main" | grep -qxF 'libQt6Gui.so.6(Qt_6.10_PRIVATE_API)(64bit)' \
    || fail "not built against Qt 6.10 (built against the wrong Qt?)"
echo "ok   built against Qt 6.10"

# the patch is declared, and the build itself checks the patched line (%check), so a build without it cannot exist
spec=packaging/rpm/plasma-keyboard/plasma-keyboard.spec
grep -qE '^Patch[0-9]*: +0001-nisse-grab-only-for-keyboard-navigation\.patch$' "$spec" || fail "the spec does not apply the patch"
grep -qF "grep -qF 'm_input.setGrabbing(PlasmaKeyboardSettings::self()->keyboardNavigationEnabled());'" "$spec" \
    || fail "the spec's %check does not look for the patched line"
rpm -qp --changelog "$main" | grep -qF 'keyboard navigation' || fail "the changelog does not say what nisse changed"
echo "ok   the patch is applied and recorded"

grep -qF '<package name="plasma-keyboard"/>' build/kiwi/nisse/components/nisse-live.xml || fail "the image does not name it"
# Fedora has a plasma-keyboard of its own: an image build that did not build ours would silently take theirs
grep -qE '^tools/rpm/mock-build\.sh plasma-keyboard' build/build-all.sh || fail "build-all.sh does not build it"
echo "ok   the image build builds and installs it"

rc=packaging/rpm/plasma-keyboard/plasma-keyboard.rpmlintrc
[ -f "$rc" ] || fail "no $rc"
out="$(rpmlint -r "$rc" "$main" "$kcm" 2>&1 || true)"
errs="$(printf '%s\n' "$out" | grep -c ': E: ' || true)"
[ "$errs" = 0 ] || { printf '%s\n' "$out" | grep ': E: '; fail "rpmlint: $errs error(s)"; }
echo "ok   rpmlint: 0 errors"
echo "PASS: plasma-keyboard"
