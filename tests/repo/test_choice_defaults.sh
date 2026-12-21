#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901j (Bert, 2026-12-21): the first-boot yes/no questions start On, except Trustworthy Network, and no development board is ticked by
# default. Reasons recorded in docs/install-choices.md: SSH and Sunshine listen only on the networks the person marked trustworthy, SSH
# takes a key and never a password, and the screen control needs SSH, so On is the safe place for them to start.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

want_default() { # file, the exact default line
    if grep -Fqx "default = $2" "$1"; then ok "$(basename "$1") has default = $2"; else bad "$(basename "$1") does not have default = $2 (has: $(grep -m1 '^default' "$1"))"; fi
}
want_default packaging/rpm/nisse-streaming/choice-sunshine.toml true
want_default packaging/rpm/nisse-ssh/choice-ssh.toml true
want_default packaging/rpm/nisse-screen/choice-screen-remote.toml true
want_default packaging/rpm/nisse-streaming/choice-trusted-network.toml false
want_default packaging/rpm/nisse-extras/choice-boards.toml '[]'

# the words must agree with the default: nothing says "off unless you turn it on here" or "Off by default" any more
for f in packaging/rpm/nisse-streaming/choice-sunshine.toml packaging/rpm/nisse-ssh/choice-ssh.toml packaging/rpm/nisse-screen/choice-screen-remote.toml; do
    if grep -q -i -e 'off unless you turn it on' -e 'off by default' "$f"; then bad "$(basename "$f") still says it is off by default"; else ok "$(basename "$f") does not say it is off by default"; fi
done
if grep -q -i 'ESP32 ticked by default' packaging/rpm/nisse-extras/choice-boards.toml; then bad "choice-boards.toml still says ESP32 is ticked by default"; else ok "choice-boards.toml does not say a board is ticked by default"; fi

# every description is a closed sentence or more (rule 13) and ASCII
for f in packaging/rpm/nisse-streaming/choice-sunshine.toml packaging/rpm/nisse-ssh/choice-ssh.toml packaging/rpm/nisse-screen/choice-screen-remote.toml packaging/rpm/nisse-extras/choice-boards.toml; do
    d="$(grep -m1 '^description' "$f")"
    case "$d" in *'."') ok "$(basename "$f") description ends with a full stop";; *) bad "$(basename "$f") description does not end with a full stop";; esac
    if LC_ALL=C grep -q '[^ -~	]' "$f"; then bad "$(basename "$f") has non-ASCII"; else ok "$(basename "$f") is ASCII"; fi
done

echo
[ "$failures" = 0 ] && echo "PASS: choice defaults" || { echo "$failures failed"; exit 1; }
