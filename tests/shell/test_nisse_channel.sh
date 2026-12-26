#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-705: nisse-channel switches which channel a machine follows (/etc/nisse/channel) and which of the two nisse repo files is
# enabled; --base points the channel at another address (a local test repo). A repo still at the placeholder host is never
# enabled (dnf would fail on every run). Runs anywhere with bash, against a pretend root.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

root="$(mktemp -d)"; trap 'rm -rf "$root"' EXIT
mkdir -p "$root/etc/nisse" "$root/etc/yum.repos.d"
cp packaging/rpm/nisse-release/channel "$root/etc/nisse/channel"
cp packaging/rpm/nisse-release/nisse-stable.repo packaging/rpm/nisse-release/nisse-daily.repo "$root/etc/yum.repos.d/"
ch() { NISSE_ROOT="$root" bash packaging/rpm/nisse-release/nisse-channel "$@"; }
enabled() { sed -n 's/^enabled=//p' "$root/etc/yum.repos.d/nisse-$1.repo"; }
base() { sed -n 's/^baseurl=//p' "$root/etc/yum.repos.d/nisse-$1.repo"; }

# until there is a first stable release, an image is a test build and follows daily (N-904b); daily's repo is on and has a real address, stable's does not yet
[ "$(ch get)" = daily ] && [ "$(enabled daily)" = 1 ] && [ "$(enabled stable)" = 0 ] && ok "a new machine follows daily" || bad "get: $(ch get)"

ch set stable >/dev/null 2>&1
[ "$(ch get)" = stable ] && ok "set stable writes the channel" || bad "after set stable: $(ch get)"
[ "$(enabled daily)" = 0 ] && [ "$(enabled stable)" = 0 ] && ok "a repo still at the placeholder host stays off" || bad "placeholder enabled: daily=$(enabled daily) stable=$(enabled stable)"

ch set daily --base file:///srv/nisse-test >/dev/null
[ "$(base daily)" = 'file:///srv/nisse-test/daily/$basearch' ] && ok "--base points the channel at another address" || bad "base: $(base daily)"
[ "$(enabled daily)" = 1 ] && [ "$(enabled stable)" = 0 ] && ok "the followed channel's repo is on, the other off" || bad "enabled: daily=$(enabled daily) stable=$(enabled stable)"

ch set stable --base https://repo.example.org/nisse >/dev/null
[ "$(enabled stable)" = 1 ] && [ "$(enabled daily)" = 0 ] && [ "$(ch get)" = stable ] && ok "back to stable switches the repos over" || bad "stable: stable=$(enabled stable) daily=$(enabled daily)"

out="$(ch set nightly 2>&1)"; rc=$?
[ "$rc" = 2 ] && [ "$(ch get)" = stable ] && ok "an unknown channel is refused and nothing changes" || bad "nightly: rc=$rc $out"
out="$(ch set daily --base 'http://x;rm' 2>&1)"; rc=$?
[ "$rc" = 2 ] && ok "a base that is not a plain address is refused" || bad "bad base: rc=$rc"

[ "$failures" = 0 ] && { echo "PASS: nisse-channel"; exit 0; }
echo "FAIL: nisse-channel ($failures)"
exit 1
