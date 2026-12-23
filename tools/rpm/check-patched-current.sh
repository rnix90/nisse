#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-925m: fail when Fedora has a newer kf6-kio or dolphin than the one nisse's patch was written for, so the image never quietly falls back to real paths.
# packaging/rpm/NAME-nisse/BASE holds the exact Fedora name-version-release.dist the patch applies to. Run in the update job (and by hand) where dnf can see
# Fedora's release and updates repositories:   tools/rpm/check-patched-current.sh
# NISSE_LATEST_CMD (a command taking the package name and printing its newest "version-release" in Fedora) replaces the dnf query; the test uses it.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
latest() {
    if [ -n "${NISSE_LATEST_CMD:-}" ]; then "$NISSE_LATEST_CMD" "$1"; return; fi
    # NISSE_CHECK_RELEASE_ONLY=1: only Fedora's release repository, which is all the image carries (build/build-all.sh); unset: updates too (the update job)
    local repos=()
    [ -n "${NISSE_CHECK_RELEASE_ONLY:-}" ] && repos=(--disablerepo='*' --enablerepo=fedora)
    dnf -q "${repos[@]}" repoquery --latest-limit 1 --qf '%{version}-%{release}' "$1" 2>/dev/null | head -1
}
vercmp() { rpm --eval "%{lua: print(rpm.vercmp('$1', '$2'))}"; }
status=0
found=0
for dir in "$root"/packaging/rpm/*-nisse; do
    [ -f "$dir/BASE" ] || continue
    found=1
    pkg="$(basename "$dir")"; pkg="${pkg%-nisse}"
    base="$(tr -d '[:space:]' < "$dir/BASE")"
    have="${base#"$pkg"-}"
    now="$(latest "$pkg")"
    if [ -z "$now" ]; then echo "FAIL: cannot see Fedora's current $pkg (is the repository reachable?)" >&2; status=1; continue; fi
    case "$(vercmp "$now" "$have")" in
        -1|0) echo "ok: $pkg-$have is Fedora's current $pkg" ;;
        1) echo "FAIL: Fedora has $pkg-$now, newer than $pkg-$have the nisse patch was written for: re-base packaging/rpm/$pkg-nisse (new BASE, patch applied, tests run), then rebuild" >&2; status=1 ;;
        *) echo "FAIL: cannot compare $pkg-$now with $pkg-$have (is rpm installed?)" >&2; status=1 ;;
    esac
done
[ "$found" = 1 ] || { echo "FAIL: no packaging/rpm/*-nisse/BASE found" >&2; exit 1; }
exit "$status"
