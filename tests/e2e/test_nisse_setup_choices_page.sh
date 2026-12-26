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
# Qt here has no desktop's icon theme and falls back to hicolor; a hicolor that inherits Breeze (in this test's own data folder)
# makes the pictures show the icons the real system shows, such as the help buttons' (N-518a)
[ -n "${PAGE_STYLE:-}" ] && export QT_QUICK_CONTROLS_STYLE="$PAGE_STYLE"   # e.g. org.kde.desktop, the style the real wizard runs in
mkdir -p "$s/home/icons/hicolor"
printf '[Icon Theme]\nName=hicolor\nInherits=breeze\nDirectories=\n' > "$s/home/icons/hicolor/index.theme"
chmod 700 "$s/run"
n=0
for f in packaging/rpm/*/choice-*.toml; do cp "$f" "$s/manifests/$n-$(basename "$f")"; n=$((n + 1)); done

# SetupModule is a C++ type linked into the wizard binary, so a page cannot load it on its own: a stand-in takes its place
stubdir="$s/stub/org/kde/plasmasetup/components"; mkdir -p "$stubdir"
printf 'module org.kde.plasmasetup.components\nSetupModule 1.0 SetupModule.qml\n' > "$stubdir/qmldir"
cat > "$stubdir/SetupModule.qml" <<'QML'
import QtQuick
// like the real one, a plain object: the harness puts only contentItem in the window (as Wizard.qml does), so what a
// page declares beside it is in none
QtObject {
    id: module
    property bool available: true
    property bool nextEnabled: true
    property bool backEnabled: true
    property Item contentItem
    default property list<QtObject> beside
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
# N-518a (Bert, 2026-12-06): on screen just a good name or question; the explanation is behind a help button beside it
python3 - "$s/list.json" "$top" <<'PY' && ok "choices: every description (of a choice and of an option) is behind a help button, none is shown as a line" || bad "choices: a description is still shown, or has no help button (see above)"
import json, sys
top = sys.argv[2]
shown = top.split(" texts=", 1)[1].split(" helps=", 1)[0].split("|") if " texts=" in top else []
helps = top.split(" helps=", 1)[1].split("|") if " helps=" in top else []
bad = 0
for c in json.load(open(sys.argv[1])):
    if c["kind"] == "multi":
        continue
    for d in [c.get("description", "")] + [o.get("description", "") for o in c.get("options", []) or []]:
        if d and d in shown:
            print("     shown as a line:", d[:80]); bad = 1
        if d and d not in helps:
            print("     no help button:", d[:80]); bad = 1
sys.exit(bad)
PY
# the test's screen is 800 pixels wide, and AI Native is the default: the page says it cannot start, on the page itself
case "$top" in *"this screen has 800, so you will get the Traditional Desktop"*) ok "choices: AI Native on a narrow screen says why it can't start" ;; *) bad "choices: nothing says that AI Native needs a wider screen" ;; esac
# these lists are shorter: a low page makes them overflow
# helped PAGE CHOICE-ID: the page's own description (a multi choice's) is behind a help button and not shown as a line (N-518a)
helped() {
    python3 - "$s/list.json" "$2" "$top" <<'PY' && ok "$1: its description is behind a help button" || bad "$1: its description is shown, or has no help button"
import json, sys
top = sys.argv[3]
shown = top.split(" texts=", 1)[1].split(" helps=", 1)[0].split("|") if " texts=" in top else []
helps = top.split(" helps=", 1)[1].split("|") if " helps=" in top else []
d = next((c.get("description", "") for c in json.load(open(sys.argv[1])) if c["id"] == sys.argv[2]), "")
sys.exit(0 if d and d in helps and d not in shown else 1)
PY
}
measure extras 200 n306f-extras-page.png
helped extras extras
measure boards 200 n306f-boards-page.png
helped boards boards
measure taskbar 200 n306f-taskbar-page.png
helped taskbar taskbar-pins

# N-621: an option with terms asks for Accept first; Cancel changes nothing, Accept applies it
page="$s/usr/share/plasma/packages/org.nisse.setup.choices/contents/ui/main.qml"
sed -e "s|@PAGE@|$page|" -e "s|@OUT@|$PWD/out/screens/n621-eye-terms.png|" tests/e2e/choices_accept_harness.qml > "$s/accept.qml"
XDG_RUNTIME_DIR="$s/run" QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$s/stub:$s/usr/lib64/qt6/qml"     QT_PLUGIN_PATH="$s/usr/lib64/qt6/plugins" XDG_DATA_HOME="$s/home" NISSE_CHOICES_COMMAND="$s/engine"     dbus-run-session -- timeout 60 "$qmlbin" "$s/accept.qml" > "$s/accept.txt" 2>&1
cp "$s/accept.txt" out/screens/n621-eye-accept.log
line() { grep "$1 local=" "$s/accept.txt" | head -1; }
case "$(line A1)" in *"local=false claude=true dialog=false"*) ok "accept: Claude is chosen to begin with" ;; *) bad "accept start: $(line A1) $(tail -3 "$s/accept.txt")" ;; esac
case "$(line A2)" in *"local=false claude=true dialog=true title=Local Model"*) ok "accept: picking Local Model shows its terms and does not pick it yet" ;; *) bad "accept ask: $(line A2)" ;; esac
case "$(line A2)" in *" over=0"* | *" over=-"*) ok "accept: the terms wrap to the width of their box" ;; *) bad "accept: the terms box scrolls sideways: $(line A2)" ;; esac
case "$(line A3)" in *"local=false claude=true dialog=false"*) ok "accept: Cancel leaves Claude chosen" ;; *) bad "accept cancel: $(line A3)" ;; esac
before="$(sed '/ACCEPTING/q' "$s/accept.txt" | grep -c 'Could not set "eye"')"
after="$(sed -n '/ACCEPTING/,$p' "$s/accept.txt" | grep -c 'Could not set "eye"')"
# there is no root helper here, so the answer that Accept sends is refused: that it was sent is what counts
[ "$before" = 0 ] && [ "$after" = 1 ] && ok "accept: the answer is sent only after Accept" || bad "accept send: before=$before after=$after"

# N-306h: a list that fails to load says so and can be asked for again; a program that is not there says nothing.
# once NAME COMMAND: a stand-in that fails the first time it is asked and is COMMAND after that
once() {
    printf '#!/bin/sh\nif [ -e "%s" ]; then rm "%s"; exit 1; fi\nexec "%s" "$@"\n' "$s/$1.fail" "$s/$1.fail" "$2" > "$s/$1"
    chmod 755 "$s/$1"
    : > "$s/$1.fail"
}
# load NAME OUTPUT HARNESS CHOICES_COMMAND EXTRAS_COMMAND [HEIGHT]: a page of the wizard in one of the harnesses
load() {
    local name="$1" out="$2" harness="$3" choices="$4" extras="$5" height="${6:-415}" page
    page="$s/usr/share/plasma/packages/org.nisse.setup.$name/contents/ui/main.qml"
    sed -e "s|@PAGE@|$page|" -e "s|@OUT@|$PWD/out/screens/n306h-$out.png|" -e "s|@HEIGHT@|$height|" "$harness" > "$s/$out.qml"
    XDG_RUNTIME_DIR="$s/run" QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$s/stub:$s/usr/lib64/qt6/qml" \
        QT_PLUGIN_PATH="$s/usr/lib64/qt6/plugins" XDG_DATA_HOME="$s/home" NISSE_CHOICES_COMMAND="$choices" NISSE_EXTRAS_COMMAND="$extras" \
        NISSE_EXTRAS_PROGRESS="$s/no-progress.json" dbus-run-session -- timeout 60 "$qmlbin" "$s/$out.qml" > "$s/$out.txt" 2>&1
    cp "$s/$out.txt" "out/screens/n306h-$out.log"
    if grep -qiE 'is not a type|cannot load|referenceerror|is not defined|typeerror|is not installed|binding loop' "$s/$out.txt"; then
        bad "$out: QML errors: $(grep -iE 'not a type|cannot|not defined|typeerror|not installed|binding loop' "$s/$out.txt" | head -3)"
    fi
}
said() { grep "$2 " "$s/$1.txt" | head -1; }
couldnt="Choices couldn't load."

once engine-once "$s/engine"
load choices failed-choices tests/e2e/choices_failed_harness.qml "$s/engine-once" "$s/extras-cmd"
f1="$(said failed-choices F1)"; f2="$(said failed-choices F2)"
case "$f1" in *"available=true next=true again=true"*"$couldnt"*) ok "failed: the choices page stays, says so, offers Try Again and lets Next pass" ;; *) bad "failed choices page: ${f1:-$(tail -3 "$s/failed-choices.txt")}" ;; esac
case "$f2" in *"$couldnt"*) bad "failed: still says so after Try Again: $f2" ;; *"available=true"*"again=false"*"Enable SSH Login"*) ok "failed: Try Again shows the choices" ;; *) bad "failed choices retry: $f2" ;; esac

for name in extras boards; do
    once "extras-once-$name" "$s/extras-cmd"
    load "$name" "failed-$name" tests/e2e/choices_failed_harness.qml "$s/engine" "$s/extras-once-$name"
    f1="$(said "failed-$name" F1)"; f2="$(said "failed-$name" F2)"
    case "$f1" in *"available=true next=true again=true"*"$couldnt"*) ok "failed: the $name page stays and says so" ;; *) bad "failed $name page: ${f1:-$(tail -3 "$s/failed-$name.txt")}" ;; esac
    case "$f2" in *"$couldnt"*) bad "failed: $name still says so after Try Again: $f2" ;; *"available=true"*"again=false"*"Read Terms"*) ok "failed: Try Again shows the $name options (each has its Read Terms)" ;; *) bad "failed $name retry: $f2" ;; esac
done

load choices absent-choices tests/e2e/choices_failed_harness.qml "$s/no-such-engine" "$s/extras-cmd"
case "$(said absent-choices F1)" in *"available=false"*) ok "absent: with no engine there is no choices page" ;; *) bad "absent engine: $(said absent-choices F1)" ;; esac
load extras absent-extras tests/e2e/choices_failed_harness.qml "$s/engine" "$s/no-such-command"
case "$(said absent-extras F1)" in *"available=false"*) ok "absent: with no options program there is no options page" ;; *) bad "absent options: $(said absent-extras F1)" ;; esac
once engine-once-taskbar "$s/engine"
load taskbar failed-taskbar tests/e2e/choices_failed_harness.qml "$s/engine-once-taskbar" "$s/extras-cmd"
case "$(said failed-taskbar F1)" in *"available=false"*) ok "failed: the taskbar page stays hidden" ;; *) bad "failed taskbar: $(said failed-taskbar F1)" ;; esac

# N-306h: tabbing keeps the focused control in view
for spec in choices:415 extras:200 boards:200 taskbar:200; do
    name="${spec%:*}"
    load "$name" "focus-$name" tests/e2e/choices_focus_harness.qml "$s/engine" "$s/extras-cmd" "${spec#*:}"
    for end in LAST FIRST; do
        line="$(said "focus-$name" "$end")"
        [ -n "$line" ] || { bad "focus $name: nothing measured: $(tail -3 "$s/focus-$name.txt")"; continue; }
        view="$(num "$line" view)"; top="$(num "$line" top)"; bottom="$(num "$line" bottom)"
        case "$line" in *"focused=true"*) ;; *) bad "focus $name: the $end control did not take the focus: $line"; continue ;; esac
        [ "$top" -ge 0 ] && [ "$bottom" -le "$view" ] && ok "focus $name: the $end control is in view ($line)" || bad "focus $name: the $end control is out of view: $line"
    done
    last="$(said "focus-$name" LAST)"
    [ -n "$last" ] && [ "$(num "$last" at)" -gt "$(num "$last" view)" ] && ok "focus $name: its last control starts out of view, so this means something" || echo "     focus $name: everything Tab stops at fits without scrolling"
done

[ "$failures" -eq 0 ] && { echo "PASS: the choices, options, boards and taskbar pages scroll to their ends, say when a list fails and follow the keyboard"; exit 0; } || { echo "$failures failure(s)"; exit 1; }
