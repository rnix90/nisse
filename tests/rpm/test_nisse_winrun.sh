#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927c: the launcher package. Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-winrun
#   tests/rpm/test_nisse_winrun.sh           static checks and the package's contents
#   tests/rpm/test_nisse_winrun.sh --live    install it (sudo) and double-click a real .bat file through real Wine, with a throwaway home
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-winrun
desktop=$d/nisse-win-run.desktop
for t in application/x-msdownload application/vnd.microsoft.portable-executable application/x-msi application/x-ms-shortcut application/x-bat application/msix; do
    grep -q "^MimeType=.*$t;" "$desktop" && ok "the desktop entry handles $t" || bad "the desktop entry does not handle $t"
    grep -q "^$t=nisse-win-run.desktop;" $d/kde-mimeapps.list && ok "$t is the default" || bad "$t is not the default"
done
grep -q '^NoDisplay=true' "$desktop" && ok "it is not in the menu" || bad "it would show in the menu"
grep -q '^Exec=/usr/bin/nisse-win-run %F' "$desktop" && ok "it passes the files" || bad "wrong Exec"
grep -q '^Requires:[[:space:]]*nisse-wine' $d/nisse-winrun.spec && ok "it needs the Windows runtime" || bad "no nisse-wine requirement"
rpmf="$(find out/rpmbuild -name 'nisse-winrun-[0-9]*.rpm' ! -name '*.src.rpm' 2>/dev/null | sort -V | tail -1)"
if [ -z "$rpmf" ]; then echo "(package not built: static checks only)"; [ "$fail" -eq 0 ] && { echo "PASS: nisse-winrun (static)"; exit 0; } || { echo "FAILED: $fail"; exit 1; }; fi
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-win-run /usr/share/applications/nisse-win-run.desktop /etc/xdg/kde-mimeapps.list /usr/share/nisse/windows-fixes.toml /usr/share/nisse/windows-cannot-work.toml /usr/share/nisse/windows-recipes.toml; do
    printf '%s\n' "$files" | grep -qx "$f" && ok "the package has $f" || bad "the package lacks $f"
done
if [ "${1:-}" = "--live" ]; then
    command -v wine >/dev/null || { bad "wine is not installed (install nisse-wine first)"; echo "FAILED: $fail"; exit 1; }
    sudo dnf -y install "$rpmf" >/tmp/nisse-winrun-install.log 2>&1 && ok "the package installs" || bad "install failed: $(tail -2 /tmp/nisse-winrun-install.log)"
    # the default application a Plasma session would find
    got="$(XDG_CURRENT_DESKTOP=KDE gio mime application/x-bat 2>/dev/null | sed -n 's/^Default application for .*: //p')"
    [ "$got" = "nisse-win-run.desktop" ] && ok "gio, in a KDE session, finds nisse-win-run as the default for .bat" || bad "gio's default for .bat is: $got"
    got="$(XDG_CURRENT_DESKTOP=KDE gio mime application/x-msi 2>/dev/null | sed -n 's/^Default application for .*: //p')"
    [ "$got" = "nisse-win-run.desktop" ] && ok "and for .msi" || bad "gio's default for .msi is: $got"
    # a double-click: the desktop entry launched with a file, a throwaway home, real Wine, a real batch file
    h="$(mktemp -d "$HOME/nisse-winrun-test.XXXXXX")"
    export HOME_REAL="$HOME"
    mkdir -p "$h/Downloads"
    printf '@echo off\r\necho nisse-double-click > "%%~dp0proof.txt"\r\n' > "$h/Downloads/hello.bat"
    started=$(date +%s)
    HOME="$h" XDG_DATA_HOME="$h/.local/share" XDG_STATE_HOME="$h/.local/state" WINEDEBUG=-all timeout 300 gio launch /usr/share/applications/nisse-win-run.desktop "$h/Downloads/hello.bat" >/tmp/nisse-winrun-run.log 2>&1
    for i in $(seq 1 120); do [ -f "$h/Downloads/proof.txt" ] && break; sleep 1; done
    if tr -d '\r\n ' < "$h/Downloads/proof.txt" 2>/dev/null | grep -q '^nisse-double-click$'; then ok "a .bat ran through real Wine, in its own prefix, after $(( $(date +%s) - started )) s (the template is made the first time)"; else bad "the batch file did not run: $(tail -3 /tmp/nisse-winrun-run.log)"; fi
    n="$(ls "$h/.local/share/nisse/windows/prefixes" 2>/dev/null | grep -vc '\.tmp$')"
    [ "$n" = 1 ] && ok "one prefix was made for the program" || bad "prefixes: $n"
    grep -q '"ok": true' "$h/.local/share/nisse/windows/records/"*.json 2>/dev/null && ok "the run is in the program's record" || bad "no successful run in the record"
    ls "$h/.local/state/nisse/windows/logs/"*.log >/dev/null 2>&1 && ok "there is a log" || bad "no log"
    [ ! -e "$h/.local/state/nisse/windows/windows.status" ] && ok "no status is left behind" || bad "a status file is left"
    # the second program takes no new template
    printf '@echo off\r\necho second > "%%~dp0proof2.txt"\r\n' > "$h/Downloads/second.bat"
    started=$(date +%s)
    HOME="$h" XDG_DATA_HOME="$h/.local/share" XDG_STATE_HOME="$h/.local/state" WINEDEBUG=-all timeout 120 /usr/bin/nisse-win-run "$h/Downloads/second.bat" >/dev/null 2>&1
    took=$(( $(date +%s) - started ))
    [ -f "$h/Downloads/proof2.txt" ] && [ "$took" -lt 30 ] && ok "a second program started in $took s, with no new template" || bad "the second program: took $took s, proof2 exists: $([ -f "$h/Downloads/proof2.txt" ] && echo yes || echo no)"
    rm -rf "$h"
fi
[ "$fail" -eq 0 ] && { echo "PASS: nisse-winrun"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
