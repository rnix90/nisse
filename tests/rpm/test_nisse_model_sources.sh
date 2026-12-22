#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-923b: the source of the baked-in model package (packaging/rpm/nisse-model-qwen3-vl). Static checks, run anywhere: every file the model is made of is
# pinned by sha256 (the manifest, and each blob named by its own digest), the fetch checks them, the package puts them where Ollama's model folder
# expects them, carries the model's license, and has no scriptlet. The built package is checked by tests/rpm/test_nisse_model.sh.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-model-qwen3-vl
spec=$d/nisse-model-qwen3-vl.spec
for f in "$spec" "$d/fetch-sources.sh" "$d/sources.sha256" "$d/nisse-model-qwen3-vl.rpmlintrc"; do
    [ -f "$f" ] && ok "$f exists" || bad "$f is missing"
done
[ -f "$spec" ] || { echo "FAILED: $fail"; exit 1; }
[ "$(grep -c '^[0-9a-f]\{64\}  ' "$d/sources.sha256")" -eq 6 ] && ok "six files are pinned: the manifest and five blobs" || bad "sources.sha256 does not pin six files"
grep -q 'manifest' "$d/sources.sha256" && ok "the manifest is pinned" || bad "no manifest line"
bad_names="$(awk '/blob-/ {print $2}' "$d/sources.sha256" | while read -r n; do h="${n#blob-sha256-}"; sum="$(awk -v n="$n" '$2==n {print $1}' "$d/sources.sha256")"; [ "$h" = "$sum" ] || echo "$n"; done)"
[ -z "$bad_names" ] && ok "each blob is named by its own sha256" || bad "a blob's name is not its sha256: $bad_names"
grep -q "sha256sum" "$d/fetch-sources.sh" && ok "the fetch checks the checksums" || bad "fetch-sources.sh does not check the checksums"
grep -q "^Name:[[:space:]]*nisse-model-qwen3-vl" "$spec" && ok "the package is nisse-model-qwen3-vl" || bad "wrong name"
grep -q "^License:[[:space:]]*Apache-2.0" "$spec" && ok "the license is Apache-2.0" || bad "the license is not Apache-2.0"
grep -q "^Requires:[[:space:]]*nisse-ollama" "$spec" && ok "it requires nisse-ollama" || bad "no Requires nisse-ollama"
grep -q "manifests/registry.ollama.ai/library/qwen3-vl/2b-instruct" "$spec" && ok "the manifest goes where Ollama looks for qwen3-vl:2b-instruct" || bad "wrong manifest path"
grep -q "/blobs/" "$spec" && ok "the blobs go in the blobs folder" || bad "no blobs path"
grep -q "%license" "$spec" && ok "the license text is a %license file" || bad "no %license"
if grep -qE "^%(pre|post|preun|postun|posttrans)[[:space:]]*$" "$spec"; then bad "the package has a scriptlet"; else ok "no scriptlet"; fi
grep -q "^Release:.*nisse" "$spec" && ok "the release says nisse" || bad "the release does not say nisse"
v="$(sed -n 's/^Version:[[:space:]]*//p' "$spec" | head -1)"; n="$(sed -n 's/^Release:[[:space:]]*\([0-9]*\).*/\1/p' "$spec" | head -1)"
grep -qE "^\* .* - $v-$n" "$spec" && ok "the changelog has an entry for $v-$n" || bad "no changelog entry for $v-$n"
[ "$fail" -eq 0 ] && { echo "PASS: nisse-model sources"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
