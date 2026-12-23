#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-940: the AI Native shell uses two private Plasma interfaces (org.kde.taskmanager for the window list and org.kde.notificationmanager for Do Not Disturb). Plasma does not
# promise them from release to release, so this fails the build when the Plasma on the machine (or in an image root, given as the first argument) lacks a module or a name
# the shell uses. Everything the shell imports from them is listed here.
set -u
root="${1:-/}"
root="${root%/}"
qml="$root/usr/lib64/qt6/qml/org/kde"
fail=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=1; }

for mod in taskmanager notificationmanager; do
    [ -f "$qml/$mod/qmldir" ] && ok "org.kde.$mod is installed" || bad "org.kde.$mod is not installed in $qml"
done
types_nm="$qml/notificationmanager/notificationmanager.qmltypes"
types_tm="$qml/taskmanager/taskmanager.qmltypes"
# the names the containment and ToastRule.qml use
for name in notificationsInhibitedUntil resetNotificationsInhibitedUntil; do
    grep -q "\"$name\"" "$types_nm" 2>/dev/null && ok "Settings has $name" || bad "Settings has no $name (ToastRule.qml needs it)"
done
grep -q 'notificationmanager/Settings ' "$types_nm" 2>/dev/null && ok "the Settings type exists" || bad "no Settings type in org.kde.notificationmanager"
grep -q '"save"' "$types_nm" 2>/dev/null && ok "Settings can be saved" || bad "Settings has no save()"
for name in TasksModel virtualDesktop activity VirtualDesktopInfo ActivityInfo filterByVirtualDesktop filterByActivity filterNotMinimized groupMode GroupDisabled; do
    grep -q "$name" "$types_tm" 2>/dev/null && ok "TasksModel has $name" || bad "org.kde.taskmanager has no $name (the containment needs it)"
done
# what the shell imports must be exactly what is checked here
used="$(grep -rhoE 'import org\.kde\.(taskmanager|notificationmanager)' packaging/rpm/nisse-shell 2>/dev/null | sort -u | tr '\n' ' ')"
[ "$used" = "import org.kde.notificationmanager import org.kde.taskmanager " ] && ok "the shell imports only the two checked modules" || bad "the shell imports private modules this test does not check: $used"
exit $fail
