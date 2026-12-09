#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-518d: nisse-tpm-unlock with stand-ins for systemd-cryptenroll, dracut and id (the real chip and disk are in
# tests/e2e/test_tpm_unlock_swtpm.sh, in the build VM against swtpm). Status only with LUKS2 and a TPM 2.0; enable puts the
# passphrase in a private file, never on a command line, and a wrong one changes nothing; the crypttab option, the dracut
# module and the state come and go with enable and disable.
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
script="$here/packaging/rpm/nisse-boot/nisse-tpm-unlock"
fails=0
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
ok() { echo "ok   $1"; }
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
mkdir -p "$t/bin" "$t/sys/tpm0" "$t/run"

cat > "$t/bin/id" <<EOF
#!/bin/sh
if [ "\$1" = -u ]; then cat "$t/uid" 2>/dev/null || echo 0; else exec /usr/bin/id "\$@"; fi
EOF
cat > "$t/bin/systemd-cryptenroll" <<EOF
#!/bin/sh
echo "\$*" >> "$t/enroll.log"
for a in "\$@"; do
    case "\$a" in --unlock-key-file=*) f=\${a#*=}; cp "\$f" "$t/seen-pass"; [ "\$(cat "\$f")" = "right pass" ] || exit 1 ;; esac
done
exit 0
EOF
cat > "$t/bin/dracut" <<EOF
#!/bin/sh
echo "\$*" >> "$t/dracut.log"
EOF
chmod +x "$t/bin/"*
export PATH="$t/bin:$PATH" NISSE_TPM_SYSFS="$t/sys" NISSE_TPM_ROOT="luks-abc /dev/vda3" NISSE_CRYPTTAB="$t/crypttab" \
       NISSE_TPM_STATE="$t/state/tpm-unlock" NISSE_DRACUT_CONF="$t/dracut.conf.d/90-nisse-tpm2.conf" NISSE_TPM_RUNDIR="$t/run"
printf 'luks-abc UUID=abc none discard\nother UUID=x none\n' > "$t/crypttab"
tab_before=$(cat "$t/crypttab")

# no chip: not offered
s=$(bash "$script" status)
case "$s" in *'"available": false'*'TPM 2.0'*) ok "no TPM 2.0: not offered, and says why" ;; *) fail "status without a chip: $s" ;; esac
echo 1 > "$t/sys/tpm0/tpm_version_major"
case "$(bash "$script" status)" in *'"available": false'*) ok "a TPM 1.2 chip is not offered" ;; *) fail "a TPM 1.2 chip was offered" ;; esac
echo 2 > "$t/sys/tpm0/tpm_version_major"
case "$(bash "$script" status)" in *'"available": true, "on": false'*) ok "LUKS2 and a TPM 2.0: offered, off" ;; *) fail "status with LUKS2 and TPM 2.0" ;; esac
# the build VM's own root is not encrypted
case "$(NISSE_TPM_ROOT= bash "$script" status)" in *'"available": false'*'LUKS2'*) ok "a disk without LUKS2 is not offered" ;; *) fail "an unencrypted root was offered" ;; esac

# not root
echo 1000 > "$t/uid"
out=$(printf 'right pass' | bash "$script" enable)
[ $? -ne 0 ] && [ "$out" = "Only root can change how the disk is unlocked." ] && ok "only root may enable" || fail "a non-root enable: $out"
rm -f "$t/uid"

# a wrong passphrase changes nothing
out=$(printf 'wrong' | bash "$script" enable)
rc=$?
[ $rc -ne 0 ] && [ "$out" = "The passphrase is wrong, so nothing was changed." ] && ok "a wrong passphrase says so" || fail "wrong passphrase: rc=$rc $out"
[ "$(cat "$t/crypttab")" = "$tab_before" ] && [ ! -e "$t/dracut.conf.d/90-nisse-tpm2.conf" ] && [ ! -e "$t/state/tpm-unlock" ] \
    && [ ! -e "$t/dracut.log" ] && ok "and changes nothing" || fail "a wrong passphrase changed something"

# the right one
out=$(printf 'right pass' | bash "$script" enable)
rc=$?
[ $rc -eq 0 ] && [ "$out" = "The chip now unlocks the disk. The passphrase still works too." ] && ok "enable says so" || fail "enable: rc=$rc $out"
grep -q -- "--tpm2-device=auto --tpm2-pcrs=7 /dev/vda3" "$t/enroll.log" && ok "enrolled on the LUKS device with PCR 7" || fail "enroll: $(cat "$t/enroll.log")"
grep -q "right pass" "$t/enroll.log" && fail "the passphrase was on a command line" || ok "the passphrase never on a command line"
[ "$(cat "$t/seen-pass")" = "right pass" ] && ok "the passphrase handed over exactly, no newline" || fail "the passphrase handed over: $(od -c "$t/seen-pass" | head -2)"
[ -z "$(ls -A "$t/run")" ] && ok "the private file is gone" || fail "left in the run folder: $(ls -A "$t/run")"
grep -qx "luks-abc UUID=abc none discard,tpm2-device=auto" "$t/crypttab" && grep -qx "other UUID=x none" "$t/crypttab" \
    && ok "crypttab: the option on the root's line only" || fail "crypttab: $(cat "$t/crypttab")"
grep -q 'add_dracutmodules+=" tpm2-tss "' "$t/dracut.conf.d/90-nisse-tpm2.conf" && ok "the initramfs gets tpm2-tss" || fail "no dracut module"
grep -qx -- "-f --regenerate-all" "$t/dracut.log" && ok "the initramfs is rebuilt" || fail "dracut: $(cat "$t/dracut.log" 2>&1)"
case "$(bash "$script" status)" in *'"on": true'*) ok "status says on" ;; *) fail "status after enable" ;; esac
out=$(printf 'right pass' | bash "$script" enable)
[ $? -ne 0 ] && [ "$out" = "The chip already unlocks the disk." ] && ok "a second enable is refused" || fail "a second enable: $out"

# off again
out=$(bash "$script" disable)
[ $? -eq 0 ] && [ "$out" = "The chip no longer unlocks the disk; the passphrase does." ] && ok "disable says so" || fail "disable: $out"
grep -q -- "--wipe-slot=tpm2 /dev/vda3" "$t/enroll.log" && ok "the chip's slot is wiped" || fail "no wipe"
[ "$(cat "$t/crypttab")" = "$tab_before" ] && ok "crypttab as it was" || fail "crypttab after disable: $(cat "$t/crypttab")"
[ ! -e "$t/dracut.conf.d/90-nisse-tpm2.conf" ] && [ ! -e "$t/state/tpm-unlock" ] && ok "the module and the state are gone" || fail "left after disable"

# a line with no options
printf 'luks-abc UUID=abc none\n' > "$t/crypttab"
printf 'right pass' | bash "$script" enable >/dev/null
grep -qx "luks-abc UUID=abc none tpm2-device=auto" "$t/crypttab" && ok "a line with no options gets just the option" || fail "no options: $(cat "$t/crypttab")"
bash "$script" disable >/dev/null
grep -qx "luks-abc UUID=abc none" "$t/crypttab" && ok "and is as it was after disable" || fail "after disable: $(cat "$t/crypttab")"

[ $fails -eq 0 ] && echo "PASS: nisse-tpm-unlock" || { echo "$fails failure(s)"; exit 1; }
