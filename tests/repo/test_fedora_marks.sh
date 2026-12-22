#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-902: nisse against Fedora's trademark rules (docs/fedora-trademark-rules.md, docs/remix-compliance.md). The rules: modified Fedora must carry a prominent notice that
# it is not provided or supported by the Fedora Project and where the official materials are (3.2), must say it contains modified Fedora Materials (3.3), and must not
# call itself "Fedora-based" or "a Fedora ..." (the Fedora mark used for a derived work, 3.3). Static; run anywhere.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

tr "\n" " " < README.md | grep -qi "not provided or supported by the Fedora Project" && ok "the README says nisse is not provided or supported by the Fedora Project" || bad "the README lacks the not-provided-or-supported notice"
grep -q "https://fedoraproject.org/" README.md && ok "the README links to the official Fedora site" || bad "the README does not link to https://fedoraproject.org/"
tr "\n" " " < README.md | grep -qi "modified Fedora Materials" && ok "the README says nisse contains modified Fedora Materials" || bad "the README does not say it contains modified Fedora Materials"
grep -qi "Red Hat, Inc" README.md && ok "the README carries the trademark attribution" || bad "no trademark attribution line in the README"
# no description of nisse as a Fedora product or derivative by the mark
for f in README.md build/kiwi/Nisse.kiwi packaging/rpm/nisse-release/nisse-release.spec; do
    if grep -n -i -E "fedora-based|fedora based|a branded fedora|based on fedora|built on fedora" "$f" | grep -v "^[0-9]*:#" | grep -q .; then
        bad "$f calls nisse Fedora-based: $(grep -n -i -E 'fedora-based|fedora based|a branded fedora|based on fedora|built on fedora' "$f" | head -1)"
    else
        ok "$f does not call nisse Fedora-based"
    fi
done
# no shipped desktop entry or panel string names a Fedora mark as a nisse thing
if git grep -n -I -E "^Name(\[[a-z_]+\])?=.*Fedora" -- packaging panel 2>/dev/null | grep -q .; then bad "a desktop entry names Fedora: $(git grep -n -I -E '^Name(\[[a-z_]+\])?=.*Fedora' -- packaging panel | head -1)"; else ok "no desktop entry of nisse's is named Fedora"; fi
if git grep -n -I -i "fedora" -- 'panel/qml' 'panel/src' 2>/dev/null | grep -q .; then bad "the panel names Fedora: $(git grep -n -I -i fedora -- panel/qml panel/src | head -1)"; else ok "the panel names no Fedora mark"; fi
# N-902a: the notice is on a screen a person sees (the welcome tour's about page), and the tour does not call nisse a Fedora product
tr "\n" " " < welcome/qml/tour.js | grep -q "not provided or supported by the Fedora Project" && grep -q "https://fedoraproject.org/" welcome/qml/tour.js && grep -q "Red Hat, Inc" welcome/qml/tour.js && ok "the welcome tour carries the notice, the link and the attribution" || bad "the welcome tour lacks the Fedora notice"
grep -n -i -E "Fedora Linux|fedora-based|based on fedora" welcome/qml/tour.js | grep -q . && bad "the welcome tour calls nisse a Fedora product" || ok "the welcome tour does not call nisse a Fedora product"
# the shipped notice file and the tour say the same words; the spec ships the file
for w in "modified Fedora Materials" "not provided or supported by the Fedora Project" "https://fedoraproject.org/" "Red Hat, Inc"; do
    tr "\n" " " < packaging/rpm/nisse-release/FEDORA-NOTICE | grep -qF "$w" && ok "FEDORA-NOTICE has: $w" || bad "FEDORA-NOTICE lacks: $w"
done
grep -q "FEDORA-NOTICE" packaging/rpm/nisse-release/nisse-release.spec && ok "the nisse-release spec ships FEDORA-NOTICE" || bad "the nisse-release spec does not ship FEDORA-NOTICE"
[ -f docs/fedora-trademark-rules.md ] && ok "the rules reference is in the repo" || bad "docs/fedora-trademark-rules.md is missing"
[ "$fail" -eq 0 ] && { echo "PASS: fedora marks"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
