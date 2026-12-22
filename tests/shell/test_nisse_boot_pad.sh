#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901m: the shared padding helper of the installed boot menu. With Secure Boot on, GRUB refuses the theme's fonts and draws the menu in its own
# 8 px font, so a title needs different padding to stay centered; the helper picks the count by the machine's Secure Boot state.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
lib=packaging/rpm/nisse-boot/nisse-boot-pad
[ -f "$lib" ] || { echo "FAIL no $lib"; exit 1; }
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
EFI=8be4df61-93ca-11d2-aa0d-00e098032b8c

pad() { ( . "$lib"; nisse_pad_count "$@" ); }
sb() { ( . "$lib"; nisse_secure_boot && echo on || echo off ); }

# the state: an override for tests, else the firmware variable (4 attribute bytes, then 1 for on)
[ "$(NISSE_SECURE_BOOT=1 sb)" = on ] && [ "$(NISSE_SECURE_BOOT=0 sb)" = off ] && ok "NISSE_SECURE_BOOT forces the state" || bad "the override does not work"
mkdir -p "$w/on" "$w/off" "$w/none"
printf '\007\000\000\000\001' > "$w/on/SecureBoot-$EFI"
printf '\007\000\000\000\000' > "$w/off/SecureBoot-$EFI"
[ "$(NISSE_EFIVARS="$w/on" sb)" = on ] && ok "the firmware variable says Secure Boot is on" || bad "on not read: $(NISSE_EFIVARS="$w/on" sb)"
[ "$(NISSE_EFIVARS="$w/off" sb)" = off ] && ok "the firmware variable says Secure Boot is off" || bad "off not read"
[ "$(NISSE_EFIVARS="$w/none" sb)" = off ] && ok "no firmware variable (BIOS, or a machine without it) counts as off" || bad "none not off"

# off: the Nunito count the caller gives; on: half the free room in 8 px characters, the same number as tools/art/grub_theme.py
[ "$(NISSE_SECURE_BOOT=0 pad 'Computer Settings' 27)" = 27 ] && ok "Secure Boot off: the caller's Nunito count" || bad "off count"
titles=("nisse" "Computer Settings" "More Ways to Start" "Start from Earlier Snapshots" "Go Back to the Last Good Version" "Check This Media and Start nisse" "Basic Graphics Mode" "Install nisse" "Start nisse with a Serial Console")
for t in "${titles[@]}"; do
    want="$(python -c "import sys; sys.path.insert(0, 'tools/art'); import grub_theme; print(grub_theme.fallback_pad_count(sys.argv[1]))" "$t")"
    got="$(NISSE_SECURE_BOOT=1 pad "$t" 99)"
    [ "$got" = "$want" ] && ok "Secure Boot on: '$t' gets $got spaces, as the model says" || bad "'$t': helper $got, model $want"
done
[ "$(NISSE_SECURE_BOOT=1 pad "$(printf 'x%.0s' $(seq 1 120))" 5)" = 0 ] && ok "a title wider than the row gets no padding, not a negative count" || bad "a long title"

# the spaces
[ "$( . "$lib"; nisse_spaces 3 )" = "   " ] && [ -z "$( . "$lib"; nisse_spaces 0 )" ] && ok "nisse_spaces prints that many spaces" || bad "nisse_spaces"
LC_ALL=C grep -qP '[^\x00-\x7F]' "$lib" && bad "$lib is not ASCII" || ok "ASCII only"

echo
[ "$failures" = 0 ] && echo "PASS: the boot menu padding helper" || { echo "$failures failed"; exit 1; }
