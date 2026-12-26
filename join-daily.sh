#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Points an installed nisse at the daily channel, the test builds. For a computer whose image is from before 2026-12-26 and so knows no address to update from; newer ones do.
#   curl -fsSL https://rnix90.github.io/nisse/join-daily.sh | sudo sh
# It trusts one key, by the fingerprint below, and takes only nisse's release package with it; that package holds the address and the key for good.
set -eu
site="${NISSE_SITE:-https://rnix90.github.io/nisse}"
want="7C3849B6154999F2BF17A84BB7F3795FD09F4655"
say() { echo "join-daily: $*"; }
[ "$(id -u)" = 0 ] || { say "run it with sudo."; exit 1; }
grep -q '^ID=nisse$' /etc/os-release || { say "this computer does not run nisse."; exit 1; }
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
curl -fsSL "$site/RPM-GPG-KEY-nisse-daily" -o "$tmp/key"
got="$(GNUPGHOME="$tmp" gpg --batch --show-keys --with-colons "$tmp/key" 2>/dev/null | awk -F: '/^fpr/ {print $10; exit}')"
[ "$got" = "$want" ] || { say "the key at $site is not nisse's. Nothing was changed."; exit 1; }
dnf -y --repofrompath="nisse-join,$site/daily/$(uname -m)" --setopt=nisse-join.gpgcheck=1 --setopt=nisse-join.repo_gpgcheck=1 --setopt="nisse-join.gpgkey=file://$tmp/key" \
    --repo=nisse-join upgrade nisse-release nisse-release-common
nisse-channel set daily >/dev/null
say "this computer now follows the daily channel."
say "to update now and restart: sudo nisse-apply-updates run --reboot"
