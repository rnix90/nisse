#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901d: the cut-short-start counter of 07_nisse_graphics, run by GRUB itself (grub2-emu, GRUB 2.12) against a real grubenv.
# In the Fedora build VM (needs grub2-emu, grub2-tools): bash tests/e2e/test_graphics_counter.sh
# Each "start" is one run of the snippet's output, as GRUB runs grub.cfg at every start; "good" is the system calling
# `nisse-boot gfx good` (nisse-gfx-good.service) with the same grubenv. The rule: a start that is never called good, followed by
# another start, is cut short; two cut-short starts in a row turn basic graphics (nomodeset) on for the third.
set -u
cd "$(dirname "$0")/../.."
export NISSE_BOOT_PAD="$PWD/packaging/rpm/nisse-boot/nisse-boot-pad"   # nisse-boot reads the padding helper (N-901m); the repo copy stands in for the installed one
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
command -v grub2-emu >/dev/null || { echo "FAIL: grub2-emu is missing (dnf install grub2-emu)"; exit 1; }

snippet="packaging/rpm/nisse-boot/07_nisse_graphics"
[ -f "$snippet" ] || { echo "FAIL: $snippet does not exist"; exit 1; }
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cp "$snippet" "$work/snippet.sh"
sh "$work/snippet.sh" > "$work/snippet.cfg" || { echo "FAIL: the snippet does not run"; exit 1; }
if command -v grub2-script-check >/dev/null; then
    grub2-script-check "$work/snippet.cfg" && ok "the snippet's output passes grub2-script-check" || bad "grub2-script-check rejects the snippet"
fi

# a wrapper that points the tool's grub2-editenv at the test's grubenv
printf '#!/bin/sh\nexec grub2-editenv "%s/grubenv" "$@"\n' "$work" > "$work/editenv"
# grub2-editenv takes FILENAME COMMAND, and nisse-boot passes "- set ..."; map the leading "-" away
printf '#!/bin/sh\n[ "$1" = "-" ] && shift\nexec grub2-editenv "%s/grubenv" "$@"\n' "$work" > "$work/editenv"
chmod +x "$work/editenv"
grub2-editenv "$work/grubenv" create

# grub2-emu cannot save_env through its host file system ("sparse file not allowed"; load_env works), so the one save_env line of the snippet
# is swapped for a function that prints the variables, and they are written with grub2-editenv. Every other line runs as GRUB runs it.
grep -c '^save_env nisse_started nisse_cut nisse_gfx_mode nisse_gfx_why$' "$work/snippet.cfg" | grep -qx 1 || { echo "FAIL: the snippet has no single save_env line of the expected shape"; exit 1; }
sed 's/^save_env .*$/nisse_test_save/' "$work/snippet.cfg" > "$work/snippet-test.cfg"
start() { # one start; prints the value of nisse_gfx the kernel rows would see
    out="$(printf '%s\n' \
        'function nisse_test_save {' \
        '  echo "ENV nisse_started=${nisse_started}"; echo "ENV nisse_cut=${nisse_cut}"; echo "ENV nisse_gfx_mode=${nisse_gfx_mode}"; echo "ENV nisse_gfx_why=${nisse_gfx_why}"' \
        '}' \
        "load_env --file (host)$work/grubenv" \
        "source (host)$work/snippet-test.cfg" \
        'echo GFX=[${nisse_gfx}]' \
        halt |
        timeout 30 grub2-emu -d "$work" 2>&1 | tr -d '\r' | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g')"
    gfx="$(printf '%s\n' "$out" | sed -n 's/.*GFX=\[\(.*\)\].*/\1/p' | tail -1)"
    printf '%s\n' "$out" | sed -n 's/^ENV \(nisse_[a-z_]*=.*\)$/\1/p' | while IFS= read -r kv; do grub2-editenv "$work/grubenv" set "$kv"; done
}
good() { NISSE_GRUB_EDITENV="$work/editenv" NISSE_BOOT_DIR="$work" sh packaging/rpm/nisse-boot/nisse-boot gfx good; }
nisse() { NISSE_GRUB_EDITENV="$work/editenv" NISSE_BOOT_DIR="$work" sh packaging/rpm/nisse-boot/nisse-boot "$@"; }
env_is() { [ "$(grub2-editenv "$work/grubenv" list | sed -n "s/^$1=//p")" = "$2" ]; }
show() { grub2-editenv "$work/grubenv" list | tr '\n' ' '; }

start
[ -z "$gfx" ] && env_is nisse_started 1 && ok "first start: normal graphics, started=1 ($(show))" || bad "first start: gfx=[$gfx] env: $(show) out: $out"
start
[ -z "$gfx" ] && env_is nisse_cut 1 && ok "second start with the first never called good: one cut-short start, still normal" || bad "second start: gfx=[$gfx] env: $(show)"
start
[ "$gfx" = nomodeset ] && env_is nisse_cut 2 && env_is nisse_gfx_mode basic && env_is nisse_gfx_why cutshort && ok "third start: two cut-short starts in a row, basic graphics (nomodeset), why recorded" || bad "third start: gfx=[$gfx] env: $(show)"
good
env_is nisse_started 0 && env_is nisse_cut 0 && env_is nisse_gfx_mode basic && ok "the system calls the start good: the count clears, the mode stays basic" || bad "after good: $(show)"
start
[ "$gfx" = nomodeset ] && env_is nisse_cut 0 && ok "the next start stays basic (it is on until switched back), the count is 0" || bad "after good, next start: gfx=[$gfx] env: $(show)"
nisse gfx normal
start
[ -z "$gfx" ] && env_is nisse_gfx_mode normal && ok "gfx normal: the next start is normal graphics again" || bad "after normal: gfx=[$gfx] env: $(show)"
# good between starts keeps the count from growing
good; start; good; start; good; start
[ -z "$gfx" ] && env_is nisse_cut 0 && ok "starts that are each called good never count" || bad "good starts: gfx=[$gfx] env: $(show)"
# one cut-short start, then a good one: the count starts again
good; start; start
env_is nisse_cut 1 || bad "setup for the reset: $(show)"
good; start; start
[ -z "$gfx" ] && env_is nisse_cut 1 && ok "a good start between cut-short ones resets the count (one, not two)" || bad "reset: gfx=[$gfx] env: $(show)"
# a third cut-short start while already basic keeps it basic and does not run away
good; nisse gfx basic; start; start; start; start
[ "$gfx" = nomodeset ] && env_is nisse_cut 2 && ok "many cut-short starts in basic mode: the count stays at 2, the mode stays basic" || bad "stays basic: gfx=[$gfx] env: $(show)"

[ "$failures" = 0 ] && { echo "PASS: the graphics counter"; exit 0; } || { echo "$failures failed"; exit 1; }
