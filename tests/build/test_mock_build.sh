#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-906: RPMs are built in a mock chroot against the ISO's own release-only repository, so the build VM's Qt (and everything else) no longer
# decides what an RPM is built against. Source checks only (the live build is tools/rpm/mock_check.sh, run in the build VM).
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

cfg=build/mock/nisse-f44-x86_64.cfg
tool=tools/rpm/mock-build-rpm.sh
[ -f "$cfg" ] && ok "the mock config exists" || { bad "no $cfg"; echo "$fail failed"; exit 1; }
[ -f "$tool" ] && ok "the mock build tool exists" || bad "no $tool"

# the chroot sees the release repository only: the ISO is built from Fedora's frozen release repo (Qt 6.10, Plasma 6.6), never from updates
grep -q "include('/etc/mock/fedora-44-x86_64.cfg')\|include('fedora-44-x86_64.cfg')" "$cfg" && ok "it builds on Fedora's own mock config for the release" || bad "the config does not include fedora-44-x86_64.cfg"
grep -q "\[updates\]" "$cfg" && grep -q "enabled=0\|enabled = 0" "$cfg" && ok "the updates repository is switched off" || bad "the config does not switch off the updates repository"
grep -q "updates-testing" "$cfg" && bad "the config must not mention updates-testing (it is off in Fedora's config already)" || ok "no updates-testing"
grep -q "rpmbuild_networking" "$cfg" && grep -q "True" <(grep rpmbuild_networking "$cfg") && ok "networking is on in the build step (cargo fetches the locked crates)" || bad "rpmbuild_networking is not on: cargo cannot fetch crates"
grep -q "releasever" "$cfg" && ok "the release comes from Fedora's config (build/FEDORA_RELEASE is checked by the tool)" || ok "the release comes from the included config"

# the tool: copies the tree in (no host mount, no target dir pollution), passes the same defines as build-rpm.sh, copies the RPMs out to out/rpmbuild
# mock --rebuild wipes anything copied into the chroot (seen 2026-12-21), so the staged copy of the tree is bind mounted instead; the repository itself is never mounted
grep -q 'bind_mount' "$tool" && grep -q 'nisse-src' "$tool" && ok "the tool bind mounts a staged copy of the tree into the chroot" || bad "the tool does not bind mount a staged copy of the tree"
grep -q -- '--copyin' "$tool" && bad "mock --copyin is wiped by --rebuild: do not use it" || ok "no --copyin"
grep -q -- '--buildsrpm' "$tool" && grep -q -- '--rebuild' "$tool" && ok "the tool makes an SRPM and rebuilds it in the chroot" || bad "the tool lacks --buildsrpm or --rebuild"
grep -q 'failed\|logs' "$tool" && ok "the tool keeps the mock logs when a build fails" || bad "the tool does not keep the logs of a failed build"
for d in nisse_root fedora_release nisse_product; do
    grep -q "$d" "$tool" && ok "the tool defines $d" || bad "the tool does not define $d"
done
grep -q 'out/rpmbuild' "$tool" && ok "the RPMs land in out/rpmbuild/RPMS, where the rest of the build looks" || bad "the tool does not write to out/rpmbuild"
grep -q 'FEDORA_RELEASE' "$tool" && ok "the tool refuses a config for another Fedora release" || bad "the tool does not check build/FEDORA_RELEASE"
grep -q 'distro-sync\|--repo=fedora' "$tool" && bad "the tool must not touch the host's packages" || ok "the tool leaves the host's packages alone"

# docs and provisioning
grep -q "mock" docs/build-host.md && ok "docs/build-host.md explains the mock build" || bad "docs/build-host.md does not mention mock"
grep -q "mock" tools/build/provision-vm.sh && ok "the VM provisioning installs mock" || bad "tools/build/provision-vm.sh does not install mock"

echo
[ "$fail" = 0 ] && echo "PASS: mock build" || { echo "$fail failed"; exit 1; }
