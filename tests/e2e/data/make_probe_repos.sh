#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run in the Fedora build VM: builds the probe package in five versions and the local file repositories the safe-apply and
# rollback end-to-end tests update from, and packs them as out/e2e/probe-repos.tgz:
#   probe-1.0.rpm      what the test installs first
#   repo-none/         probe 1.0 only: nothing to update
#   repo-good/         probe 2.0: an ordinary update
#   repo-good2/        probe 2.5: a second update, the one that never gets verified
#   repo-bad/          probe 3.0 whose %pre fails: an update that cannot be applied
#   repo-broken/       probe 4.0 that installs fine and ships a health check that always fails: the watchdog undoes it (N-310)
set -euo pipefail
cd "$(dirname "$0")/../../.."
spec="$PWD/tests/e2e/data/nisse-e2e-probe.spec"
out="$PWD/out/e2e"
top="$(mktemp -d)"
trap 'rm -rf "$top"' EXIT
rm -rf "$out"; mkdir -p "$out/pack"
build() { # version [bad|broken]
    rpmbuild -bb --define "_topdir $top" --define "ver $1" ${2:+--define "${2} 1"} "$spec" >/dev/null 2>&1
    ls "$top/RPMS/noarch/nisse-e2e-probe-$1-1.noarch.rpm"
}
v1="$(build 1.0)"; v2="$(build 2.0)"; v25="$(build 2.5)"; v3="$(build 3.0 badpre)"; v4="$(build 4.0 brokencheck)"
cp "$v1" "$out/pack/probe-1.0.rpm"
for r in none good good2 bad broken; do mkdir -p "$out/pack/repo-$r"; done
cp "$v1" "$out/pack/repo-none/"; cp "$v2" "$out/pack/repo-good/"; cp "$v25" "$out/pack/repo-good2/"; cp "$v3" "$out/pack/repo-bad/"; cp "$v4" "$out/pack/repo-broken/"
for r in none good good2 bad broken; do createrepo_c "$out/pack/repo-$r" >/dev/null; done
# N-704: the same good and broken updates published as SECURITY updates (an updateinfo advisory), for the quiet updater
#   repo-sec-good/     probe 2.0 under a security advisory
#   repo-sec-broken/   probe 4.0 (its health check always fails) under a security advisory
advisory() { # repo version
    cat > "$top/updateinfo.xml" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<updates>
  <update from="nisse-e2e" status="stable" type="security" version="1">
    <id>NISSE-E2E-$2</id>
    <title>nisse e2e probe security fix $2</title>
    <issued date="2026-12-09 00:00:00"/>
    <severity>Important</severity>
    <description>A pretend security fix for the quiet updater's test.</description>
    <pkglist>
      <collection short="e2e">
        <name>nisse e2e</name>
        <package name="nisse-e2e-probe" version="$2" release="1" epoch="0" arch="noarch">
          <filename>nisse-e2e-probe-$2-1.noarch.rpm</filename>
        </package>
      </collection>
    </pkglist>
  </update>
</updates>
EOF
    modifyrepo_c --mdtype=updateinfo "$top/updateinfo.xml" "$out/pack/repo-$1/repodata" >/dev/null
}
mkdir -p "$out/pack/repo-sec-good" "$out/pack/repo-sec-broken"
cp "$v2" "$out/pack/repo-sec-good/"; cp "$v4" "$out/pack/repo-sec-broken/"
createrepo_c "$out/pack/repo-sec-good" >/dev/null; advisory sec-good 2.0
createrepo_c "$out/pack/repo-sec-broken" >/dev/null; advisory sec-broken 4.0
tar -C "$out/pack" -czf "$out/probe-repos.tgz" .
ls -l "$out/probe-repos.tgz"
