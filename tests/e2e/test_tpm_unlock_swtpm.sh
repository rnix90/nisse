#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-518d: nisse-tpm-unlock against a real LUKS2 volume and a software TPM 2.0 (swtpm over its TCP socket), in the build VM
# (docs/encryption-spike.md). A wrong passphrase enrolls nothing; the right one adds a TPM key slot that opens the volume
# with no passphrase, puts the option on the volume's crypttab line and asks for an initramfs with tpm2-tss (a stand-in
# records the dracut call: the build VM's own boot image is left alone); the passphrase still opens it; disable wipes the slot
# and takes the option out. Needs root, swtpm and cryptsetup. The boot itself with a real chip is a Stage 9 check.
set -u
[ "$(id -u)" = 0 ] || exec sudo -n bash "$0" "$@"
here=$(cd "$(dirname "$0")/../.." && pwd)
script="$here/packaging/rpm/nisse-boot/nisse-tpm-unlock"
fails=0
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
ok() { echo "ok   $1"; }
command -v swtpm >/dev/null || { echo "FAIL: swtpm is not installed in the build VM (dnf install swtpm)"; exit 2; }
cryptsetup_attach=$(command -v systemd-cryptsetup || echo /usr/lib/systemd/systemd-cryptsetup)
name=nisse-tpm-test
t=$(mktemp -d)
loop=""
swtpm_pid=""
cleanup() {
    "$cryptsetup_attach" detach "$name" >/dev/null 2>&1
    [ -n "$loop" ] && losetup -d "$loop" 2>/dev/null
    [ -n "$swtpm_pid" ] && kill "$swtpm_pid" 2>/dev/null
    rm -rf "$t"
}
trap cleanup EXIT

truncate -s 64M "$t/disk.img"
printf 'right pass' > "$t/pass"
cryptsetup luksFormat --type luks2 -q --pbkdf pbkdf2 --pbkdf-force-iterations 1000 --key-file "$t/pass" "$t/disk.img" \
    || { echo "FAIL: could not make the LUKS2 volume"; exit 2; }
loop=$(losetup -f --show "$t/disk.img")
mkdir -p "$t/tpm" "$t/sys/tpm0" "$t/run"
swtpm socket --tpm2 --tpmstate dir="$t/tpm" --server type=tcp,port=2321 --ctrl type=tcp,port=2322 \
    --flags not-need-init,startup-clear > "$t/swtpm.log" 2>&1 &
swtpm_pid=$!
sleep 2
echo 2 > "$t/sys/tpm0/tpm_version_major"
printf '%s %s none discard\n' "$name" "$loop" > "$t/crypttab"
cat > "$t/dracut" <<EOF
#!/bin/sh
echo "\$*" >> "$t/dracut.log"
EOF
chmod +x "$t/dracut"
# nisse-boot is the next test's business (tests/shell/test_nisse_boot.sh, and the lock on a real GRUB: tools/vm/faults); here it
# only records the calls, so the VM's own /boot is left alone
cat > "$t/nisse-boot" <<EOF
#!/bin/sh
echo "\$*" >> "$t/boot.log"
[ "\$1" = lock-editing ] && cat > "$t/boot-stdin"
exit 0
EOF
chmod +x "$t/nisse-boot"
export NISSE_TPM_SYSFS="$t/sys" NISSE_TPM_ROOT="$name $loop" NISSE_CRYPTTAB="$t/crypttab" NISSE_TPM_STATE="$t/state" \
       NISSE_DRACUT_CONF="$t/dracut.conf.d/90-nisse-tpm2.conf" NISSE_DRACUT="$t/dracut" NISSE_TPM2_DEVICE="swtpm:" \
       NISSE_TPM_RUNDIR="$t/run" NISSE_BOOT_TOOL="$t/nisse-boot"
slots() { systemd-cryptenroll "$loop" 2>/dev/null | grep -c tpm2; }

out=$(printf 'wrong\nboot menu pw 1\n' | bash "$script" enable)
[ "$out" = "The passphrase is wrong, so nothing was changed." ] && [ "$(slots)" = 0 ] && ok "a wrong passphrase enrolls nothing" \
    || fail "wrong passphrase: $out, tpm2 slots $(slots)"

out=$(printf 'right pass\nboot menu pw 1\n' | bash "$script" enable)
[ "$out" = "The chip now unlocks the disk. The passphrase still works too." ] && ok "enable: $out" || fail "enable: $out"
[ "$(slots)" = 1 ] && ok "a TPM key slot was added" || fail "tpm2 slots after enable: $(slots)"
if "$cryptsetup_attach" attach "$name" "$loop" - tpm2-device=swtpm:,headless=true >/dev/null 2>&1 && [ -e "/dev/mapper/$name" ]; then
    ok "the TPM alone opens the volume, no passphrase"
    "$cryptsetup_attach" detach "$name" >/dev/null 2>&1
else
    fail "the TPM did not open the volume"
fi
cryptsetup open --test-passphrase --key-file "$t/pass" "$loop" && ok "the passphrase still opens it" || fail "the passphrase no longer opens it"
grep -qx "$name $loop none discard,tpm2-device=swtpm:" "$t/crypttab" && ok "the crypttab line has the option" || fail "crypttab: $(cat "$t/crypttab")"
[ "$(cat "$t/boot-stdin" 2>/dev/null)" = "boot menu pw 1" ] && ok "the boot menu is locked with the second line" || fail "no lock: $(cat "$t/boot.log" 2>&1)"
grep -q 'tpm2-tss' "$t/dracut.conf.d/90-nisse-tpm2.conf" && grep -qx -- "-f --regenerate-all" "$t/dracut.log" \
    && ok "the initramfs is asked for with tpm2-tss" || fail "dracut: $(cat "$t/dracut.log" 2>&1)"
ls /usr/lib/dracut/modules.d/ | grep -q 'tpm2-tss' && ok "dracut has the tpm2-tss module" || fail "no tpm2-tss dracut module"

out=$(bash "$script" disable)
[ "$out" = "The chip no longer unlocks the disk; the passphrase does." ] && ok "disable: $out" || fail "disable: $out"
grep -qx unlock-editing "$t/boot.log" && ok "the boot menu lock is taken off again" || fail "no unlock: $(cat "$t/boot.log" 2>&1)"
[ "$(slots)" = 0 ] && ok "the TPM key slot is wiped" || fail "tpm2 slots after disable: $(slots)"
"$cryptsetup_attach" attach "$name" "$loop" - tpm2-device=swtpm:,headless=true >/dev/null 2>&1 \
    && { fail "the TPM still opened the volume after disable"; "$cryptsetup_attach" detach "$name" >/dev/null 2>&1; } \
    || ok "the TPM no longer opens it"
grep -qx "$name $loop none discard" "$t/crypttab" && ok "the crypttab line is as it was" || fail "crypttab after disable: $(cat "$t/crypttab")"

[ $fails -eq 0 ] && echo "PASS: nisse-tpm-unlock against swtpm" || { echo "$fails failure(s)"; exit 1; }
