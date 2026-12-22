#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-923a: the source of the baked-in Ollama package (packaging/rpm/nisse-ollama). Static checks, run anywhere: the spec pins one upstream tag and its
# checksum, builds CPU-only, sets the version string, installs the program and its libraries where the program looks for them, ships no GPU runtime
# and no service that starts by itself, and the Release and changelog are in step. The built package is checked by tests/rpm/test_nisse_ollama.sh.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-ollama
spec=$d/nisse-ollama.spec
for f in "$spec" "$d/fetch-sources.sh" "$d/sources.sha256" "$d/needs-network" "$d/nisse-ollama.rpmlintrc"; do
    [ -f "$f" ] && ok "$f exists" || bad "$f is missing"
done
[ -f "$spec" ] || { echo "FAILED: $fail"; exit 1; }

tag="$(sed -n 's/^Version:[[:space:]]*//p' "$spec" | head -1)"
[ -n "$tag" ] && ok "the spec pins version $tag" || bad "no Version"
grep -q "v$tag\|v%{version}" "$d/fetch-sources.sh" && ok "fetch-sources.sh fetches that tag" || bad "fetch-sources.sh does not fetch v$tag"
grep -q "ollama-$tag.tar.gz" "$d/sources.sha256" && ok "sources.sha256 lists the tarball" || bad "sources.sha256 does not list ollama-$tag.tar.gz"
grep -Eq '^[0-9a-f]{64}  ' "$d/sources.sha256" && ok "the checksum is a sha256" || bad "no sha256 checksum"

grep -q "^Name:[[:space:]]*nisse-ollama" "$spec" && ok "the package is nisse-ollama" || bad "wrong name"
grep -q "^Provides:[[:space:]]*ollama = " "$spec" && grep -q "^Conflicts:[[:space:]]*ollama" "$spec" && ok "it provides and conflicts with Fedora's ollama" || bad "no Provides/Conflicts ollama"
grep -q "GOTOOLCHAIN=auto" "$spec" && ok "the build may fetch the Go the source asks for" || bad "no GOTOOLCHAIN=auto"
grep -q "version.Version=%{version}" "$spec" && ok "the version string is set" || bad "the version string is not set (the program would say 0.0.0)"
grep -qE "%\{_bindir\}/ollama" "$spec" && ok "the program goes to /usr/bin" || bad "no /usr/bin/ollama"
grep -qE "%\{_prefix\}/lib/ollama|%\{_libdir\}/ollama" "$spec" && ok "the libraries go where the program looks (next to bin, ../lib/ollama)" || bad "no lib/ollama"
if grep -v '^#' "$spec" | grep -qiE "rocm|hip|cuda|vulkan"; then bad "the spec mentions a GPU runtime"; else ok "no GPU runtime in the spec"; fi
if grep -qE "^%?(post|preun|postun|posttrans).*systemctl|systemctl.*(enable|start)" "$spec"; then bad "a scriptlet starts or enables a service"; else ok "no scriptlet starts a service"; fi
grep -q "^Release:.*nisse" "$spec" && ok "the release says nisse" || bad "the release does not say nisse"
n="$(sed -n 's/^Release:[[:space:]]*\([0-9]*\).*/\1/p' "$spec" | head -1)"
grep -qE "^\* .* - $tag-$n" "$spec" && ok "the changelog has an entry for $tag-$n" || bad "no changelog entry for $tag-$n"
grep -q "^BuildRequires:[[:space:]]*patchelf" "$spec" && grep -q "patchelf --set-rpath" "$spec" && ok "the build directory is taken out of the libraries' runpath" || bad "the runpaths are not rewritten (rpm refuses the package)"
grep -q "sha256sum" "$d/fetch-sources.sh" && ok "the fetch checks the checksum" || bad "fetch-sources.sh does not check the checksum"

[ "$fail" -eq 0 ] && { echo "PASS: nisse-ollama sources"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
