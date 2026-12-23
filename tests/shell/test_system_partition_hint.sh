#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901q (1): the boot partitions are not drives. packaging/rpm/nisse-drives/nisse-system-partition-hint says UDISKS_IGNORE=1 for a file system that
# /etc/fstab mounts at /boot or /boot/efi (the 2 GB partition in Bert's install notes shown beside the person's own disks), and nothing for anything else.
# Part 2 (build VM only, needs sudo and udevadm): the shipped rule really gives a loop device with that UUID the property.
set -u
cd "$(dirname "$0")/../.."
hint="$PWD/packaging/rpm/nisse-drives/nisse-system-partition-hint"
rules="$PWD/packaging/rpm/nisse-drives/90-nisse-system-partitions.rules"
fail=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=$((fail + 1)); }
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
cat > "$work/fstab" <<'FS'
# /etc/fstab
UUID=1111-AAAA                             /boot/efi  vfat   umask=0077,shortname=winnt 0 2
UUID=2222bbbb-0000-4000-8000-000000000001  /boot      xfs    defaults 0 0
UUID=3333cccc-0000-4000-8000-000000000002  /          btrfs  subvol=root,compress=zstd:1 0 0
UUID=4444dddd-0000-4000-8000-000000000003  /home      btrfs  subvol=home 0 0
UUID=5555eeee-0000-4000-8000-000000000004  /mnt/data  ext4   defaults,nofail 0 2
LABEL=other                                /boot/old  ext4   defaults 0 0
FS
run() { NISSE_FSTAB="$work/fstab" sh "$hint" "$@"; }
[ "$(run 2222bbbb-0000-4000-8000-000000000001)" = "UDISKS_IGNORE=1" ] && ok "the /boot partition is ignored" || bad "/boot: $(run 2222bbbb-0000-4000-8000-000000000001)"
[ "$(run 1111-AAAA)" = "UDISKS_IGNORE=1" ] && ok "the EFI system partition is ignored" || bad "ESP: $(run 1111-AAAA)"
[ "$(run 1111-aaaa)" = "UDISKS_IGNORE=1" ] && ok "a FAT uuid matches in either case" || bad "ESP lowercase: $(run 1111-aaaa)"
for u in 3333cccc-0000-4000-8000-000000000002 4444dddd-0000-4000-8000-000000000003 5555eeee-0000-4000-8000-000000000004 9999-ZZZZ ""; do
    [ -z "$(run "$u")" ] && ok "nothing for ${u:-an empty uuid}" || bad "'$u' got: $(run "$u")"
done
[ -z "$(NISSE_FSTAB="$work/missing" sh "$hint" 2222bbbb-0000-4000-8000-000000000001)" ] && ok "no fstab (the live system): nothing is hidden" || bad "a missing fstab hid something"
grep -q "nisse-system-partition-hint" "$rules" && grep -q 'IMPORT{program}' "$rules" && ok "the rule asks the helper" || bad "the rule does not call the helper"

# part 2: udev itself, on a loop device carrying a file system with a known UUID
if command -v udevadm >/dev/null && sudo -n true 2>/dev/null && command -v mkfs.ext4 >/dev/null; then
    img="$work/boot.img"; truncate -s 64M "$img"
    uuid=2222bbbb-0000-4000-8000-0000000000aa
    mkfs.ext4 -q -U "$uuid" "$img"
    dev="$(sudo losetup --find --show "$img")"
    echo "UUID=$uuid /boot ext4 defaults 0 0" > "$work/fstab2"
    sed -e "s#/usr/libexec/nisse/nisse-system-partition-hint#/usr/bin/env NISSE_FSTAB=$work/fstab2 $hint#" "$rules" | sudo tee /etc/udev/rules.d/90-nisse-system-partitions.rules >/dev/null
    sudo udevadm control --reload; sudo udevadm trigger --action=change "$dev"; sudo udevadm settle
    if udevadm info --query=property "$dev" | grep -qx "UDISKS_IGNORE=1"; then ok "udev gives the /boot device UDISKS_IGNORE=1"; else bad "udev did not set UDISKS_IGNORE on $dev"; udevadm info --query=property "$dev" | grep -i "uuid\|ignore" >&2; fi
    sudo losetup -d "$dev"; sudo rm -f /etc/udev/rules.d/90-nisse-system-partitions.rules; sudo udevadm control --reload
else
    echo "skip part 2 (needs udevadm, mkfs.ext4 and sudo: run it in the build VM)"
fi
[ "$fail" = 0 ] && echo "PASS: test_system_partition_hint.sh" || { echo "$fail failed"; exit 1; }
