#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927p: the .NET part of nisse's own Wine, built with: tools/rpm/mock-build.sh nisse-wine-mono
#   test_nisse_wine_mono.sh              what is in the package
#   test_nisse_wine_mono.sh --live DIR   run the test programs of tools/wine/tests/net with it (DIR: where build.sh of that folder put them, on a Windows computer; needs the package nisse-wine-engine built)
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
latest() { find out/rpmbuild/RPMS -name "$1-[0-9]*.rpm" | sort -V | tail -1; }
rpmf="$(latest nisse-wine-mono)"
[ -n "$rpmf" ] || { echo "FAIL: the package is not built (tools/rpm/mock-build.sh nisse-wine-mono)"; exit 1; }
files="$(rpm -qlp "$rpmf")"
v="$(rpm -qp --qf '%{VERSION}' "$rpmf")"; m=/usr/share/nisse/wine/mono/wine-mono-$v
for f in bin/libmono-2.0-x86_64.dll bin/libmono-2.0-x86.dll lib/x86_64/wpfgfx_cor3.dll lib/x86/wpfgfx_cor3.dll lib/mono/gac/Windows/10.0.0.0__0738eb9f132ed756/Windows.dll \
    lib/mono/gac/System.Runtime.WindowsRuntime/4.0.0.0__b77a5c561934e089/System.Runtime.WindowsRuntime.dll; do
    grep -qx "$m/$f" <<< "$files" && ok "$f" || bad "the package lacks $m/$f"
done
# Microsoft's own WCF, not Mono's, which is a fourth of its size
for l in System.ServiceModel/4.0.0.0__b77a5c561934e089:5000 System.IdentityModel/4.0.0.0__b77a5c561934e089:700 System.ServiceModel.Channels/4.0.0.0__31bf3856ad364e35:80 System.ServiceModel.Discovery/4.0.0.0__31bf3856ad364e35:200 \
    System.ServiceModel.Routing/4.0.0.0__31bf3856ad364e35:60 System.ServiceModel.Web/4.0.0.0__31bf3856ad364e35:200; do
    d="${l%:*}"; size="$(rpm -qp --qf '[%{FILESIZES} %{FILENAMES}\n]' "$rpmf" | sed -n "s|^\([0-9]*\) $m/lib/mono/gac/$d/[^/]*\.dll$|\1|p")"
    [ "${size:-0}" -gt "${l##*:}000" ] && ok "${d%/*} is Microsoft's own" || bad "${d%/*} has ${size:-no} bytes"
done
# Fedora's build has a stand-in of about 80 KB, which draws nothing
for a in x86_64 x86; do
    size="$(rpm -qp --qf '[%{FILESIZES} %{FILENAMES}\n]' "$rpmf" | sed -n "s|^\([0-9]*\) $m/lib/$a/wpfgfx_cor3.dll$|\1|p")"
    [ "${size:-0}" -gt 3000000 ] && ok "the drawing part of WPF is the real one ($a, $((size / 1048576)) MB)" || bad "the drawing part of WPF ($a) has ${size:-no} bytes: the stand-in"
done
grep -v -E "^/usr/share/(nisse|licenses/nisse-wine-mono)(/|$)" <<< "$files" | grep -q . && bad "files elsewhere: $(grep -v -E '^/usr/share/(nisse|licenses/nisse-wine-mono)' <<< "$files" | head -3)" || ok "nothing where Fedora's Wine looks"
grep -q -E '\.(dbg|pdb)$' <<< "$files" && bad "debug files" || ok "no debug files"
rpm -qp --provides --requires "$rpmf" | grep -q -E 'mono\(|\.dll|\.so' && bad "it offers or asks for libraries: $(rpm -qp --provides --requires "$rpmf" | grep -E 'mono\(|\.dll|\.so' | head -3)" || ok "it offers the system no libraries and asks for none"
grep -q '/usr/share/licenses/nisse-wine-mono/' <<< "$files" && ok "the license texts" || bad "no license text"
[ -f packaging/rpm/nisse-wine-mono/HOLD ] && ok "it is on hold with nisse's Wine" || bad "it is not on hold"
grep -q "^ln -s /usr/share/nisse/wine/mono " packaging/rpm/nisse-wine-engine/nisse-wine-engine.spec && grep -q "^Requires: *nisse-wine-mono = $v$" packaging/rpm/nisse-wine-engine/nisse-wine-engine.spec &&
    ok "nisse's Wine asks for this version and looks for it there" || bad "nisse's Wine does not use it"
echo "size: $(du -h "$rpmf" | cut -f1), installed $(($(rpm -qp --qf '%{SIZE}' "$rpmf") / 1048576)) MB"
if [ "${1:-}" = --live ]; then
    progs="$(realpath "${2:?--live needs the folder with the test programs}")"; engine="$(latest nisse-wine-engine)"
    [ -n "$engine" ] || { echo "FAIL: nisse-wine-engine is not built"; exit 1; }
    w="$(mktemp -d -p "$HOME")"; e="$w/opt/nisse/wine"
    trap '"$e/bin/wineserver" -k 2>/dev/null; rm -rf "$w"' EXIT
    for r in "$rpmf" "$engine"; do rpm2cpio "$r" | (cd "$w" && cpio -idm --quiet); done
    rm -f "$e/share/wine/mono"; ln -s "$w/usr/share/nisse/wine/mono" "$e/share/wine/mono"
    export WINEPREFIX="$w/prefix" WINEDEBUG=-all WINEDLLOVERRIDES="winemenubuilder.exe=d"
    unset DISPLAY WAYLAND_DISPLAY
    timeout 300 "$e/bin/wineboot" -u >/dev/null 2>&1
    for t in refobj winrtref modlock sortversion impersonate remotecall oledb cultures nestedvariant sameid givenback messages; do
        said="$(timeout 120 "$e/bin/wine" "$progs/$t.exe" 2>&1 | tr -d '\r')"
        [ "$(tail -1 <<< "$said")" = PASS ] && ok "$t: as on Windows" || bad "$t: $(grep -v '^ok' <<< "$said" | head -5)"
    done
    if [ -d /usr/share/wine/gecko ] && command -v Xvfb >/dev/null; then
        Xvfb -displayfd 3 -screen 0 1280x800x24 3> "$w/display" 2>/dev/null & xvfb=$!; sleep 2; DISPLAY=":$(cat "$w/display")"; export DISPLAY
        # the first page of a new Windows folder also sets Gecko up
        timeout 300 "$e/bin/wine" "$progs/webexternal.exe" >/dev/null 2>&1
        said="$(timeout 300 "$e/bin/wine" "$progs/webexternal.exe" 2>&1 | tr -d '\r')"
        [ "$(tail -1 <<< "$said")" = PASS ] && ok "webexternal: as on Windows" || bad "webexternal: $(grep -v '^ok' <<< "$said" | head -5)"
        for t in oldpage caret fields loaded latebound fits comevents lateiface pagenumbers pageend; do
            args=(); [ $t = latebound ] && args=(page)
            said="$(timeout 300 "$e/bin/wine" "$progs/$t.exe" "${args[@]}" 2>/dev/null | tr -d '\r' | diff - "tools/wine/tests/net/$t.windows")" && ok "$t: as on Windows" || bad "$t: $(head -5 <<< "$said")"
        done
        # the modes a program can ask for (what is not one of the documented values, and what the control calls itself without any, is other than on Windows on purpose), and the address of a page in the newer ones, without links
        part() { sed -n '/^7000:/,/^12345:/p' | grep -v '^12345'; }
        said="$(timeout 400 "$e/bin/wine" "$progs/docmode.exe" 2>/dev/null | tr -d '\r' | part | diff - <(part < tools/wine/tests/net/docmode.windows))" && ok "docmode: as on Windows" || bad "docmode: $(head -5 <<< "$said")"
        part() { sed -n '/^10000:/,$p' | grep -v 'a link to'; }
        if curl -sfI -m 10 -o /dev/null https://example.com/; then
            said="$(timeout 300 "$e/bin/wine" "$progs/location.exe" 2>/dev/null | tr -d '\r' | part | diff - <(part < tools/wine/tests/net/location.windows))" && ok "location: as on Windows" || bad "location: $(head -5 <<< "$said")"
        else echo "SKIP location: needs https://example.com"; fi
        kill $xvfb; unset DISPLAY
    else echo "SKIP the old web control: needs Gecko in /usr/share/wine/gecko and Xvfb"; fi
    for t in certchain reflect service evidence travel nodomain processes pipeservice services overlap counterset cfgread trust critical listen certhandle byhand; do
        said="$(timeout 120 "$e/bin/wine" "$progs/$t.exe" 2>/dev/null | tr -d '\r' | diff - "tools/wine/tests/net/$t.windows")" && ok "$t: as on Windows" || bad "$t: $(head -5 <<< "$said")"
    done
    said="$(timeout 120 "$e/bin/wine" "$progs/critical32.exe" 2>/dev/null | tr -d '\r' | diff - <("$e/bin/wine" "$progs/critical.exe" 2>/dev/null | tr -d '\r' | sed 's/size of it: 8/size of it: 4/'))" && ok "critical, 32 bits: as with 64" || bad "critical, 32 bits: $(head -5 <<< "$said")"
    said="$(timeout 120 "$e/bin/wine" "$progs/byhand.exe" install 2>/dev/null | tr -d '\r')"; [ "$said" = "the service runs
and stops" ] && ok "a service that can be started by hand runs" || bad "a service that can be started by hand: $said"
    said="$(timeout 120 "$e/bin/wine" "$progs/certhandle32.exe" 2>/dev/null | tr -d '\r' | diff - tools/wine/tests/net/certhandle.windows)" && ok "certhandle, 32 bits: as on Windows" || bad "certhandle, 32 bits: $(head -5 <<< "$said")"
fi
[ "$fail" = 0 ] && { echo "PASS: nisse-wine-mono"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
