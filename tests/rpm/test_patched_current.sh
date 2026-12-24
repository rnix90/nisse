#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-925m: tools/rpm/check-patched-current.sh passes on the version a patch was written for and FAILS on a faked newer one (and on an unreachable repository).
# Needs rpm (any Fedora host or the build VM).
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
fake() { # fake NAME-VERSION-RELEASE-table: prints the "latest" for the package named by $1
    printf '#!/bin/sh\ncase "$1" in\n' > "$work/latest.sh"
    for pair in "$@"; do printf '  %s) echo %s ;;\n' "${pair%%=*}" "${pair#*=}" >> "$work/latest.sh"; done
    printf '  *) ;;\nesac\n' >> "$work/latest.sh"
    chmod +x "$work/latest.sh"
}
base_of() { sed "s/^$1-//" "packaging/rpm/$1-nisse/BASE" | tr -d '[:space:]'; }
kio="$(base_of kf6-kio)"; dol="$(base_of dolphin)"; brz="$(base_of plasma-breeze)"
[ -n "$kio" ] && [ -n "$dol" ] && [ -n "$brz" ] || fail "the BASE files are empty"

fake "kf6-kio=$kio" "dolphin=$dol" "plasma-breeze=$brz"
NISSE_LATEST_CMD="$work/latest.sh" tools/rpm/check-patched-current.sh >/dev/null || fail "the check failed on the version the patches were written for"

# Fedora moved on: a newer release, and a newer version
fake "kf6-kio=${kio%%-*}-2.fc44" "dolphin=$dol" "plasma-breeze=$brz"
if NISSE_LATEST_CMD="$work/latest.sh" tools/rpm/check-patched-current.sh >/dev/null 2>&1; then fail "the check passed with a newer kf6-kio release"; fi
fake "kf6-kio=$kio" "dolphin=99.1.0-1.fc44" "plasma-breeze=$brz"
if NISSE_LATEST_CMD="$work/latest.sh" tools/rpm/check-patched-current.sh >/dev/null 2>&1; then fail "the check passed with a newer dolphin version"; fi
fake "kf6-kio=$kio" "dolphin=$dol" "plasma-breeze=6.99.0-1.fc44"
if NISSE_LATEST_CMD="$work/latest.sh" tools/rpm/check-patched-current.sh >/dev/null 2>&1; then fail "the check passed with a newer plasma-breeze version"; fi
# the repository cannot be read: not a pass
fake
if NISSE_LATEST_CMD="$work/latest.sh" tools/rpm/check-patched-current.sh >/dev/null 2>&1; then fail "the check passed with no answer from the repository"; fi
echo "PASS: test_patched_current.sh"
