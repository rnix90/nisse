#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927k: nisse's own Wine, built with: tools/rpm/mock-build.sh nisse-wine-engine
#   test_nisse_wine_engine.sh           what is in the package
#   test_nisse_wine_engine.sh --live    unpack it into a folder of its own and run Windows commands with it, 64-bit and 32-bit (installs nothing)
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(find out/rpmbuild/RPMS -name 'nisse-wine-engine-[0-9]*.rpm' | sort -V | tail -1)"
[ -n "$rpmf" ] || { echo "FAIL: the package is not built (tools/rpm/mock-build.sh nisse-wine-engine)"; exit 1; }
files="$(rpm -qlp "$rpmf")"
e=/opt/nisse/wine
for f in bin/wine bin/wineserver bin/wineboot lib/wine/x86_64-unix/ntdll.so lib/wine/x86_64-windows/ntdll.dll lib/wine/i386-windows/ntdll.dll share/wine/wine.inf share/nisse-patches/SOURCES.toml; do
    grep -qx "$e/$f" <<< "$files" && ok "$f" || bad "the package lacks $e/$f"
done
out="$(grep -v -E "^/opt/nisse(/wine(/.*)?)?$|^/usr/share/licenses/nisse-wine-engine" <<< "$files")"
[ -z "$out" ] && ok "nothing outside its own folder, so Fedora's Wine stays as it is" || bad "files elsewhere: $(head -3 <<< "$out")"
grep -q '/usr/share/licenses/nisse-wine-engine/COPYING.LIB' <<< "$files" && ok "the license text" || bad "no license text"
[ "$(rpm -qp --provides "$rpmf" | grep -c -E '\.so|mingw')" = 0 ] && ok "it offers the system no libraries" || bad "it provides $(rpm -qp --provides "$rpmf" | grep -E '\.so|mingw' | head -3)"
reqs="$(rpm -qp --requires "$rpmf")"
grep -q 'libc.so.6' <<< "$reqs" && ! grep -v -x -E 'mingw..-wine-gecko = .*|mingw(64|32)-win-iconv|mingw32-libgcc' <<< "$reqs" | grep -q -i 'mingw' && ok "it asks for Linux libraries only" || bad "requires: $(head -5 <<< "$reqs")"
grep -q '^wine-mono >= 11.3.0' <<< "$reqs" && ok "it asks for the Wine Mono it was made for" || bad "no Wine Mono"
grep -q '^nisse-software-vulkan' <<< "$reqs" && ok "it asks for the software graphics card" || bad "no software graphics card: Office has no text without a real one"
grep -q '^nisse-proton-ge >= 11.19-2' <<< "$reqs" && ok "it asks for the package DXVK is in" || bad "no Proton-GE, or any: DXVK would not be found"
for b in 32 64; do
    grep -q -x "mingw$b-win-iconv" <<< "$reqs" && ok "it asks for the $b-bit iconv that Mono loads" || bad "no $b-bit iconv: .NET programs would not start"
    grep -q "^mingw$b-wine-gecko = 2.47.4" <<< "$reqs" && ok "it asks for the $b-bit Gecko it was made for" || bad "no $b-bit Gecko: Wine would ask the person to download it"
done
[ -f packaging/rpm/nisse-wine-engine/HOLD ] && ok "it is on hold: not published before the sign-in test (N-927l)" || bad "it is not on hold"
# every patch of the record is in the package that was built
want="$(python3 tools/wine/patches.py list wine)"
got="$(sed -n "s|^$e/share/nisse-patches/\(.*\.patch\)$|\1|p" <<< "$files" | sort)"
[ "$want" = "$got" ] && ok "the patches of the record: $(grep -c . <<< "$want")" || bad "patches in the package: $got; in the record: $want"
echo "size: $(du -h "$rpmf" | cut -f1), installed $(($(rpm -qp --qf '%{SIZE}' "$rpmf") / 1048576)) MB"

if [ "${1:-}" = --live ]; then
    w="$(mktemp -d -p "$HOME")"
    trap '"$w$e/bin/wineserver" -k 2>/dev/null; rm -rf "$w"' EXIT
    rpm2cpio "$rpmf" | (cd "$w" && cpio -idm --quiet)
    export WINEPREFIX="$w/prefix" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree=;mshtml=;winemenubuilder.exe=d"
    unset DISPLAY WAYLAND_DISPLAY
    [ "$("$w$e/bin/wine" --version | cut -c1-10)" = wine-11.23 ] && ok "its version: $("$w$e/bin/wine" --version)" || bad "version: $("$w$e/bin/wine" --version 2>&1)"
    said="$(timeout 300 "$w$e/bin/wine" cmd /c "echo it works" 2>/dev/null | tr -d '\r' | tail -1)"
    [ "$said" = "it works" ] && ok "a 64-bit Windows command" || bad "64-bit: $said"
    said="$(timeout 120 "$w$e/bin/wine" 'C:\windows\syswow64\cmd.exe' /c "echo %PROCESSOR_ARCHITECTURE%" 2>/dev/null | tr -d '\r' | tail -1)"
    [ "$said" = x86 ] && ok "a 32-bit Windows command" || bad "32-bit: $said"
fi
[ "$fail" = 0 ] && { echo "PASS: nisse-wine-engine"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
