#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901i: the wizard's page card is big enough on the mini PC's 1024 x 600 panel. In the Fedora build VM: its sizing function
# (forks/nisse-setup/src/qml/cardsize.js) passes the QtTest unit tests, and Wizard.qml sizes the card with it (not with upstream's 40% x 70%).
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
runner="$(ls /usr/lib64/qt6/bin/qmltestrunner /usr/bin/qmltestrunner6 2>/dev/null | head -1)"
[ -n "$runner" ] || { echo "FAIL: qmltestrunner is missing (qt6-qtdeclarative-devel)"; exit 1; }
out="$(QT_QPA_PLATFORM=offscreen "$runner" -input forks/nisse-setup/tests/tst_cardsize.qml 2>&1)"
if echo "$out" | grep -q "^Totals: .* 0 failed"; then ok "cardsize.js: $(echo "$out" | grep '^Totals:')"; else bad "cardsize.js tests: $(echo "$out" | grep -E 'FAIL|Totals' | head -5)"; fi
w=forks/nisse-setup/src/qml/Wizard.qml
grep -q 'CardSize.cardWidth(parent.width' "$w" && grep -q 'CardSize.cardHeight(parent.height' "$w" && ok "Wizard.qml sizes the card with cardsize.js" || bad "Wizard.qml does not use cardsize.js"
grep -q 'parent.width \* 0.4\|parent.height \* 0.7' "$w" && bad "upstream's 40% x 70% card size is still in Wizard.qml" || ok "upstream's 40% x 70% is gone"
grep -q 'qml/cardsize.js' forks/nisse-setup/src/CMakeLists.txt && ok "cardsize.js is in the QML module" || bad "cardsize.js is not in CMakeLists.txt"
grep -q 'cardsize.js' forks/nisse-setup/NISSE-PATCHES.md && ok "NISSE-PATCHES.md lists it" || bad "NISSE-PATCHES.md does not list cardsize.js"
[ "$failures" = 0 ] && { echo "PASS: wizard card"; exit 0; } || { echo "$failures failed"; exit 1; }
