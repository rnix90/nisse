#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The Installed Programs window's package (ledger N-925h): the files, the menu entry shown only in the Windows-like experience (driven through nisse-experience apply as a login does),
# and the real window starting and listing through the real nisse-programs. Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-experience; tools/rpm/build-rpm.sh nisse-programs; tools/rpm/build-rpm.sh nisse-installed-programs
#   bash tests/rpm/test_nisse_installed_programs.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
latest() { ls -v out/rpmbuild/RPMS/x86_64/"$1"-[0-9]*.rpm 2>/dev/null | tail -1; }
rpmf="$(latest nisse-installed-programs)"; erpm="$(latest nisse-experience)"; prpm="$(latest nisse-programs)"
{ [ -n "$rpmf" ] && [ -n "$erpm" ] && [ -n "$prpm" ]; } || { echo "FAIL: build nisse-experience, nisse-programs and nisse-installed-programs first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-installed-programs /usr/share/applications/nisse-installed-programs.desktop /usr/libexec/nisse/experience.d/30-installed-programs; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
for r in "$rpmf" "$erpm" "$prpm"; do rpm2cpio "$r" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null); done
grep -q '^NoDisplay=true' "$tmp/usr/share/applications/nisse-installed-programs.desktop" && ok "the system's entry is hidden: the Unix-like menu is unchanged" || bad "the system entry is not hidden"
command -v desktop-file-validate >/dev/null 2>&1 && { desktop-file-validate "$tmp/usr/share/applications/nisse-installed-programs.desktop" && ok "the entry is a valid desktop file" || bad "the entry is not valid"; }

home="$tmp/home"; mkdir -p "$home"
export HOME="$home" XDG_DATA_HOME="$home/share" XDG_STATE_HOME="$home/state"
export NISSE_EXPERIENCE_SYSTEM="$tmp/etc-experience" NISSE_EXPERIENCE_USER="$home/experience" NISSE_EXPERIENCE_STATE="$home/state/nisse" NISSE_EXPERIENCE_HOOKS="$tmp/usr/libexec/nisse/experience.d"
export NISSE_INSTALLED_PROGRAMS_DESKTOP="$tmp/usr/share/applications/nisse-installed-programs.desktop"
exe="$tmp/usr/bin/nisse-experience"; entry="$home/share/applications/nisse-installed-programs.desktop"
"$exe" apply >/dev/null
[ ! -e "$entry" ] && ok "Unix-like: the person has no menu entry of their own for it" || bad "Unix-like has the entry"
"$exe" set windows-like; "$exe" apply >/dev/null
{ [ -f "$entry" ] && ! grep -q '^NoDisplay' "$entry" && grep -q '^Name=Installed Programs' "$entry"; } && ok "Windows-like: a visible Installed Programs entry in the person's own menu" || bad "no visible entry"
"$exe" set unix-like; "$exe" apply >/dev/null
[ ! -e "$entry" ] && ok "switching back removes it" || bad "the entry stayed"

# the real window, the real nisse-programs behind a logging wrapper: it starts, keeps running (a window that failed to start would exit at once) and asks for the list by itself
printf '#!/bin/sh\necho "$@" >> "%s/calls"\nexec "%s/usr/bin/nisse-programs" "$@"\n' "$tmp" "$tmp" > "$tmp/wrapper"; chmod +x "$tmp/wrapper"
export NISSE_PROGRAMS_BIN="$tmp/wrapper" QT_QPA_PLATFORM=offscreen
timeout 5 "$tmp/usr/bin/nisse-installed-programs" >/dev/null 2>"$tmp/err"; code=$?
[ "$code" = 124 ] && ok "the window starts and stays open" || bad "the window exited with $code: $(head -3 "$tmp/err")"
[ "$(head -1 "$tmp/calls" 2>/dev/null)" = "list" ] && ok "the window asks nisse-programs for the list by itself when it opens" || bad "the window never asked for the list: $(cat "$tmp/calls" 2>&1)"
[ "$fail" -eq 0 ] && { echo "PASS: nisse-installed-programs"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
