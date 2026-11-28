#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The installer's wording (ledger N-516): nisse-installer-text rewrites the product words in the Anaconda WebUI's page bundle. Against a stand-in
# bundle (needs only sh and gzip), and, when REAL_BUNDLE_DIR holds the unpacked cockpit/anaconda-webui folder of the real package, against that
# (tools/vm/installer_text_check.sh does this in the build VM).
#   bash tests/rpm/test_installer_text.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
script=packaging/rpm/nisse-installer/nisse-installer-text
[ -f "$script" ] || { echo "FAIL missing $script"; exit 1; }

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
d="$tmp/anaconda-webui"; mkdir -p "$d"
# a stand-in of the minified bundle with the strings the real one has
printf '%s' 'this.label=tO("Welcome"),this.title=tO("Welcome to Fedora Linux")}};Y.format(sf("Fedora linux requires at least $0 of disk space."),x);getButtonLabel:()=>MG("Reinstall Fedora");xc("No existing Fedora Linux system found.");n["os-name"].v.includes("Fedora")' | gzip -9n > "$d/index.js.gz"

out="$(sh "$script" "$d" 2>&1)"; rc=$?
[ "$rc" = 0 ] && ok "it runs and exits 0" || bad "exit $rc: $out"
js="$(zcat "$d/index.js.gz")"
printf '%s' "$js" | grep -qF 'tO("Welcome to nisse")' && ok "the welcome title says nisse" || bad "title: $js"
printf '%s' "$js" | grep -qF 'sf("nisse requires at least $0 of disk space.")' && ok "the disk space hint says nisse" || bad "hint: $js"
printf '%s' "$js" | grep -qF 'MG("Reinstall Fedora")' && ok "the label that names a Fedora already on the disk is kept" || bad "reinstall label changed"
printf '%s' "$js" | grep -qF 'includes("Fedora")' && ok "the code that looks for a Fedora on the disk is not touched" || bad "detection changed"

before="$(zcat "$d/index.js.gz" | md5sum)"; mtime1="$(stat -c %Y "$d/index.js.gz")"
sh "$script" "$d" 2>/dev/null
[ "$(zcat "$d/index.js.gz" | md5sum)" = "$before" ] && ok "running it twice changes nothing" || bad "second run changed the bundle"

sh "$script" "$tmp/nonexistent" && ok "a missing folder is fine (the package is not installed)" || bad "missing folder failed"

# a bundle whose wording changed upstream: say so on stderr, never fail the package transaction
printf '%s' 'nothing known here' | gzip -9n > "$d/index.js.gz"
err="$(sh "$script" "$d" 2>&1 >/dev/null)"; rc=$?
[ "$rc" = 0 ] && printf '%s' "$err" | grep -qi 'not found' && ok "an unknown bundle exits 0 and says which string was not found" || bad "unknown bundle: rc=$rc err=$err"

if [ -n "${REAL_BUNDLE_DIR:-}" ]; then
    r="$tmp/real"; cp -r "$REAL_BUNDLE_DIR" "$r"
    sh "$script" "$r" || bad "the real bundle failed"
    zcat "$r/index.js.gz" > "$tmp/real.js"
    # every occurrence with the 28 characters before it; what stays is the code that looks for a Fedora on the disk, two log lines, the label
    # that names a Fedora already on the disk, and a comment in the bundle
    left="$(grep -o '.\{0,28\}Fedora' "$tmp/real.js" | grep -v -e 'includes("Fedora$' -e 'No existing Fedora$' -e 'Reusable Fedora$' -e 'Reinstall Fedora$' -e '"product": "Fedora$' || true)"
    [ -z "$left" ] && ok "the real bundle: no Fedora wording is left on screen (kept: the label naming a Fedora on the disk, the detection, two log lines, a comment)" || bad "Fedora wording left: $left"
    grep -qF 'Welcome to nisse' "$tmp/real.js" && grep -qF 'nisse requires at least' "$tmp/real.js" && ok "the real bundle says nisse in both places" || bad "real replacements missing"
    if command -v node >/dev/null 2>&1; then
        cp "$tmp/real.js" "$tmp/real.mjs"; node --check "$tmp/real.mjs" && ok "the patched bundle still parses (node --check)" || bad "patched bundle does not parse"
    fi
fi
[ "$fail" = 0 ] && { echo "PASS: installer text"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
