#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The Map Network Drive package (ledger N-901q part 2): the files, the three places it shows in the Windows-like experience only (menu entry, right-click action,
# the file manager's taskbar action), driven through nisse-experience apply as a login does, and the real window starting and asking nisse-mounts for the list.
# Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-experience nisse-mounts nisse-netdrive; bash tests/rpm/test_nisse_netdrive.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
latest() { ls -v out/rpmbuild/RPMS/x86_64/"$1"-[0-9]*.rpm 2>/dev/null | tail -1; }
rpmf="$(latest nisse-netdrive)"; erpm="$(latest nisse-experience)"; mrpm="$(latest nisse-mounts)"
{ [ -n "$rpmf" ] && [ -n "$erpm" ] && [ -n "$mrpm" ]; } || { echo "FAIL: build nisse-experience, nisse-mounts and nisse-netdrive first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-netdrive /usr/share/applications/nisse-netdrive.desktop /usr/share/nisse/netdrive/nisse-map-network-drive.desktop /usr/libexec/nisse/experience.d/40-network-drive; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
mfiles="$(rpm -qlp "$mrpm")"
for f in /usr/bin/nisse-mounts /etc/nisse/mounts.d /mnt/nisse; do grep -qxF "$f" <<< "$mfiles" && ok "nisse-mounts has $f" || bad "nisse-mounts lacks $f"; done
rpm -qRp "$mrpm" | grep -q cifs-utils && rpm -qRp "$mrpm" | grep -q nfs-utils && ok "nisse-mounts pulls in cifs-utils and nfs-utils" || bad "mount helpers not required"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
for r in "$rpmf" "$erpm" "$mrpm"; do rpm2cpio "$r" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null); done
grep -q '^NoDisplay=true' "$tmp/usr/share/applications/nisse-netdrive.desktop" && ok "the system's menu entry is hidden: the Unix-like menu is unchanged" || bad "the system entry is not hidden"
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$tmp/usr/share/applications/nisse-netdrive.desktop" && ok "the menu entry is a valid desktop file" || bad "the menu entry is not valid"
fi

home="$tmp/home"; mkdir -p "$home"
export HOME="$home" XDG_DATA_HOME="$home/share" XDG_STATE_HOME="$home/state"
export NISSE_EXPERIENCE_SYSTEM="$tmp/etc-experience" NISSE_EXPERIENCE_USER="$home/experience" NISSE_EXPERIENCE_STATE="$home/state/nisse" NISSE_EXPERIENCE_HOOKS="$tmp/usr/libexec/nisse/experience.d"
export NISSE_NETDRIVE_DESKTOP="$tmp/usr/share/applications/nisse-netdrive.desktop" NISSE_NETDRIVE_SERVICE="$tmp/usr/share/nisse/netdrive/nisse-map-network-drive.desktop"
# a file manager desktop file like Dolphin's, with its own actions (the real one is used when the machine has it)
fm="$tmp/org.kde.dolphin.desktop"
if [ -f /usr/share/applications/org.kde.dolphin.desktop ]; then cp /usr/share/applications/org.kde.dolphin.desktop "$fm"
else printf '[Desktop Entry]\nType=Application\nName=Files\nExec=dolphin %%u\nActions=new-window;\n\n[Desktop Action new-window]\nName=New Window\nExec=dolphin\n' > "$fm"; fi
export NISSE_FILEMANAGER_DESKTOP="$fm"
exe="$tmp/usr/bin/nisse-experience"
entry="$home/share/applications/nisse-netdrive.desktop"; svc="$home/share/kio/servicemenus/nisse-map-network-drive.desktop"; mine="$home/share/applications/org.kde.dolphin.desktop"

"$exe" apply >/dev/null
{ [ ! -e "$entry" ] && [ ! -e "$svc" ] && [ ! -e "$mine" ]; } && ok "Unix-like: nothing of it exists" || bad "Unix-like has something: $(ls "$home/share" 2>&1)"
"$exe" set windows-like; "$exe" apply >/dev/null
{ [ -f "$entry" ] && ! grep -q '^NoDisplay' "$entry" && grep -q '^Name=Map Network Drive' "$entry"; } && ok "Windows-like: a visible menu entry" || bad "no visible entry"
grep -q '^Name=Map Network Drive' "$svc" && grep -q '^Actions=mapnetworkdrive;' "$svc" && ok "Windows-like: a right-click action on folders" || bad "no right-click action"
if [ -f "$mine" ]; then
    first="$(grep -m1 '^Actions=' "$mine")"
    case "$first" in Actions=mapnetworkdrive\;*) ok "the file manager's own copy lists the new action first: $first" ;; *) bad "action not in the list: $first" ;; esac
    grep -q '^\[Desktop Action mapnetworkdrive\]' "$mine" && grep -q '^Exec=nisse-netdrive' "$mine" && ok "and defines it" || bad "the action is not defined"
    diff <(grep -v '^Actions=\|^# nisse-netdrive' "$fm") <(grep -v '^Actions=\|^# nisse-netdrive' "$mine" | sed '/^\[Desktop Action mapnetworkdrive\]/,$d' | sed -e :a -e '/^\n*$/{$d;N;ba' -e '}') >/dev/null && ok "everything else in it is the system's, unchanged" || bad "the copy differs from the system file besides the action"
    command -v desktop-file-validate >/dev/null 2>&1 && { desktop-file-validate "$mine" 2>&1 | grep -v "hint:" | grep -q . && bad "the file manager's copy is not a valid desktop file: $(desktop-file-validate "$mine" 2>&1 | head -3)" || ok "the copy is a valid desktop file"; }
else bad "no copy of the file manager's desktop file"; fi
# a second login changes nothing
cp "$mine" "$tmp/mine.before"; "$exe" apply >/dev/null; cmp -s "$mine" "$tmp/mine.before" && ok "a second login leaves it as it was" || bad "a second login changed it"
"$exe" set unix-like; "$exe" apply >/dev/null
{ [ ! -e "$entry" ] && [ ! -e "$svc" ] && [ ! -e "$mine" ]; } && ok "switching back takes all three away" || bad "something stayed"

# a copy of the file manager's desktop file the person made themselves is never touched
mkdir -p "$home/share/applications"; printf '[Desktop Entry]\nType=Application\nName=My Files\nExec=mine\n' > "$mine"
"$exe" set windows-like; "$exe" apply >/dev/null
grep -q '^Name=My Files' "$mine" && ! grep -q mapnetworkdrive "$mine" && ok "the person's own copy is left alone in Windows-like" || bad "the person's own copy was changed"
"$exe" set unix-like; "$exe" apply >/dev/null
grep -q '^Name=My Files' "$mine" && ok "and in Unix-like" || bad "the person's own copy was removed"

# the real window, the real nisse-mounts (a scratch root: nothing is mounted): it starts, stays open, and asks for the list by itself
printf '#!/bin/sh\necho "$@" >> "%s/calls"\nexec "%s/usr/bin/nisse-mounts" "$@"\n' "$tmp" "$tmp" > "$tmp/wrapper"; chmod +x "$tmp/wrapper"
export NISSE_MOUNTS_BIN="$tmp/wrapper" NISSE_MOUNTS_ROOT="$tmp/mroot" QT_QPA_PLATFORM=offscreen
if [ -x "$tmp/usr/bin/nisse-netdrive" ]; then
    timeout 5 "$tmp/usr/bin/nisse-netdrive" >/dev/null 2>"$tmp/err"; code=$?
    [ "$code" = 124 ] && ok "the window starts and stays open" || bad "the window exited with $code: $(head -3 "$tmp/err")"
    [ "$(head -1 "$tmp/calls" 2>/dev/null)" = "list" ] && ok "the window asks nisse-mounts for the list by itself when it opens" || bad "the window never asked for the list: $(cat "$tmp/calls" 2>&1)"
fi
[ "$fail" -eq 0 ] && { echo "PASS: nisse-netdrive"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
