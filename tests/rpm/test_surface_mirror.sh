#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-910: tools/rpm/mirror-surface.sh copies the linux-surface packages (kernel, iptsd, libwacom, the secure boot helper) for this Fedora release into
# a local repo, after checking each package against the linux-surface signing key that is kept in the repo (pinned by fingerprint). Run in the Fedora
# build VM (needs dnf, rpm, createrepo_c, gpg and network access to pkg.surfacelinux.com; with no network the network checks are skipped, said out loud).
set -u
cd "$(dirname "$0")/../.."
root="$PWD"
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
mirror="$root/tools/rpm/mirror-surface.sh"
[ -x "$mirror" ] || { echo "FAIL no executable $mirror"; exit 1; }
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT

# 1. the pinned key is the one the script says it is
fpr="$(gpg --show-keys --with-colons "$root/tools/rpm/surface.asc" 2>/dev/null | awk -F: '/^fpr/ {print $10; exit}')"
[ "$fpr" = "87DEFA4AB94A99A4C8C3112556C464BAAC421453" ] && ok "the kept key has the pinned fingerprint" || bad "the kept key is $fpr"

# 2. a key that is not the pinned one is refused, before anything is downloaded
export GNUPGHOME="$w/gnupg"; mkdir -m 700 "$GNUPGHOME"
gpg --batch --quiet --passphrase '' --quick-generate-key "other <o@nisse.invalid>" rsa3072 sign never 2>/dev/null
gpg --batch --armor --export other > "$w/other.asc" 2>/dev/null
out="$(NISSE_SURFACE_KEY="$w/other.asc" NISSE_SURFACE_OUT="$w/refused" "$mirror" fetch 2>&1)"; rc=$?
if [ "$rc" -ne 0 ] && echo "$out" | grep -qi "fingerprint"; then ok "a key with another fingerprint is refused"; else bad "another key was accepted: rc=$rc $out"; fi
[ ! -d "$w/refused" ] && ok "nothing was written for the refused key" || bad "output made for a refused key"

# 3. the real fetch of two small packages, verified, with repository metadata
if curl -fsS -m 15 -o /dev/null https://pkg.surfacelinux.com/fedora/linux-surface.repo 2>/dev/null; then
    export NISSE_SURFACE_PKGS="surface-secureboot libwacom-surface-utils"
    export NISSE_SURFACE_OUT="$w/out"
    if "$mirror" fetch > "$w/fetch.log" 2>&1; then ok "fetch of two packages worked"; else bad "fetch failed: $(tail -3 "$w/fetch.log")"; fi
    n="$(find "$w/out" -name '*.rpm' | wc -l)"
    [ "$n" -eq 2 ] && ok "both packages are in the mirror" || bad "$n packages in the mirror"
    [ -f "$w/out/repodata/repomd.xml" ] && ok "the mirror has repository metadata" || bad "no repodata"
    "$mirror" verify "$w/out" > "$w/verify.log" 2>&1 && ok "verify passes on the mirror" || bad "verify failed: $(tail -2 "$w/verify.log")"
    # 4. a tampered package fails verification
    rpm="$(find "$w/out" -name '*.rpm' | head -1)"
    cp -r "$w/out" "$w/tampered"; t="$(find "$w/tampered" -name '*.rpm' | head -1)"
    size="$(stat -c %s "$t")"
    printf 'x' | dd of="$t" bs=1 seek=$((size - 100)) conv=notrunc 2>/dev/null   # inside the package's payload
    if "$mirror" verify "$w/tampered" > "$w/tamper.log" 2>&1; then bad "a tampered package passed verify"; else ok "a tampered package fails verify"; fi
    # 5. a listing shows what the kernel set is, without downloading it
    out="$(NISSE_SURFACE_PKGS="kernel-surface-core iptsd" "$mirror" list 2>&1)"
    echo "$out" | grep -q "kernel-surface-core" && echo "$out" | grep -q "iptsd" && ok "list names the kernel and iptsd" || bad "list: $out"
else
    echo "skip the network checks: pkg.surfacelinux.com is not reachable from here"
fi

[ "$fail" -eq 0 ] && { echo "PASS: surface mirror"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
