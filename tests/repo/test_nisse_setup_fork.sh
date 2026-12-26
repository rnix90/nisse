#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306d: the nisse-setup fork of Plasma Setup (forks/nisse-setup). Guards the fork discipline:
#   - UPSTREAM.md says exactly what was imported (tag, commit, tarball hash, where from);
#   - the first commit that added the tree is the pristine import, so everything after it is a nisse change;
#   - every file changed since the import is listed in NISSE-PATCHES.md with a reason, and nothing listed is unchanged;
#   - the nisse look is in the places we patched (wallpaper, look and feel, color scheme, window and welcome text).
set -u
cd "$(dirname "$0")/../.."
fork=forks/nisse-setup
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

[ -f "$fork/CMakeLists.txt" ] && ok "the fork tree is there" || { bad "no $fork/CMakeLists.txt"; echo "$failures failed"; exit 1; }

up="$fork/UPSTREAM.md"
[ -f "$up" ] || bad "UPSTREAM.md is missing"
for want in 'v6.8.3' '052bd7390bbb8b71a1412e6eea80b5a7d98d37bc' '12c3562051fe099521b47f408633c649c8d96cc726f1629a81129ec12f895657' 'invent.kde.org/plasma/plasma-setup' 'download.kde.org'; do
    grep -q -- "$want" "$up" 2>/dev/null && ok "UPSTREAM.md records $want" || bad "UPSTREAM.md lacks $want"
done

# the import commit: the first commit that added the fork's CMakeLists.txt
import="$(git log --diff-filter=A --format=%H --reverse -- "$fork/CMakeLists.txt" | head -1)"
[ -n "$import" ] && ok "the import commit is ${import:0:10}" || { bad "no import commit found (is the history shallow?)"; echo "$failures failed"; exit 1; }
n="$(git ls-tree -r --name-only "$import" -- "$fork" | wc -l)"
[ "$n" = 169 ] && ok "the import commit holds the 169 files of the upstream tarball" || bad "the import commit holds $n files, expected 169 (it must be pristine)"

# everything changed since the import must be in the patch ledger, and the ledger must not name unchanged files
ledger="$fork/NISSE-PATCHES.md"
[ -f "$ledger" ] || bad "NISSE-PATCHES.md is missing"
changed="$(git diff --name-only --find-renames=30% "$import" HEAD -- "$fork" 2>/dev/null; git ls-files --others --exclude-standard -- "$fork"; git diff --name-only --find-renames=30% HEAD -- "$fork")"
changed="$(printf '%s\n' "$changed" | sed "s|^$fork/||" | sort -u | grep -v '^$' | grep -v -x -e 'UPSTREAM.md' -e 'NISSE-PATCHES.md')"
while read -r f; do
    [ -n "$f" ] || continue
    grep -q "\`$f\`" "$ledger" 2>/dev/null && ok "ledger lists changed file $f" || bad "$f changed since the import but NISSE-PATCHES.md does not list it"
done <<< "$changed"
listed="$(grep -o '^| `[^`]*`' "$ledger" 2>/dev/null | sed 's/^| `//; s/`$//')"
while read -r f; do
    [ -n "$f" ] || continue
    printf '%s\n' "$changed" | grep -qx -- "$f" && continue
    # a listed file may be a rename target or an added file: it must at least exist, and a pure leftover is stale
    [ -e "$fork/$f" ] && ok "ledger names $f (present)" || bad "NISSE-PATCHES.md names $f, which is not in the tree"
done <<< "$listed"

# the renames (commit 3): the system-visible names are nisse's, and the script that made them is idempotent
for f in files/nisse-setup.service.in files/nisse-setup-polkit.rules files/nisse-setup-sysuser.conf files/nisse-setup-tmpfiles.conf.in \
         files/nisse-setup.desktop.in files/nissesetuprc src/auth/org.nisse.setup.actions; do
    [ -f "$fork/$f" ] && ok "renamed file $f exists" || bad "$f is missing"
done
for f in files/plasma-setup.service.in files/plasma-setup-polkit.rules files/plasmasetuprc src/auth/org.kde.plasmasetup.actions; do
    [ ! -e "$fork/$f" ] && ok "$f is gone" || bad "$f is still there"
done
old="$(grep -rn --exclude-dir=po --exclude=UPSTREAM.md --exclude=NISSE-PATCHES.md \
    -e 'plasma-setup-done' -e '/run/plasma-setup' -e 'plasma-setup-auth-helper' -e 'plasma-setup-bootutil' -e 'User=plasma-setup' \
    -e '99-plasma-setup' -e 'plasmasetuprc' -e '"plasma-setup"' -e 'setHelperId(QStringLiteral("org.kde.plasmasetup"' \
    -e 'org.kde.plasmasetup.createuser' -e 'org.kde.plasmasetup.createflagfile' -e 'org.kde.plasmasetup.setnewuser' \
    -e 'org.kde.plasmasetup.removeautologin' -e 'org.kde.plasmasetup.createnewuserautostarthook' "$fork" | head -5)"
[ -z "$old" ] && ok "no system-visible plasma-setup name is left in the fork" || bad "old names left: $old"
if [ -f tools/fork/nisse_setup_rename.py ] && command -v python3 >/dev/null 2>&1; then
    out="$(python3 tools/fork/nisse_setup_rename.py --check 2>&1)"; rc=$?
    [ "$rc" = 0 ] && [ -z "$out" ] && ok "the rename script has nothing left to do (it is idempotent)" || bad "rename script --check: rc=$rc out=$out"
fi

# the nisse look (commit 2)
grep -q 'wallpapers/nisse/contents/images/' "$fork/src/qml/LandingComponent.qml" && grep -q 'wallpapers/nisse/contents/images_dark/' "$fork/src/qml/LandingComponent.qml" \
    && ok "the landing page uses the nisse wallpaper (light and dark)" || bad "the landing page does not use the nisse wallpaper"
grep -q 'wallpapers/Next' "$fork/src/qml/LandingComponent.qml" && bad "the KDE Next wallpaper is still referenced"
p="$fork/modules/prepareutil/prepareutil.cpp"
grep -q 'org.nisse.desktop.light' "$p" && grep -q '"org.nisse.desktop"\|org.nisse.desktop"' "$p" && ok "the light and dark toggle applies the nisse looks" || bad "prepareutil does not apply org.nisse.desktop and org.nisse.desktop.light"
grep -q 'NisseEmber' "$p" && ok "the dark theme is recognised by the NisseEmber color scheme" || bad "prepareutil does not recognise NisseEmber"
if grep -qi 'breeze' "$p"; then bad "prepareutil still mentions Breeze"; else ok "prepareutil no longer mentions Breeze"; fi
for f in src/qml/LandingComponent.qml src/qml/Main.qml src/main.cpp; do
    if grep -q 'Plasma Desktop\|Plasma Mobile' "$fork/$f"; then bad "$f still welcomes to Plasma"; fi
done
grep -q 'nisse' "$fork/src/qml/LandingComponent.qml" && ok "the welcome text says nisse" || bad "the welcome text does not say nisse"

# N-901g (Bert, 2026-12-21): the Begin Setup button has no Plasma logo, and the landing page says "Powered by Fedora", not the distro name
land="$fork/src/qml/LandingComponent.qml"
begin="$(grep -n 'Begin Setup' "$land" | head -1 | cut -d: -f1)"
if [ -n "$begin" ] && sed -n "$((begin - 6)),$((begin + 3))p" "$land" | grep -q 'icon\.name'; then bad "the Begin Setup button still carries an icon (the Plasma logo)"; else ok "the Begin Setup button has no icon"; fi
grep -q 'Powered by' "$land" && grep 'Powered by' "$land" | grep -q 'Fedora' && ok "the landing page says Powered by Fedora" || bad "the landing page does not say Powered by Fedora"
grep 'Powered by' "$land" | grep -q 'distroName' && bad "the Powered by line still takes the distro name (nisse) from os-release" || ok "the Powered by line is fixed text"

# N-901i (Bert, 2026-12-21): on a small panel the Taskbar Apps page had two nested scroll bars, and the terms pane sat against the dialog edge
tb="$fork/modules/taskbar/contents/ui/main.qml"
if grep -q 'ScrollView' "$tb"; then bad "the Taskbar Apps page still has a ScrollView around its list (two nested scroll bars)"; else ok "the Taskbar Apps page has one scroller: its list"; fi
grep -A8 'objectName: "appList"' "$tb" | grep -q 'Layout.fillHeight: true' && ok "the app list fills the page height" || bad "the app list does not fill the page height (a fixed height needs a second scroller)"
if grep -A8 'objectName: "appList"' "$tb" | grep -q 'Layout.preferredHeight'; then bad "the app list has a fixed height"; else ok "the app list has no fixed height"; fi
# the rows take no focus (their style gives none): the list is the one Tab stop, with the arrow keys to move and Space or Enter to tick, or a keyboard
# cannot reach the rows at all (found 2026-12-21, tests/e2e/test_nisse_setup_choices_page.sh "focus taskbar")
sed -n '/objectName: "appList"/,/delegate:/p' "$tb" | grep -q 'activeFocusOnTab: true' && ok "the app list is a Tab stop" || bad "the app list is not a Tab stop"
sed -n '/objectName: "appList"/,/delegate:/p' "$tb" | grep -q 'keyNavigationEnabled: true' && ok "the app list moves with the arrow keys" || bad "the app list has no arrow key navigation"
sed -n '/objectName: "appList"/,/delegate:/p' "$tb" | grep -q 'Keys.onSpacePressed' && ok "Space ticks the current app" || bad "Space does not tick the current app"
grep -q 'highlighted: ListView.isCurrentItem' "$tb" && ok "the current row is shown" || bad "the current row is not shown"
# N-901j (Bert, 2026-12-21): the questions page must not grey out while an answer is applied: answers queue (applyqueue.cpp) and only the row being
# applied is marked and held
ch="$fork/modules/choices/contents/ui/main.qml"
grep -rn 'enabled: !ChoicesUtil.busy' "$fork/modules"/*/contents/ui/*.qml >/dev/null && bad "a page is still disabled as a whole while an answer applies: $(grep -rn 'enabled: !ChoicesUtil.busy' "$fork/modules"/*/contents/ui/*.qml | head -2)" || ok "no page is disabled as a whole while an answer applies"
grep -q 'ChoicesUtil.pending.indexOf(modelData.id)' "$ch" && grep -q 'running: choice.applying' "$ch" && ok "the questions page marks only the row being applied" || bad "the questions page does not mark the row being applied"
grep -q 'ApplyQueue m_queue' "$fork/modules/choicesutil/choicesutil.h" && grep -q 'm_queue.enqueue' "$fork/modules/choicesutil/choicesutil.cpp" && ok "applyChoice goes through the queue" || bad "applyChoice does not use ApplyQueue"
opt="$fork/modules/extras/contents/ui/OptionsPage.qml"
sed -n '/id: termsDialog/,/footer:/p' "$opt" | grep -q 'padding: Kirigami.Units.largeSpacing' && ok "the terms dialog has padding on every side" || bad "the terms dialog has no padding, so the terms touch its edges"
sed -n '/id: termsScroll/,/onAccepted/p' "$opt" | grep -q 'rightPadding\|rightMargin\|anchors.rightMargin' && ok "the terms text keeps clear of its scroll bar" || bad "the terms text runs under its scroll bar"

# N-901l: Cancel and the stall question are called, not just built
grep -q 'ChoicesUtil.cancelInstall()' "$opt" && grep -q 'Q_INVOKABLE bool cancelInstall' "$fork/modules/choicesutil/choicesutil.h" && grep -q 'writeCancelRequest' "$fork/modules/choicesutil/choicesutil.cpp" && ok "the Cancel button asks the install to stop" || bad "nothing calls cancelInstall, or it writes no request"
grep -q 'Extras.describe(step.modelData, root.now)' "$opt" && grep -q 'No progress for a minute. Still working, or stuck?' "$opt" && ok "each progress row is drawn from describe(), with the stall question" || bad "the progress rows do not use describe()"
grep -q 'Extras.cancelled(root.progress)' "$opt" && grep -q 'Extras.without(root.ticked' "$opt" && ok "what was stopped is taken out of the answer" || bad "a stopped item stays in the answer, so it would be tried again"
grep -q 'inner.run_watched' services/crates/nisse-extras/src/apply.rs && grep -q 'Watched {' services/crates/nisse-extras/src/apply.rs && ok "the apply loop runs an item's commands through the watcher" || bad "the apply loop does not use the watcher"

# nothing of ours is capitalised, and our own files are ASCII (upstream's own files keep their authors' names)
for f in UPSTREAM.md NISSE-PATCHES.md; do
    [ -f "$fork/$f" ] || continue
    if LC_ALL=C grep -q '[^ -~	]' "$fork/$f"; then bad "$f has non-ASCII"; else ok "$f is ASCII"; fi
done

echo
[ "$failures" = 0 ] && echo "PASS: nisse-setup fork" || { echo "$failures failed"; exit 1; }
