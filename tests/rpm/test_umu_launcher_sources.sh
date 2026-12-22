#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927a: the source of the rebuilt umu-launcher package (packaging/rpm/umu-launcher). Fedora 44 does not ship it; upstream's own spec fetches with wget during the
# build and bundles by date, so nisse builds the pinned tag itself. Static checks, run anywhere. The built package is checked by tests/rpm/test_umu_launcher.sh.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/umu-launcher
spec=$d/umu-launcher.spec
for f in "$spec" "$d/fetch-sources.sh" "$d/sources.sha256" "$d/needs-network" "$d/umu-launcher.rpmlintrc"; do
    [ -f "$f" ] && ok "$f exists" || bad "$f is missing"
done
[ -f "$spec" ] || { echo "FAILED: $fail"; exit 1; }
ver="$(sed -n 's/^Version:[[:space:]]*//p' "$spec" | head -1)"
[ -n "$ver" ] && ok "the spec pins version $ver" || bad "no Version"
grep -q "umu-launcher-$ver.tar.gz" "$d/sources.sha256" && grep -Eq '^[0-9a-f]{64}  ' "$d/sources.sha256" && ok "sources.sha256 has a sha256 for the tarball" || bad "no checksum for umu-launcher-$ver.tar.gz"
grep -q "sha256sum" "$d/fetch-sources.sh" && ok "the fetch checks the checksum" || bad "the fetch does not check the checksum"
grep -q "^Name:[[:space:]]*umu-launcher" "$spec" && ok "the package is umu-launcher" || bad "wrong name"
grep -q "^Release:.*nisse" "$spec" && ok "the release says nisse" || bad "the release does not say nisse"
n="$(sed -n 's/^Release:[[:space:]]*\([0-9]*\).*/\1/p' "$spec" | head -1)"
grep -qE "^\* .* - $ver-$n" "$spec" && ok "the changelog has an entry for $ver-$n" || bad "no changelog entry for $ver-$n"
grep -q "^License:[[:space:]]*GPL-3.0" "$spec" && ok "the license is GPL 3" || bad "the license line is not GPL 3"
grep -q "%license LICENSE" "$spec" && ok "the license text is packaged" || bad "the license text is not packaged"
grep -q -- "--use-system-pyzstd" "$spec" && grep -q -- "--use-system-urllib" "$spec" && ok "it uses Fedora's pyzstd and urllib3, not bundled copies" || bad "bundled pyzstd or urllib3"
grep -q "umu-run" "$spec" && ok "umu-run is in the package" || bad "no umu-run"
if grep -v '^#' "$spec" | grep -qE "wget|git clone|curl"; then bad "the build downloads outside the pinned source"; else ok "the build downloads nothing but what cargo fetches (needs-network)"; fi
[ "$fail" -eq 0 ] && { echo "PASS: umu-launcher sources"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
