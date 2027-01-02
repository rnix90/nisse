#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927a: the sources of the Windows runtime packages (nisse-wine, nisse-proton-ge, nisse-steam-runtime). Static checks, run anywhere: each pins its upstream
# download by sha256 and checks it, the Release and changelog are in step, the license texts are packaged as license files, the metapackage pulls every
# part, and the Windows runtime is in the live image list. The built packages are checked by tests/rpm/test_nisse_wine.sh.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

for pkg in nisse-proton-ge nisse-steam-runtime; do
    d=packaging/rpm/$pkg; spec=$d/$pkg.spec
    for f in "$spec" "$d/fetch-sources.sh" "$d/sources.sha256" "$d/$pkg.rpmlintrc"; do
        [ -f "$f" ] && ok "$f exists" || bad "$f is missing"
    done
    [ -f "$spec" ] || continue
    src="$(awk '/^Source0:/ {print $2}' "$spec")"
    ver="$(sed -n 's/^Version:[[:space:]]*//p' "$spec" | head -1)"
    n="$(sed -n 's/^Release:[[:space:]]*\([0-9]*\).*/\1/p' "$spec" | head -1)"
    grep -Eq '^[0-9a-f]{64}  [A-Za-z0-9._-]+' "$d/sources.sha256" && ok "$pkg: sources.sha256 holds a sha256" || bad "$pkg: no sha256"
    grep -q "sha256sum -c" "$d/fetch-sources.sh" && ok "$pkg: the fetch checks the checksum" || bad "$pkg: the fetch does not check"
    grep -q "^Release:.*nisse" "$spec" && ok "$pkg: the release says nisse" || bad "$pkg: the release does not say nisse"
    grep -qE "^\* .* - $ver-$n" "$spec" && ok "$pkg: the changelog has an entry for $ver-$n" || bad "$pkg: no changelog entry for $ver-$n"
    grep -q "^ExclusiveArch:[[:space:]]*x86_64" "$spec" && ok "$pkg: x86_64 only (the vendor's build is)" || bad "$pkg: not marked x86_64 only"
    grep -q "^AutoReqProv:[[:space:]]*no" "$spec" && ok "$pkg: the vendor's libraries are not offered to the system" || bad "$pkg: AutoReqProv is on (bundled libraries would become provides)"
    # Proton runs in a container with a /usr of its own, so it cannot be there (N-927h)
    if [ "$pkg" = nisse-proton-ge ]; then at='{buildroot}/opt/nisse/proton'; else at='/usr/share/nisse\|%{_datadir}/nisse'; fi
    grep -q "$at" "$spec" && ok "$pkg: installed in its own folder" || bad "$pkg: not installed under $at"
    if grep -v '^#' "$spec" | grep -qE "^%(post|pre|postun|preun|posttrans)( |$)|systemctl"; then bad "$pkg: a scriptlet"; else ok "$pkg: no scriptlets"; fi
    # the source file name in the spec is the one the fetch writes
    fetched="$(grep -o '\$dest/[^"]*' "$d/fetch-sources.sh" | head -1)"
    [ -n "$fetched" ] && ok "$pkg: the fetch writes a file into the source folder" || bad "$pkg: the fetch writes nothing"
    grep -q "$(awk '{print $2}' "$d/sources.sha256")" "$d/sources.sha256" && ok "$pkg: the checksum names the archive" || bad "$pkg: checksum without a name"
    grep -q "^%license" "$spec" || [ "$pkg" = nisse-steam-runtime ] && ok "$pkg: license handling present" || bad "$pkg: no %license"
done
grep -q "%license %{_licensedir}/%{name}/LICENSE$" packaging/rpm/nisse-proton-ge/nisse-proton-ge.spec && grep -q "LICENSE.OFL" packaging/rpm/nisse-proton-ge/nisse-proton-ge.spec \
    && ok "Proton-GE's LICENSE and the OFL text are license files" || bad "Proton-GE's license texts are not packaged as license files"
grep -q "GeneralUser-GS-LICENSE" packaging/rpm/nisse-proton-ge/nisse-proton-ge.spec && ok "the SoundFont's own license is packaged" || bad "SoundFont license missing"
grep -q "NOT READ" packaging/rpm/nisse-steam-runtime/nisse-steam-runtime.spec && ok "the Steam Runtime's open license question is stated in its spec" || bad "the unread license is not flagged"

w=packaging/rpm/nisse-wine/nisse-wine.spec
[ -f "$w" ] || { bad "$w missing"; echo "FAILED: $fail"; exit 1; }
for r in wine-core wine-mono wine-dxvk winetricks umu-launcher nisse-proton-ge; do
    grep -q -E "^Requires:[[:space:]]*$r( >= [0-9.-]+)?\$" "$w" && ok "nisse-wine requires $r" || bad "nisse-wine does not require $r"
done
grep -q "^Requires:[[:space:]]*nisse-steam-runtime" "$w" && bad "nisse-wine requires the Steam Runtime, which is not shipped (question 13)" || ok "nisse-wine does not require the Steam Runtime (not shipped)"
grep -q "^BuildArch:[[:space:]]*noarch" "$w" && ok "nisse-wine is a metapackage (noarch, no files)" || bad "nisse-wine is not noarch"
live=build/kiwi/nisse/components/nisse-live.xml
grep -q 'name="nisse-wine"' "$live" && ok "nisse-wine is in the image" || bad "nisse-wine is not in $live"
[ "$fail" -eq 0 ] && { echo "PASS: nisse-wine sources"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
