#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-930a: packaging/rpm/nisse-swap/nisse-swapfile with fake system commands: a disk swap file on a computer with under 6 GB of memory, never on SD or eMMC, never on live media,
# never when there is no room, and never a failed boot. The real thing against a real swapon is tests/rpm/test_nisse_swap.sh.
set -u
cd "$(dirname "$0")/../.."
script="$PWD/packaging/rpm/nisse-swap/nisse-swapfile"
fail=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=$((fail + 1)); }
[ -f "$script" ] || { echo "FAIL: $script does not exist yet"; exit 1; }

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
bin="$work/bin"; mkdir -p "$bin"; log="$work/calls.log"
# fakes: each logs its call; behaviour comes from env vars the test sets
cat > "$bin/swapon" <<'F'
#!/bin/sh
case "$1" in --noheadings) printf '%s' "$FAKE_SWAPS" ;; *) echo "swapon $*" >> "$FAKE_LOG" ;; esac
F
cat > "$bin/findmnt" <<'F'
#!/bin/sh
case "$*" in *SOURCE*) echo "${FAKE_SOURCE:-/dev/vda2}" ;; *FSTYPE*) echo "${FAKE_FSTYPE:-ext4}" ;; esac
F
cat > "$bin/lsblk" <<'F'
#!/bin/sh
echo "${FAKE_PKNAME:-vda}"
F
cat > "$bin/df" <<'F'
#!/bin/sh
echo "Filesystem 1024-blocks Used Available Capacity Mounted"
echo "x 100 1 ${FAKE_FREE_KB:-104857600} 1% /"
F
for c in btrfs mkswap chmod; do printf '#!/bin/sh\necho "%s $*" >> "$FAKE_LOG"\n' "$c" > "$bin/$c"; done
cat > "$bin/fallocate" <<'F'
#!/bin/sh
echo "fallocate $*" >> "$FAKE_LOG"
[ -n "${FAKE_FALLOCATE_FAILS:-}" ] && exit 1
: > "$3"
F
chmod +x "$bin"/*
run() { # memtotal_kb [env...]
    local kb="$1"; shift
    printf 'MemTotal:       %s kB\n' "$kb" > "$work/meminfo"
    rm -rf "$work/swap"; : > "$log"
    env PATH="$bin:/usr/bin:/bin" FAKE_LOG="$log" FAKE_SWAPS="" NISSE_MEMINFO="$work/meminfo" NISSE_SWAP_DIR="$work/swap" NISSE_CMDLINE="quiet" "$@" sh "$script" > "$work/out.txt" 2>&1
    rc=$?
}
calls() { cat "$log"; }

run 8000000; [ "$rc" = 0 ] && [ -z "$(calls)" ] && ok "8 GB: nothing is done" || bad "8 GB did something: $(calls)"
run 6291456; [ -z "$(calls)" ] && ok "exactly 6 GiB is not under 6 GB: nothing" || bad "6 GiB did something"
run 5900000; calls | grep -q "^swapon -p 10 $work/swap/swapfile" && ok "just under 6 GB gets a swap file (priority 10, under zram's)" || bad "5.9 GB: $(calls)"
run 3932160; c="$(calls)"
{ echo "$c" | grep -q "^fallocate -l 3840M $work/swap/swapfile" && echo "$c" | grep -q "^mkswap" && echo "$c" | grep -q "^swapon -p 10"; } && ok "4 GB: a swap file as big as the memory (3840 MB), made, formatted and switched on" || bad "4 GB: $c"
echo "$c" | grep -q "^chmod 600" && ok "the file is private (600) before it is formatted" || bad "no chmod 600: $c"
run 2000000; calls | grep -q "fallocate -l 1953M" && ok "2 GB: the file is the size of the memory" || bad "2 GB: $(calls)"
run 5900000; calls | grep -q "fallocate -l 4096M" && ok "the file never grows past 4 GB" || bad "cap: $(calls)"

run 3932160 FAKE_FSTYPE=btrfs; c="$(calls)"
{ echo "$c" | grep -q "^btrfs subvolume create $work/swap" && echo "$c" | grep -q "^btrfs filesystem mkswapfile --size 3840m $work/swap/swapfile" && ! echo "$c" | grep -q "^fallocate"; } && ok "btrfs: its own subvolume (no snapshots of it) and btrfs's own mkswapfile (no copy-on-write)" || bad "btrfs: $c"

run 3932160 FAKE_SOURCE=/dev/mmcblk0p2 FAKE_PKNAME=mmcblk0; [ -z "$(calls)" ] && ok "an SD card or eMMC root is left alone (swap wears it out)" || bad "mmc: $(calls)"
grep -qi "sd card or emmc" "$work/out.txt" && ok "and it says why" || bad "no reason said: $(cat "$work/out.txt")"
run 3932160 FAKE_SOURCE=/dev/mmcblk1p3 FAKE_PKNAME=""; [ -z "$(calls)" ] && ok "a partition name that is itself mmcblk is recognised when lsblk says nothing" || bad "mmc partition: $(calls)"
run 3932160 NISSE_CMDLINE="quiet rd.live.image"; [ -z "$(calls)" ] && ok "live media (memory is the disk): nothing" || bad "live: $(calls)"
run 3932160 FAKE_SWAPS="/dev/sda3 partition 4G 0B -2
"; [ -z "$(calls)" ] && ok "a computer that already has a swap partition keeps it: nothing" || bad "partition swap: $(calls)"
run 3932160 FAKE_SWAPS="/dev/zram0 partition 3.8G 0B 100
"; calls | grep -q "^swapon -p 10" && ok "zram does not count as disk swap" || bad "zram counted: $(calls)"
run 3932160 FAKE_FREE_KB=6000000; [ -z "$(calls)" ] && ok "no room (the file plus 4 GB left over): nothing" || bad "no room: $(calls)"
grep -qi "not enough free" "$work/out.txt" && ok "and it says so" || bad "no-room reason missing"

# the file is there from an earlier boot: only switch it on
rm -rf "$work/swap"; mkdir -p "$work/swap"; : > "$work/swap/swapfile"; : > "$log"
printf 'MemTotal: 3932160 kB\n' > "$work/meminfo"
env PATH="$bin:/usr/bin:/bin" FAKE_LOG="$log" FAKE_SWAPS="" NISSE_MEMINFO="$work/meminfo" NISSE_SWAP_DIR="$work/swap" NISSE_CMDLINE="quiet" sh "$script" >/dev/null 2>&1
[ "$(calls)" = "swapon -p 10 $work/swap/swapfile" ] && ok "an earlier boot's file is only switched on again" || bad "second boot: $(calls)"
# it is already on
: > "$log"
env PATH="$bin:/usr/bin:/bin" FAKE_LOG="$log" FAKE_SWAPS="$work/swap/swapfile file 3.8G 0B 10
" NISSE_MEMINFO="$work/meminfo" NISSE_SWAP_DIR="$work/swap" NISSE_CMDLINE="quiet" sh "$script" >/dev/null 2>&1
[ -z "$(calls)" ] && ok "already on: nothing" || bad "already on: $(calls)"

# a failure never stops the boot and leaves no half-made file behind
run 3932160 FAKE_FALLOCATE_FAILS=1; [ "$rc" = 0 ] && ok "a failure still exits 0" || bad "failure exit $rc"
[ ! -e "$work/swap/swapfile" ] && ok "and the half-made file is removed" || bad "half-made file left"
! calls | grep -q "^swapon" && ok "and nothing is switched on" || bad "swapon after a failure"

[ "$fail" -eq 0 ] && { echo "PASS: swapfile"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
