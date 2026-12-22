#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-930a: the built nisse-swap package, and the real script against a real swapon on the build VM's btrfs root (memory faked as 1 GB so the file is small).
# Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-swap ; bash tests/rpm/test_nisse_swap.sh   (needs sudo)
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(ls -v out/rpmbuild/RPMS/noarch/nisse-swap-[0-9]*.rpm 2>/dev/null | tail -1)"
[ -n "$rpmf" ] || { echo "FAIL: build nisse-swap first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/libexec/nisse/nisse-swapfile /usr/lib/systemd/system/nisse-swapfile.service /usr/lib/systemd/system-preset/86-nisse-swap.preset; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
tmp="$(mktemp -d)"; trap 'sudo swapoff /nisse-swap-test/swapfile 2>/dev/null; sudo btrfs subvolume delete /nisse-swap-test >/dev/null 2>&1; sudo rm -rf /nisse-swap-test; rm -rf "$tmp"' EXIT
(cd "$tmp" && rpm2cpio "$OLDPWD/$rpmf" | cpio -idm --quiet 2>/dev/null)
script="$tmp/usr/libexec/nisse/nisse-swapfile"
grep -q '^enable nisse-swapfile.service' "$tmp/usr/lib/systemd/system-preset/86-nisse-swap.preset" && ok "the preset enables the service" || bad "preset"
systemd-analyze verify "$tmp/usr/lib/systemd/system/nisse-swapfile.service" 2>&1 | grep -v "nisse-swapfile\b.*not found" | grep -qi "error\|invalid" && bad "systemd does not like the unit" || ok "systemd accepts the unit"
grep -q '^ConditionKernelCommandLine=!rd.live.image' "$tmp/usr/lib/systemd/system/nisse-swapfile.service" && ok "the unit does not run on live media" || bad "no live condition"

fstype="$(findmnt -no FSTYPE /)"
echo "info: the build VM root is $fstype"
printf 'MemTotal: 1048576 kB\n' > "$tmp/meminfo"
# only act when the VM has no disk swap, as a fresh install would
if [ -n "$(swapon --noheadings --show=NAME | grep -v zram)" ]; then echo "SKIP real run: the VM already has disk swap"; else
    sudo env NISSE_MEMINFO="$tmp/meminfo" NISSE_SWAP_DIR=/nisse-swap-test NISSE_CMDLINE=quiet sh "$script" > "$tmp/out.txt" 2>&1
    cat "$tmp/out.txt"
    line="$(swapon --noheadings --show=NAME,TYPE,SIZE,PRIO | grep nisse-swap-test)"
    [ -n "$line" ] && ok "a real swap file is on: $line" || bad "no swap file is on"
    echo "$line" | awk '{ exit !($4 == 10) }' && ok "at priority 10" || bad "wrong priority"
    echo "$line" | awk '{ exit !($3 == "1024M" || $3 == "1G") }' && ok "1 GB, as big as the faked memory" || bad "wrong size: $line"
    if [ "$fstype" = btrfs ]; then
        sudo btrfs subvolume show /nisse-swap-test >/dev/null 2>&1 && ok "btrfs: it is in its own subvolume" || bad "not a subvolume"
        lsattr -d /nisse-swap-test/swapfile 2>/dev/null | cut -c1-30 | grep -q C && ok "and has no copy-on-write" || echo "info: C attribute not shown (lsattr: $(lsattr /nisse-swap-test/swapfile 2>&1))"
    fi
    # a second run (the next boot) leaves it as it is
    sudo env NISSE_MEMINFO="$tmp/meminfo" NISSE_SWAP_DIR=/nisse-swap-test NISSE_CMDLINE=quiet sh "$script" > /dev/null 2>&1
    [ "$(swapon --noheadings --show=NAME | grep -c nisse-swap-test)" = 1 ] && ok "a second boot does not add it twice" || bad "twice"
fi
[ "$fail" -eq 0 ] && { echo "PASS: nisse-swap"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
