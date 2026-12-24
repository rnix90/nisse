#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901s: a disk laid out like a Windows computer's, for installing nisse beside it: the EFI partition with Windows Boot Manager's file in its place (a small stand-in program that
# says hello), the reserved partition, a Windows partition whose files have known checksums, a recovery partition at the end, and free space in between, as Windows leaves it when
# it shrinks its partition. With --bitlocker the Windows partition has BitLocker's signature instead of a file system. Nothing of Microsoft's is in it. Run in the build VM.
#   tools/vm/windows_disk.sh OUT.qcow2 [--bitlocker]      needs: gdisk dosfstools ntfsprogs mtools grub2-efi-x64-modules qemu-img
set -euo pipefail
out="$1"; lock="${2:-}"
w="$(mktemp -d)"; loop=""
trap '[ -z "$loop" ] || sudo losetup -d "$loop"; rm -rf "$w"' EXIT
truncate -s 64G "$w/disk"
sgdisk -Z "$w/disk" >/dev/null 2>&1 || true
sgdisk -n 1:0:+100M -t 1:ef00 -c 1:"EFI system partition" -n 2:0:+16M -t 2:0c01 -c 2:"Microsoft reserved partition" -n 3:0:+24G -t 3:0700 -c 3:"Basic data partition" \
    -n 4:-600M:0 -t 4:2700 -c 4:"Basic data partition" "$w/disk" >/dev/null
loop="$(sudo losetup --find --show --partscan "$w/disk")"
sudo mkfs.vfat -F 32 -n SYSTEM "${loop}p1" >/dev/null
printf 'serial --unit=0 --speed=115200\nterminal_output console serial\necho WINDOWS-STAND-IN-STARTED\nsleep 600\n' > "$w/hello.cfg"
grub2-mkstandalone -O x86_64-efi -o "$w/hello.efi" --modules="serial terminal echo sleep" "boot/grub/grub.cfg=$w/hello.cfg" 2>/dev/null
sudo mmd -i "${loop}p1" ::/EFI ::/EFI/Microsoft ::/EFI/Microsoft/Boot ::/EFI/Boot
for to in ::/EFI/Microsoft/Boot/bootmgfw.efi ::/EFI/Boot/bootx64.efi; do sudo mcopy -i "${loop}p1" "$w/hello.efi" "$to"; done
if [ "$lock" = --bitlocker ]; then
    # what a program sees of a BitLocker volume: its boot sector says so, and the rest is noise
    printf '\xeb\x58\x90-FVE-FS-\x00\x02\x08\x00\x00' | sudo dd of="${loop}p3" conv=notrunc status=none
    sudo dd if=/dev/urandom of="${loop}p3" bs=1M seek=1 count=8 conv=notrunc status=none
else
    sudo mkfs.ntfs --quick --quiet --label Windows "${loop}p3"
    mkdir "$w/m"; sudo mount -t ntfs3 "${loop}p3" "$w/m" 2>/dev/null || sudo ntfs-3g "${loop}p3" "$w/m"
    sudo mkdir -p "$w/m/Windows/System32" "$w/m/Users/Sam/Documents"
    sudo dd if=/dev/urandom of="$w/m/Users/Sam/Documents/letters.bin" bs=1M count=64 status=none
    (cd "$w/m" && sudo sha256sum Users/Sam/Documents/letters.bin | sudo tee sums.txt >/dev/null)
    sudo umount "$w/m"
fi
sudo mkfs.ntfs --quick --quiet --label Recovery "${loop}p4"
sudo sgdisk -p "$loop" | tail -5
sync; sudo losetup -d "$loop"; loop=""
qemu-img convert -O qcow2 "$w/disk" "$out"
ls -la "$out"
