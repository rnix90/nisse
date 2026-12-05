#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306f: the wizard's choices page with EVERY first-boot choice nisse ships, and the options, boards and taskbar pages, laid out
# the same way. In the Fedora build VM, after:
#   tools/rpm/build-rpm.sh nisse-setup && tools/rpm/build-rpm.sh nisse-choices && tools/rpm/build-rpm.sh nisse-extras
# The page is loaded from the built RPM in a window the size of the wizard's page area, on Qt's offscreen platform, over the REAL
# `nisse-choices list` and the REAL manifests in packaging/. The list is far taller than the page: the person must be able to
# scroll to its last line. It leaves out/screens/n306f-choices-page.png (the end of the list).
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

qmlbin="$(ls /usr/lib64/qt6/bin/qml /usr/bin/qml6 2>/dev/null | head -1)"
[ -n "$qmlbin" ] || { echo "FAIL: qml is missing (qt6-qtdeclarative-devel)"; exit 1; }
pkg() { ls -v out/rpmbuild/RPMS/x86_64/"$1"-[0-9]*.rpm 2>/dev/null | tail -1; }
setup_rpm="$(pkg nisse-setup)"; choices_rpm="$(pkg nisse-choices)"; extras_rpm="$(pkg nisse-extras)"
[ -n "$setup_rpm" ] && [ -n "$choices_rpm" ] && [ -n "$extras_rpm" ] || { echo "FAIL: build nisse-setup, nisse-choices and nisse-extras first"; exit 1; }
s="$(mktemp -d)"
trap 'rm -rf "$s"' EXIT
for r in "$setup_rpm" "$choices_rpm" "$extras_rpm"; do (cd "$s" && rpm2cpio "$OLDPWD/$r" | cpio -idm --quiet 2>/dev/null); done
mkdir -p out/screens "$s/run" "$s/manifests" "$s/state"
chmod 700 "$s/run"
n=0
for f in packaging/rpm/*/choice-*.toml; do cp "$f" "$s/manifests/$n-$(basename "$f")"; n=$((n + 1)); done

# SetupModule is a C++ type linked into the wizard binary, so a page cannot load it on its own: a stand-in takes its place
stubdir="$s/stub/org/kde/plasmasetup/components"; mkdir -p "$stubdir"
printf 'module org.kde.plasmasetup.components\nSetupModule 1.0 SetupModule.qml\n' > "$stubdir/qmldir"
cat > "$stubdir/SetupModule.qml" <<'QML'
import QtQuick
Item {
    id: module
    property bool available: true
    property bool nextEnabled: true
    property Item contentItem
    anchors.fill: parent
    onContentItemChanged: if (contentItem) { contentItem.parent = module; }
    function i18nc(context, text, a, b, c) { return text.replace("%1", a).replace("%2", b).replace("%3", c); }
    function i18ncp(context, singular, plural, n) { return (n === 1 ? singular : plural).replace("%1", n); }
}
QML

# the real engine over the real manifests
cat > "$s/engine" <<ENGINE
#!/bin/sh
NISSE_CHOICES_MANIFESTS="$s/manifests" NISSE_CHOICES_DIR="$s/state" exec "$s/usr/bin/nisse-choices" "\$@"
ENGINE
chmod 755 "$s/engine"
"$s/engine" list --json --stage firstboot --no-current > "$s/list.json" 2> "$s/list.err" || { bad "the engine did not list: $(head -3 "$s/list.err")"; exit 1; }
titles="$(python3 -c 'import json,sys; [print(c["title"]) for c in json.load(open(sys.argv[1])) if c["kind"] != "multi"]' "$s/list.json")"
[ -n "$titles" ] && ok "the shipped manifests list: $(echo "$titles" | wc -l) choices belong on this page" || { bad "no choices for the page"; exit 1; }

# the real options catalog, with nothing installed
cat > "$s/extras-cmd" <<EXTRAS
#!/bin/sh
NISSE_EXTRAS_DIR="$PWD/packaging/rpm/nisse-extras/extras.d" NISSE_EXTRAS_ROOT="$s/root" exec "$s/usr/bin/nisse-extras" "\$@"
EXTRAS
chmod 755 "$s/extras-cmd"

num() { echo "$1" | sed -n "s/.* $2=\([0-9-]*\).*/\1/p"; }
# measure PAGE HEIGHT PICTURE: load a page of the wizard, check it can be scrolled to its last line, leave its first report in $top
measure() {
    local name="$1" height="$2" png="$PWD/out/screens/$3" page t end view content bottom y
    page="$s/usr/share/plasma/packages/org.nisse.setup.$name/contents/ui/main.qml"
    top=""
    [ -f "$page" ] || { bad "$name: the page is not in the package"; return; }
    sed -e "s|@PAGE@|$page|" -e "s|@OUT@|$png|" -e "s|@HEIGHT@|$height|" tests/e2e/choices_page_harness.qml > "$s/harness.qml"
    rm -f "$png"
    XDG_RUNTIME_DIR="$s/run" QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$s/stub:$s/usr/lib64/qt6/qml" \
        QT_PLUGIN_PATH="$s/usr/lib64/qt6/plugins" XDG_DATA_HOME="$s/home" NISSE_CHOICES_COMMAND="$s/engine" NISSE_EXTRAS_COMMAND="$s/extras-cmd" \
        NISSE_EXTRAS_PROGRESS="$s/no-progress.json" dbus-run-session -- timeout 60 "$qmlbin" "$s/harness.qml" > "$s/$name.txt" 2>&1
    t="$s/$name.txt"
    cp "$t" "out/screens/n306f-$name-page.log"
    if grep -qiE 'is not a type|cannot load|referenceerror|is not defined|typeerror|is not installed' "$t"; then bad "$name: QML errors: $(grep -iE 'not a type|cannot|not defined|typeerror|not installed' "$t" | head -3)"; else ok "$name: the page loads without a QML error"; fi
    if grep -qi 'binding loop' "$t"; then bad "$name: $(grep -i 'binding loop' "$t" | head -1)"; else ok "$name: no binding loop"; fi
    top="$(grep 'TOP view=' "$t" | head -1)"; end="$(grep 'END view=' "$t" | head -1)"
    [ -n "$top" ] && [ -n "$end" ] || { bad "$name: the page was not measured: $(tail -5 "$t")"; return; }
    view="$(num "$top" view)"; content="$(num "$top" content)"; bottom="$(num "$top" bottom)"; y="$(num "$end" y)"
    echo "     $name: page area $view high, scrollable content $content, last line ends at $bottom, scrolled to $y"
    [ "$bottom" -gt "$view" ] && ok "$name: the list is taller than the page, so this means something" || bad "$name: the list fits ($bottom in $view)"
    [ "$content" -ge "$bottom" ] && ok "$name: the page can scroll over all of it" || bad "$name: the page scrolls over $content of $bottom: the rest cannot be reached"
    [ $((y + view)) -ge "$bottom" ] && ok "$name: scrolled to the end, the last line is in view" || bad "$name: at the end of the scroll the last line is still out of view"
    [ -s "$png" ] && ok "$name: a picture of the end of the list was saved (out/screens/$3)" || bad "$name: no picture"
}

measure choices 415 n306f-choices-page.png
missing=""
while IFS= read -r title; do case "$top" in *"$title"*) ;; *) missing="$missing [$title]" ;; esac; done <<< "$titles"
[ -z "$missing" ] && ok "choices: every choice's title is on the page" || bad "choices: not on the page:$missing"
# these lists are shorter: a low page makes them overflow
measure extras 200 n306f-extras-page.png
measure boards 200 n306f-boards-page.png
measure taskbar 200 n306f-taskbar-page.png

# N-621: an option with terms asks for Accept first; Cancel changes nothing, Accept applies it
page="$s/usr/share/plasma/packages/org.nisse.setup.choices/contents/ui/main.qml"
sed -e "s|@PAGE@|$page|" -e "s|@OUT@|$PWD/out/screens/n621-eye-terms.png|" tests/e2e/choices_accept_harness.qml > "$s/accept.qml"
XDG_RUNTIME_DIR="$s/run" QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$s/stub:$s/usr/lib64/qt6/qml"     QT_PLUGIN_PATH="$s/usr/lib64/qt6/plugins" XDG_DATA_HOME="$s/home" NISSE_CHOICES_COMMAND="$s/engine"     dbus-run-session -- timeout 60 "$qmlbin" "$s/accept.qml" > "$s/accept.txt" 2>&1
cp "$s/accept.txt" out/screens/n621-eye-accept.log
line() { grep "$1 local=" "$s/accept.txt" | head -1; }
case "$(line A1)" in *"local=false claude=true dialog=false"*) ok "accept: Claude is chosen to begin with" ;; *) bad "accept start: $(line A1) $(tail -3 "$s/accept.txt")" ;; esac
case "$(line A2)" in *"local=false claude=true dialog=true title=Local Model"*) ok "accept: picking Local Model shows its terms and does not pick it yet" ;; *) bad "accept ask: $(line A2)" ;; esac
case "$(line A3)" in *"local=false claude=true dialog=false"*) ok "accept: Cancel leaves Claude chosen" ;; *) bad "accept cancel: $(line A3)" ;; esac
before="$(sed '/ACCEPTING/q' "$s/accept.txt" | grep -c 'Could not set "eye"')"
after="$(sed -n '/ACCEPTING/,$p' "$s/accept.txt" | grep -c 'Could not set "eye"')"
# there is no root helper here, so the answer that Accept sends is refused: that it was sent is what counts
[ "$before" = 0 ] && [ "$after" = 1 ] && ok "accept: the answer is sent only after Accept" || bad "accept send: before=$before after=$after"

[ "$failures" -eq 0 ] && { echo "PASS: the choices, options, boards and taskbar pages scroll to their ends"; exit 0; } || { echo "$failures failure(s)"; exit 1; }
