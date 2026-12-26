#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927a: the built Windows runtime packages. Run in the Fedora build VM after: tools/rpm/mock-build.sh umu-launcher nisse-steam-runtime nisse-proton-ge nisse-wine
#   tests/rpm/test_nisse_wine.sh           the packages' contents (no install)
#   tests/rpm/test_nisse_wine.sh --live    also install them (with sudo) and run what can run without a Windows program: wine, winetricks, umu-run, Proton's script
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
newest() { find out/rpmbuild/RPMS -name "$1-[0-9]*.rpm" ! -name '*.src.rpm' | sort -V | tail -1; }
umu="$(newest umu-launcher)"; srt="$(newest nisse-steam-runtime)"; ge="$(newest nisse-proton-ge)"; wine="$(newest nisse-wine)"
for r in "$umu" "$srt" "$ge" "$wine"; do [ -n "$r" ] && ok "built: $(basename "$r") ($(du -h "$r" | cut -f1))" || bad "a package is not built"; done
[ -n "$umu$srt$ge$wine" ] && [ "$fail" -eq 0 ] || { echo "FAILED: $fail"; exit 1; }

lst() { rpm -qlp "$1" 2>/dev/null; }
lst "$umu" | grep -qx /usr/bin/umu-run && ok "umu-launcher has umu-run" || bad "no umu-run"
lst "$umu" | grep -q '/usr/share/licenses/umu-launcher/LICENSE' && ok "umu-launcher has its license file" || bad "no umu license"
rpm -qp --requires "$umu" | grep -q 'python3-pyzstd' && rpm -qp --requires "$umu" | grep -q 'python3-urllib3' && ok "umu-launcher uses Fedora's pyzstd and urllib3" || bad "umu requires lack pyzstd or urllib3"

lst "$ge" | grep -q '^/opt/nisse/proton/GE-Proton[0-9-]*-x86_64/proton$' && ok "Proton-GE's proton script is installed" || bad "no proton script"
lst "$ge" | grep -q 'x86_64/toolmanifest.vdf$' && ok "its toolmanifest is there" || bad "no toolmanifest"
lst "$ge" | grep -q 'x86_64/files/bin/wine$' && ok "its Wine is there" || bad "no wine"
for f in LICENSE LICENSE.OFL GeneralUser-GS-LICENSE.txt; do lst "$ge" | grep -qx "/usr/share/licenses/nisse-proton-ge/$f" && ok "license file $f" || bad "no license file $f"; done
[ "$(rpm -qp --provides "$ge" | grep -c '\.so')" = 0 ] && ok "Proton-GE offers no libraries to the system" || bad "Proton-GE provides libraries (they would shadow Fedora's)"
rpm -qp --requires "$ge" | grep -vE '^rpmlib|^/bin/sh|^/usr/bin/env' | grep -q . && bad "Proton-GE requires system libraries: $(rpm -qp --requires "$ge" | grep -vE '^rpmlib' | head -3 | tr '\n' ' ')" || ok "Proton-GE requires nothing from the system"

lst "$srt" | grep -q 'SteamLinuxRuntime_4/_v2-entry-point$' && ok "the Steam Runtime's entry point is installed" || bad "no entry point"
lst "$srt" | grep -q 'SteamLinuxRuntime_4/toolmanifest.vdf$' && ok "its toolmanifest is there" || bad "no toolmanifest"
lst "$srt" | grep -q 'pressure-vessel/bin/pressure-vessel-wrap$' && ok "pressure-vessel is there" || bad "no pressure-vessel"
rpm -qp --requires "$srt" | grep -vE '^rpmlib' | grep -q . && bad "the Steam Runtime requires system libraries" || ok "the Steam Runtime requires nothing from the system"

for r in wine-core wine-mono wine-dxvk winetricks umu-launcher "nisse-proton-ge >= 11.19-2" mingw64-win-iconv mingw32-win-iconv mingw32-libgcc; do
    rpm -qp --requires "$wine" | grep -qx "$r" && ok "nisse-wine requires $r" || bad "nisse-wine does not require $r"
done
rpm -qp --requires "$wine" | grep -qx nisse-steam-runtime && bad "nisse-wine requires the Steam Runtime, which is not shipped" || ok "nisse-wine does not require the Steam Runtime (not shipped)"
echo "sizes: umu $(du -h "$umu" | cut -f1), Proton-GE $(du -h "$ge" | cut -f1) (installed $(( $(rpm -qp --qf '%{SIZE}' "$ge") / 1048576 )) MB), Steam Runtime $(du -h "$srt" | cut -f1) (installed $(( $(rpm -qp --qf '%{SIZE}' "$srt") / 1048576 )) MB)"

if [ "${1:-}" = "--live" ]; then
    sudo dnf -y install "$umu" "$ge" "$wine" >/tmp/nisse-wine-install.log 2>&1 && ok "the packages install together with Fedora's Wine parts" || { bad "the install failed: $(tail -3 /tmp/nisse-wine-install.log)"; echo "FAILED: $fail"; exit 1; }
    rpm -V umu-launcher nisse-proton-ge nisse-wine >/tmp/nisse-wine-verify.log 2>&1 && ok "rpm -V is clean" || bad "rpm -V: $(head -3 /tmp/nisse-wine-verify.log)"
    wine --version >/dev/null 2>&1 && ok "wine runs: $(wine --version 2>/dev/null)" || bad "wine does not run"
    winetricks --version >/dev/null 2>&1 && ok "winetricks runs" || bad "winetricks does not run"
    umu-run --help >/dev/null 2>&1 && ok "umu-run runs" || bad "umu-run does not run"
    p="$(ls -d /opt/nisse/proton/GE-Proton*-x86_64)"
    python3 -c "import sys; sys.exit(0 if open('$p/proton').read(200).startswith('#!') else 1)" && ok "Proton's script is a script" || bad "proton is not a script"
    # a Windows program through plain Wine, with a throwaway prefix: no display needed for a console program
    pfx="$(mktemp -d)"
    out="$(WINEPREFIX="$pfx" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree=;winemenubuilder.exe=d" timeout 120 wine cmd /c "echo nisse-wine-works" 2>&1 | tr -d '\r' | tail -1)"
    [ "$out" = "nisse-wine-works" ] && ok "a Windows command ran in a fresh prefix: $out" || bad "wine cmd gave: $out"
    rm -rf "$pfx"
fi
[ "$fail" -eq 0 ] && { echo "PASS: nisse-wine"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
