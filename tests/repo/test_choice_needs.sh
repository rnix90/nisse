#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901k: an option's `needs` names the item of the options catalog (packaging/rpm/nisse-extras/extras.d/items) it installs, so the Options page
# ticks it. Every `needs` must name a real item, and the Web Browser's Firefox and Google Chrome must carry theirs. No VM needed.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
items=packaging/rpm/nisse-extras/extras.d/items
ids="$(sed -n 's/^id = "\(.*\)"$/\1/p' "$items"/*.toml)"
count=0
for f in packaging/rpm/*/choice-*.toml; do
    while IFS= read -r need; do
        count=$((count + 1))
        printf '%s\n' "$ids" | grep -qx "$need" && ok "$f: needs \"$need\", an item of the catalog" || bad "$f: needs \"$need\", which is not an item of the catalog"
    done < <(sed -n 's/^needs = "\(.*\)"$/\1/p' "$f")
done
[ "$count" -ge 2 ] && ok "$count option(s) name what they need" || bad "only $count option(s) name what they need (the browser's firefox and chrome)"
b=packaging/rpm/nisse-extras/choice-browser.toml
for pair in firefox:firefox chrome:chrome; do
    v="${pair%%:*}"; n="${pair##*:}"
    awk -v v="$v" -v n="$n" '/^\[\[options\]\]/{o=0} $0=="value = \"" v "\""{o=1} o && $0=="needs = \"" n "\""{f=1} END{exit !f}' "$b" && ok "the browser's $v option needs $n" || bad "the browser's $v option does not say it needs $n"
done
awk '/^\[\[options\]\]/{o=0} $0=="value = \"chromium\""{o=1} o && /^needs/{f=1} END{exit f}' "$b" && ok "Chromium (on the image) needs nothing" || bad "Chromium is on the image and must need nothing"
LC_ALL=C grep -q '[^ -~]' "$b" && bad "non-ASCII in the browser manifest" || ok "the browser manifest is ASCII"
[ "$failures" = 0 ] && { echo "PASS: option needs"; exit 0; } || { echo "$failures failed"; exit 1; }
