#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927q: nisse's own DXVK, with swap chains for composition. Run on the build VM after tools/rpm/mock-build.sh nisse-dxvk.
#   test_nisse_dxvk.sh                     what the package holds
#   test_nisse_dxvk.sh --live ENGINE       and the probes of nisse's Wine that draw, on the Wine in ENGINE (needs a Vulkan driver; lavapipe will do)
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(find out/rpmbuild/RPMS -name 'nisse-dxvk-[0-9]*.rpm' | sort -V | tail -1)"
[ -n "$rpmf" ] || { echo "FAIL: the package is not built (tools/rpm/mock-build.sh nisse-dxvk)"; exit 1; }
files="$(rpm -qlp "$rpmf")"; d=/usr/share/nisse/wine/dxvk
for a in x86_64-windows i386-windows; do for f in d3d8 d3d9 d3d10core d3d11 dxgi; do
    grep -qx "$d/$a/$f.dll" <<< "$files" && ok "$a/$f.dll" || bad "no $d/$a/$f.dll"
done; done
grep -qx "$d/version" <<< "$files" && ok "its version" || bad "no version"
grep -v -E "^/usr/share/(nisse|licenses/nisse-dxvk)(/|$)" <<< "$files" | grep -q . && bad "files elsewhere: $(grep -v -E '^/usr/share/(nisse|licenses)' <<< "$files" | head -3)" || ok "nothing where another Wine looks"
[ "$(grep -c '^/usr/share/licenses/nisse-dxvk/LICENSE' <<< "$files")" = 5 ] && ok "the five license texts" || bad "license texts: $(grep licenses <<< "$files")"
rpm -qp --provides --requires "$rpmf" | grep -q -i -E '\.dll|\.so|mingw' && bad "it offers or asks for libraries" || ok "it offers the system no libraries and asks for none"
[ -f packaging/rpm/nisse-dxvk/HOLD ] && ok "it is on hold with nisse's Wine" || bad "it is not on hold"
grep -q "^Requires: *nisse-dxvk$" packaging/rpm/nisse-wine-engine/nisse-wine-engine.spec && ok "nisse's Wine brings it" || bad "nisse's Wine does not ask for it"
grep -q "\"$d\"" services/crates/nisse-winrun/src/graphics.rs && ok "the launcher looks there" || bad "the launcher looks elsewhere"
echo "size: $(du -h "$rpmf" | cut -f1), installed $(($(rpm -qp --qf '%{SIZE}' "$rpmf") / 1048576)) MB"
if [ "${1:-}" = --live ]; then
    w="$(mktemp -d -p "$HOME")"; trap 'rm -rf "$w"' EXIT
    rpm2cpio "$rpmf" | (cd "$w" && cpio -idm --quiet)
    PROBE_DXVK="$w$d" bash tools/wine/probes.sh "${2:?--live needs the folder of the engine}" "$w/work" compswap effects d2dedge d2deffect dctree dcsurface dchandle && ok "swap chains for composition, and surfaces, as on Windows" || bad "the probes"
    PROBE_DXVK="$w$d" xvfb-run -a python3 tools/wine/gaps/tests.py "$2/bin/wine" r5_interop_c && ok "devices and surfaces for the Windows Runtime, as on Windows" || bad "devices and surfaces for the Windows Runtime"
fi
[ "$fail" = 0 ] && { echo "PASS: nisse-dxvk"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
