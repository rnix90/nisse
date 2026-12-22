#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-906: the live check of the mock build, run in the Fedora build VM. Builds nisse-panel in the clean chroot and asserts that it was built against the
# Qt the release repository has (what the ISO ships), whatever Qt the VM itself carries, and that the chroot has no updates repository.
#   tools/rpm/mock_check.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

"$root/tools/rpm/mock-build-rpm.sh" nisse-panel
rpmf="$(ls -v "$root"/out/rpmbuild/RPMS/x86_64/nisse-panel-[0-9]*.rpm | tail -1)"
want="$(dnf --repo=fedora --quiet repoquery --latest-limit=1 --qf '%{version}' qt6-qtbase 2>/dev/null | head -1)"
req="$(rpm -qp --requires "$rpmf" | grep -o 'libQt6Core.so.6(Qt_6\.[0-9]*)' | sort -V | tail -1)"   # the newest Qt version the panel needs
echo "release repository Qt: $want; the panel requires: $req"
mm="$(echo "$want" | cut -d. -f1,2)"
[ "$req" = "libQt6Core.so.6(Qt_$mm)" ] && ok "the panel was built against the release repository's Qt ($mm)" || bad "the panel requires $req, the release repository has Qt $want"

if sudo mock -r "$root/build/mock/nisse-f44-x86_64.cfg" --shell 'dnf repolist 2>/dev/null' 2>/dev/null | grep -qw updates; then bad "the chroot has an updates repository"; else ok "the chroot has no updates repository"; fi
[ "$fail" = 0 ] && echo "PASS: mock build" || { echo "$fail failed"; exit 1; }
