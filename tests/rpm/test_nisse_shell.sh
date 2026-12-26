#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-940 task 3: the built nisse-shell package (the AI Native shell package, its install choice, the mode manager's user unit). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-shell ; bash tests/rpm/test_nisse_shell.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-shell-[0-9]*.rpm 2>/dev/null | tail -1)"
[ -n "$rpmf" ] || { echo "FAIL: build nisse-shell first (tools/rpm/build-rpm.sh nisse-shell)"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-shell-mode \
         /usr/share/plasma/shells/org.nisse.shell/metadata.json \
         /usr/share/plasma/shells/org.nisse.shell/contents/defaults \
         /usr/share/plasma/shells/org.nisse.shell/contents/layout.js \
         /usr/share/plasma/plasmoids/org.nisse.columns/metadata.json \
         /usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml \
         /usr/share/nisse/choices.d/25-shell-mode.toml \
         /usr/lib/systemd/user/nisse-shell-mode.service \
         /usr/lib/systemd/user-preset/86-nisse-shell.preset \
         /usr/lib64/qt6/qml/Nisse/Shell/qmldir \
         /usr/lib64/qt6/qml/Nisse/Shell/nisse_shell.qmltypes \
         /usr/lib64/qt6/qml/Nisse/Shell/libnisse_shellplugin.so \
         /usr/lib64/qt6/qml/Nisse/Shell/libnisse_shell.so \
         /usr/share/plasma/plasmoids/org.nisse.columns/contents/config/main.xml \
         /usr/share/nisse/shell/widgets/new-messages/Widget.qml \
         /usr/share/nisse/shell/widgets/new-messages/manifest.json \
         /usr/share/nisse/shell/widgets/todo/Widget.qml \
         /usr/share/nisse/shell/widgets/schedule/Widget.qml \
         /usr/share/nisse/shell/widgets/automations/Widget.qml \
         /usr/share/plasma/plasmoids/org.nisse.modetoggle/metadata.json \
         /usr/share/plasma/plasmoids/org.nisse.modetoggle/contents/ui/main.qml; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
(cd "$tmp" && rpm2cpio "$OLDPWD/$rpmf" | cpio -idm --quiet 2>/dev/null)
shell="$tmp/usr/share/plasma/shells/org.nisse.shell"
grep -q '"KPackageStructure": "Plasma/Shell"' "$shell/metadata.json" && ok "metadata says Plasma/Shell" || bad "metadata structure"
grep -q '"Id": "org.nisse.shell"' "$shell/metadata.json" && ok "metadata id is org.nisse.shell" || bad "metadata id"
grep -q '"X-Plasma-FallbackPackage": "org.kde.plasma.desktop"' "$shell/metadata.json" && ok "the fallback package is the stock desktop" || bad "fallback package"
grep -q '"X-Plasma-APIVersion": "2"' "$shell/metadata.json" && ok "API version 2" || bad "API version"
grep -qx 'Containment=org.nisse.columns' "$shell/contents/defaults" && ok "the shell's desktop is the columns containment" || bad "defaults do not name the columns containment"
grep -q '"X-Plasma-ContainmentType": "Desktop"' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/metadata.json" && ok "the containment is a Desktop containment" || bad "containment type"
grep -q '"Id": "org.nisse.columns"' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/metadata.json" && ok "containment id" || bad "containment id"
# N-940b: the title-bar watch button's KWin script is a KWin/Script package of the right id, and its main file starts the watcher only inside KWin
grep -q '"KPackageStructure": "KWin/Script"' "$tmp/usr/share/kwin/scripts/nisse-watch-button/metadata.json" && grep -q '"Id": "nisse-watch-button"' "$tmp/usr/share/kwin/scripts/nisse-watch-button/metadata.json" && grep -q '"X-Plasma-MainScript": "code/main.js"' "$tmp/usr/share/kwin/scripts/nisse-watch-button/metadata.json" && [ -f "$tmp/usr/share/kwin/scripts/nisse-watch-button/contents/code/main.js" ] && ok "the watch button's KWin script is in place" || bad "the watch button's KWin script is missing or malformed"
# N-940h: the Meta key. Plasma's "Activate Application Launcher" shortcut (Meta alone) activates the first desktop or panel containment or applet that provides the launcher menu
# (shellcorona.cpp, ShellCorona::activateLauncherMenu), so the columns' own containment provides it and answers by focusing the Applications filter. Nothing binds Meta itself.
grep -q '"X-Plasma-Provides": \["org.kde.plasma.launchermenu"\]' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/metadata.json" && ok "the containment provides the launcher menu, so Meta reaches it" || bad "the containment does not provide org.kde.plasma.launchermenu"
grep -q 'Plasmoid.onActivated' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml" && grep -q 'columnApps.focusFilter' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml" && ok "activating the launcher focuses the Applications filter" || bad "the containment does not answer the launcher shortcut"
# the bottom bar is nisse's own layout, not Plasma's stock default panel template
grep -q 'loadTemplate' "$shell/contents/layout.js" && bad "layout.js loads Plasma's stock panel template" || ok "layout.js does not load the stock panel template"
grep -q 'org.kde.plasma.systemtray' "$shell/contents/layout.js" && grep -q 'org.kde.plasma.digitalclock' "$shell/contents/layout.js" && ok "the bar has the tray and the clock" || bad "the bar lacks the tray or the clock"
# the install choice
choice="$tmp/usr/share/nisse/choices.d/25-shell-mode.toml"
grep -qx 'id = "shell-mode"' "$choice" && ok "choice id" || bad "choice id"
grep -qx 'stage = "firstboot"' "$choice" && ok "choice stage" || bad "choice stage"
grep -qx 'default = "ai-native"' "$choice" && ok "choice default is AI Native" || bad "choice default"
for v in ai-native traditional handheld; do grep -qx "value = \"$v\"" "$choice" && ok "option $v" || bad "option $v"; done
for t in "AI Native" "Traditional Desktop" "Handheld"; do grep -qx "title = \"$t\"" "$choice" && ok "option titled $t" || bad "option titled $t"; done
grep -q '"/usr/bin/nisse-shell-mode", "system", "{value}"' "$choice" && ok "the choice applies through nisse-shell-mode system" || bad "choice apply"
grep -q '"/usr/bin/nisse-shell-mode", "system-status"' "$choice" && ok "the choice reads its status from nisse-shell-mode" || bad "choice status"
# the user unit
unit="$tmp/usr/lib/systemd/user/nisse-shell-mode.service"
for want in 'ExecStart=/usr/bin/nisse-shell-mode watch' 'WantedBy=graphical-session.target' 'Restart=on-failure'; do
    grep -qx "$want" "$unit" && ok "unit has $want" || bad "unit lacks $want"
done
grep -qx 'enable nisse-shell-mode.service' "$tmp/usr/lib/systemd/user-preset/86-nisse-shell.preset" && ok "the preset enables the unit" || bad "preset"
# the QML module Nisse.Shell: its qmldir names the module and its plugin
grep -q '^module Nisse.Shell' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/qmldir" && ok "qmldir names the module Nisse.Shell" || bad "qmldir module name"
grep -q 'AppsModel' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/nisse_shell.qmltypes" && grep -q 'InboxModel' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/nisse_shell.qmltypes" && grep -q 'WidgetLoader' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/nisse_shell.qmltypes" && ok "the module registers AppsModel, InboxModel and WidgetLoader" || bad "qmltypes lacks a type"
grep -q '"ScheduleModel"' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/nisse_shell.qmltypes" && grep -q '"enabledByDefault": true' "$tmp/usr/share/nisse/shell/widgets/schedule/manifest.json" && ok "the Schedule box is on and has its model" || bad "the Schedule box is off or has no model"
# the plugin finds the library beside it: a plugin that cannot load leaves the whole shell showing "error loading" (found in the live check, 2026-12-23)
plugin="$tmp/usr/lib64/qt6/qml/Nisse/Shell/libnisse_shellplugin.so"
if readelf -d "$plugin" 2>/dev/null | grep -E 'RUNPATH|RPATH' | grep -q '\$ORIGIN]'; then ok "the plugin's runpath is its own folder"; else bad "the plugin cannot find libnisse_shell.so beside it (runpath: $(readelf -d "$plugin" 2>/dev/null | grep -E 'RUNPATH|RPATH'))"; fi
if ldd "$plugin" 2>/dev/null | grep -q 'libnisse_shell.so => not found'; then bad "ldd cannot resolve libnisse_shell.so for the plugin"; else ok "ldd resolves the library the plugin needs"; fi
# the window count that decides the toast rule: filterMinimized hides the minimized windows, filterNotMinimized keeps ONLY them (count stayed 0 live with it)
main_qml="$tmp/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml"
if grep -E '^[[:space:]]*filterNotMinimized:' "$main_qml" >/dev/null; then bad "main.qml uses filterNotMinimized (it keeps ONLY minimized windows)"; elif grep -E '^[[:space:]]*filterMinimized:[[:space:]]*true' "$main_qml" >/dev/null; then ok "the window count hides minimized windows"; else bad "main.qml does not set filterMinimized: true"; fi
# the Do Not Disturb reset is an assignment: the RESET function is not callable from QML (live: TypeError, Do Not Disturb never lifted)
if grep -E 'resetNotificationsInhibitedUntil\(' "$tmp/usr/lib64/qt6/qml/Nisse/Shell/qml/ToastRule.qml" "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml" >/dev/null 2>&1; then bad "the toast rule calls resetNotificationsInhibitedUntil() (not a method)"; else ok "the toast rule resets by assignment"; fi
if grep -rn 'NISSE-DIAG' "$tmp/usr" >/dev/null 2>&1; then bad "diagnostic lines left in the shipped QML"; else ok "no diagnostic lines in the shipped QML"; fi
# the window count must not depend on the desktop or activity filters: with them set it stayed 0 on a live session and no toast ever came back
if grep -E '^[[:space:]]*(filterByVirtualDesktop|filterByActivity|virtualDesktop|activity):' "$tmp/usr/share/plasma/plasmoids/org.nisse.columns/contents/ui/main.qml" >/dev/null; then bad "main.qml filters the window count by desktop or activity (the count stayed 0 live)"; else ok "the window count has no desktop or activity filter"; fi
# no non-ASCII anywhere in what is shipped
if grep -rIl -P '[^\x00-\x7F]' "$tmp" >/dev/null 2>&1; then bad "non-ASCII in shipped text"; else ok "shipped text is ASCII"; fi
# the binary runs and refuses a bad answer
"$tmp/usr/bin/nisse-shell-mode" 2>&1 | grep -q '^usage:' && ok "the command prints its usage" || bad "usage"
NISSE_SHELLMODE_SYSTEM="$tmp/sys" "$tmp/usr/bin/nisse-shell-mode" system nonsense >/dev/null 2>&1 && bad "a nonsense answer was accepted" || ok "a nonsense answer is refused"
[ "$fail" -eq 0 ] && { echo "PASS: nisse-shell"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
