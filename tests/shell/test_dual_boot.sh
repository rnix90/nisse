#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901s: the boot menu beside Windows. Runs the real snippets (20_nisse_windows, 10_nisse_basic, 30_nisse_firmware, 35_nisse_more_ways) against a scratch EFI
# system partition with and without Windows Boot Manager, checks what grub.cfg would hold, that GRUB's own checker accepts it, and (with grub2-emu, in the build VM)
# that GRUB sets the default row and the timeout the person asked for.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-boot
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
export NISSE_BOOT_PAD="$d/nisse-boot-pad" NISSE_BOOT_DUAL="$d/nisse-boot-dual" NISSE_SECURE_BOOT=0 NISSE_BOOT_TOOL=/nonexistent
export NISSE_ESP="$w/esp" NISSE_ESP_UUID="ABCD-1234" NISSE_DUAL_CONF="$w/dual-boot.conf"
snip() { sh "$d/$1"; }
check() { command -v grub2-script-check >/dev/null 2>&1 && { grub2-script-check "$1" && ok "grub2-script-check accepts $2" || bad "grub2-script-check rejects $2"; }; }

# no Windows: Windows row absent, the menu exactly as before
mkdir -p "$w/esp/EFI/fedora"
snip 20_nisse_windows > "$w/20.none" && [ ! -s "$w/20.none" ] && ok "no Windows: 20_nisse_windows prints nothing" || bad "no Windows: it printed something"
snip 10_nisse_basic | grep -q 'nisse-basic.cfg' && ok "no Windows: Basic Graphics Mode is in the main menu" || bad "no Windows: basic row gone"
snip 30_nisse_firmware | grep -q "Computer Settings" && ok "no Windows: Computer Settings is in the main menu" || bad "no Windows: firmware row gone"
snip 35_nisse_more_ways | grep -q 'if \[ 0 = 1 -o' && ok "no Windows: More Ways holds what it always held" || bad "no Windows: More Ways changed"
snip 35_nisse_more_ways | grep -q '^    if \[ 0 = 1 \]; then$' && ok "no Windows: the extra rows in More Ways are switched off (no second Computer Settings)" || bad "no Windows: the extra rows are not switched off"

# Windows present
mkdir -p "$w/esp/EFI/Microsoft/Boot"; : > "$w/esp/EFI/Microsoft/Boot/bootmgfw.efi"
snip 20_nisse_windows > "$w/20.cfg"
grep -q "menuentry ' *Windows' --unrestricted --id nisse-windows" "$w/20.cfg" && ok "Windows: the row is there" || bad "Windows: no row"
grep -q 'search --no-floppy --fs-uuid --set=nisse_windows_root ABCD-1234' "$w/20.cfg" && grep -q 'chainloader (${nisse_windows_root})/EFI/Microsoft/Boot/bootmgfw.efi' "$w/20.cfg" && ok "Windows: found by the partition's UUID and chainloaded" || bad "Windows: row does not find the partition"
grep -q '^set timeout=5$' "$w/20.cfg" && grep -q 'set default=nisse-windows' "$w/20.cfg" && ok "Windows: starts by itself after 5 seconds (Bert's answer)" || bad "Windows: default or timeout wrong"
check "$w/20.cfg" "the Windows row"
[ -z "$(snip 10_nisse_basic)" ] && [ -z "$(snip 30_nisse_firmware)" ] && ok "Windows: Basic Graphics Mode and Computer Settings leave the main menu" || bad "Windows: they are still in the main menu"
snip 35_nisse_more_ways > "$w/35.cfg"
grep -q 'if \[ 1 = 1 -o' "$w/35.cfg" && grep -q "Computer Settings' \$menuentry_id_option 'uefi-firmware'" "$w/35.cfg" && grep -q 'source ${prefix}/nisse-basic.cfg' "$w/35.cfg" && ok "Windows: More Ways holds Basic Graphics Mode and Computer Settings, and always shows" || bad "Windows: More Ways lacks them"
check "$w/35.cfg" "More Ways to Start beside Windows"
NISSE_SECURE_BOOT=1 snip 20_nisse_windows | grep -q "^menuentry ' \{35\}Windows'" && ok "Secure Boot: the Windows title is padded for GRUB's own font" || bad "Secure Boot padding of Windows"

# the person's choices
printf 'default = nisse\ntimeout = 12\n' > "$w/dual-boot.conf"
snip 20_nisse_windows > "$w/20.nisse"
grep -q '^set timeout=12$' "$w/20.nisse" && ! grep -q 'set default=nisse-windows' "$w/20.nisse" && ok "default=nisse, timeout=12 are honored" || bad "choices not honored"
printf 'default=windows\ntimeout=0\n' > "$w/dual-boot.conf"
snip 20_nisse_windows | grep -q '^set timeout=5$' && ok "a timeout of 0 is refused: the menu would never be seen (5 instead)" || bad "timeout 0 accepted"
printf 'timeout=99999; rm -rf /\n' > "$w/dual-boot.conf"
snip 20_nisse_windows | grep -q '^set timeout=5$' && ok "a timeout that is not a number is refused" || bad "bad timeout accepted"
rm -f "$w/dual-boot.conf"

# a UUID that could add a line to grub.cfg is refused: no row, not a broken menu
NISSE_ESP_UUID='x; echo pwned' snip 20_nisse_windows > "$w/20.bad"; [ ! -s "$w/20.bad" ] && ok "a UUID with odd characters gives no row" || bad "odd UUID accepted"

# GRUB itself: the default and timeout it ends up with
if command -v grub2-emu >/dev/null 2>&1; then
    sed 's/^search .*$/set nisse_windows_root=(hd0,gpt1)/' "$w/20.cfg" > "$w/20.emu"
    out="$(printf '%s\n' "source (host)$w/20.emu" 'echo DEFAULT=[${default}] TIMEOUT=[${timeout}]' halt | (cd "$w" && timeout 30 grub2-emu -d "$w" 2>&1) | tr -d '\r' | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g')"
    grep -q 'DEFAULT=\[nisse-windows\] TIMEOUT=\[5\]' <<< "$out" && ok "GRUB: default=nisse-windows, timeout=5" || bad "GRUB output: $(tail -5 <<< "$out")"
    printf '%s\n' 'set default=nisse-rollback' 'set boot_counter=-1' 'set boot_success=0' 'set nisse_fallback=nisse-rollback' "source (host)$w/20.emu" 'echo DEFAULT=[${default}]' halt > "$w/emu2.in"
    out2="$( (cd "$w" && timeout 30 grub2-emu -d "$w" < "$w/emu2.in" 2>&1) | tr -d '\r' | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g')"
    grep -q 'DEFAULT=\[nisse-rollback\]' <<< "$out2" && ok "GRUB: while a rollback counts down the default stays the rollback entry" || bad "rollback default: $(tail -4 <<< "$out2")"
else echo "skip grub2-emu is not here (run in the build VM)"; fi
LC_ALL=C grep -qP '[^\x00-\x7F]' "$d/20_nisse_windows" "$d/nisse-boot-dual" && bad "not ASCII" || ok "ASCII only"
[ "$fail" -eq 0 ] && { echo "PASS: dual boot"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
