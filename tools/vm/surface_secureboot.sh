#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-910c: does the linux-surface kernel start with Secure Boot on? Fedora's own signed shim and GRUB, the kernel as the project ships it, and a firmware with Microsoft's keys, in
# QEMU (software emulation: Secure Boot needs the processor mode that WHPX does not have). Once with nothing enrolled, where it has to be refused, and once with the project's
# certificate enrolled as a Machine Owner Key, where it has to start. The enrollment is written straight into the firmware's variables; on a real machine the person does it on
# the blue screen after a restart. Run in the build VM, after tools/rpm/mirror-surface.sh fetch.
#   needs: qemu-system-x86-core edk2-ovmf python3-virt-firmware mtools dosfstools shim-x64 grub2-efi-x64
set -u
cd "$(dirname "$0")/../.."
mirror="${1:-out/surface-mirror}"
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
w="$(mktemp -d)"
trap 'rm -rf "$w"' EXIT
fw=/usr/share/edk2/ovmf
unpack() { (cd "$w" && rpm2cpio "$1" | cpio -idm --quiet "$2" 2>/dev/null); }
core="$(realpath "$(find "$mirror" -name 'kernel-surface-core-*.rpm' | tail -1)")"
cert="$(realpath "$(find "$mirror" -name 'surface-secureboot-*.rpm' | tail -1)")"
[ -f "$core" ] && [ -f "$cert" ] || { echo "FAIL: run tools/rpm/mirror-surface.sh fetch first"; exit 1; }
unpack "$core" './lib/modules/*/vmlinuz'
unpack "$cert" './usr/share/surface-secureboot/surface.cer'
kernel="$(find "$w" -name vmlinuz | head -1)"
openssl x509 -inform der -in "$w/usr/share/surface-secureboot/surface.cer" -out "$w/surface.pem" || exit 1
version="$(basename "$(dirname "$kernel")")"

# the disk: what an installed Fedora has on its EFI partition, and the kernel beside it
disk="$w/esp.img"
truncate -s 256M "$disk"; mkfs.vfat -F 32 "$disk" >/dev/null
efi="$(sudo find /boot/efi/EFI /usr/lib/efi -name shimx64.efi 2>/dev/null | tail -1)"
grub="$(sudo find /boot/efi/EFI /usr/lib/efi -name grubx64.efi 2>/dev/null | tail -1)"
sudo cat "$efi" > "$w/shim.efi"; sudo cat "$grub" > "$w/grub.efi"
cat > "$w/grub.cfg" <<'CFG'
serial --unit=0 --speed=115200
terminal_output serial
echo GRUB-IS-HERE
linux /vmlinuz console=ttyS0,115200 panic=1
boot
echo GRUB-CAME-BACK
CFG
mmd -i "$disk" ::/EFI ::/EFI/BOOT ::/EFI/fedora
mcopy -i "$disk" "$w/shim.efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$disk" "$w/grub.efi" ::/EFI/BOOT/grubx64.efi
mcopy -i "$disk" "$w/grub.cfg" ::/EFI/fedora/grub.cfg
mcopy -i "$disk" "$w/grub.cfg" ::/EFI/BOOT/grub.cfg
mcopy -i "$disk" "$kernel" ::/vmlinuz

start() { # VARS LOG WORDS : boots until one of the words is on the serial line, or 6 minutes
    : > "$2"
    qemu-system-x86_64 -machine q35,smm=on -accel tcg -cpu max -m 1024 -display none -no-reboot -net none \
        -global driver=cfi.pflash01,property=secure,value=on \
        -drive "if=pflash,format=raw,unit=0,readonly=on,file=$fw/OVMF_CODE.secboot.fd" -drive "if=pflash,format=raw,unit=1,file=$1" \
        -drive "file=$disk,format=raw,if=virtio" -serial "file:$2" &
    local pid=$!
    for _ in $(seq 1 180); do
        grep -aqE "$3" "$2" && break
        kill -0 "$pid" 2>/dev/null || break
        sleep 2
    done
    sleep 2; kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
}
words='Linux version|bad shim signature|you need to load the kernel first|GRUB-CAME-BACK|Security Violation'

cp "$fw/OVMF_VARS.secboot.fd" "$w/plain.fd"
start "$w/plain.fd" "$w/plain.log" "$words"
grep -aq GRUB-IS-HERE "$w/plain.log" && ok "with Secure Boot on, Fedora's shim and GRUB start" || bad "GRUB did not start: $(tail -c 300 "$w/plain.log" | tr -d '\0')"
grep -aq 'Linux version' "$w/plain.log" && bad "the kernel started though nothing was enrolled" || { tr -d '\r\0\n' < "$w/plain.log" | sed 's/shimsignature/shim signature/' | grep -aq 'bad shim signature' && ok "without the certificate the Surface kernel is refused (bad shim signature)" || bad "it did not start, but not for its signature: $(tail -c 300 "$w/plain.log" | tr -d '\0')"; }

virt-fw-vars --input "$fw/OVMF_VARS.secboot.fd" --output "$w/mok.fd" --add-mok 605dab50-e046-4300-abb6-3dd810dd8b23 "$w/surface.pem" >/dev/null 2>&1 || bad "the certificate could not be enrolled"
start "$w/mok.fd" "$w/mok.log" "$words"
grep -aq "Linux version $version" "$w/mok.log" && ok "with it the Surface kernel $version starts" || bad "the kernel did not start: $(tail -c 400 "$w/mok.log" | tr -d '\0')"
for _ in 1; do grep -aqi 'secure boot enabled\|secureboot: Secure boot enabled' "$w/mok.log" && ok "and it says itself that Secure Boot is on"; done
[ -n "${KEEP:-}" ] && cp "$w"/*.log "$KEEP"/
[ "$fail" -eq 0 ] && { echo "PASS: surface secure boot"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
