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
# a stand-in of the minified bundle with the strings the real one has; END_SNIPPETS is the end page's two pieces as the real bundle has them
# (anaconda-webui 2026: the function that kills the WebUI process, and the button of the progress page's success state)
END_SNIPPETS=';var Qp=()=>{let t=Y.file("/run/anaconda/webui_script.pid",{superuser:"try"}),e;t.read().then(o=>(e=o.trim(),Oe("Killing WebUI process, PID: ",e),Y.spawn(["kill",e]))).catch(o=>Fe("Failed to kill WebUI process, PID: ",e,o.message)).finally(t.close)};x({secondary:e==="success"&&Le.default.createElement(it,{onClick:Qp},Yo(d?"Reboot to installed system":"Exit to live desktop")),title:f,headingLevel:"h2"})'
printf '%s' 'this.label=tO("Welcome"),this.title=tO("Welcome to Fedora Linux")}};Y.format(sf("Fedora linux requires at least $0 of disk space."),x);getButtonLabel:()=>MG("Reinstall Fedora");xc("No existing Fedora Linux system found.");n["os-name"].v.includes("Fedora")'"$END_SNIPPETS" | gzip -9n > "$d/index.js.gz"

out="$(sh "$script" "$d" 2>&1)"; rc=$?
[ "$rc" = 0 ] && ok "it runs and exits 0" || bad "exit $rc: $out"
js="$(zcat "$d/index.js.gz")"
printf '%s' "$js" | grep -qF 'tO("Welcome to nisse")' && ok "the welcome title says nisse" || bad "title: $js"
printf '%s' "$js" | grep -qF 'sf("nisse requires at least $0 of disk space.")' && ok "the disk space hint says nisse" || bad "hint: $js"
printf '%s' "$js" | grep -qF 'MG("Reinstall Fedora")' && ok "the label that names a Fedora already on the disk is kept" || bad "reinstall label changed"
printf '%s' "$js" | grep -qF 'includes("Fedora")' && ok "the code that looks for a Fedora on the disk is not touched" || bad "detection changed"

# N-901f (Bert, 2026-12-21): the success page of a live install offers Restart (and Exit to live desktop only when the installer was opened from the live
# session, not from the install-only start); the stock page had only the exit button. Reboot to installed system stays for a boot ISO.
printf '%s' "$js" | grep -qF 'secondary:e==="success"&&window.__nisseEnd(Le.default,it,Qp,Yo,d,Y)' && ok "the end page's button is replaced by the helper, with the bundle's own React, Button, exit function, translation, system type and cockpit" || bad "end button not patched: $(printf '%s' "$js" | grep -o 'secondary:.\{0,120\}')"
printf '%s' "$js" | grep -qF '/*nisse-end:begin*/window.__nisseEnd=function' && ok "the helper is in the bundle" || bad "no helper in the bundle"
printf '%s' "$js" | grep -qF 'Y.file("/proc/cmdline")' && ok "the bundle reads the kernel line once to know about the install-only start" || bad "no kernel line read"
if command -v node >/dev/null 2>&1; then
    helper="$(printf '%s' "$js" | sed -n 's/.*\(\/\*nisse-end:begin\*\/.*\/\*nisse-end:end\*\/\).*/\1/p')"
    HELPER="$helper" node - <<'NODE' && ok "the helper behaves: live session offers Restart and Exit to live desktop; the install-only start only Restart; a boot ISO keeps Reboot to installed system" || bad "the helper's behavior (node)"
globalThis.window = {};
eval(process.env.HELPER);
const log = [];
const R = { Fragment: "F", createElement: (t, p, ...c) => ({ t, p: p || {}, c: c.flat() }) };
const ck = { spawn: (a, o) => { log.push(a.join(" ")); return { catch() { return this; } }; } };
const x = () => log.push("exit"), tr = s => s;
const texts = e => (e.t === "F" ? e.c : [e]).map(b => b.c[0]);
const click = (e, i) => (e.t === "F" ? e.c : [e])[i].p.onClick();
const fail = m => { console.error(m); process.exit(1); };
window.__nisseInstallOnly = false;
let e = window.__nisseEnd(R, "B", x, tr, false, ck);
if (texts(e).join("|") !== "Restart|Exit to live desktop") fail("live: " + texts(e));
click(e, 0); click(e, 1);
if (log.join(",") !== "systemctl reboot,exit") fail("clicks: " + log);
window.__nisseInstallOnly = true;
e = window.__nisseEnd(R, "B", x, tr, false, ck);
if (texts(e).join("|") !== "Restart") fail("install-only: " + texts(e));
e = window.__nisseEnd(R, "B", x, tr, true, ck);
if (texts(e).join("|") !== "Reboot to installed system" || e.p.onClick !== x) fail("boot iso: " + texts(e));
NODE
fi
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
    grep -qE 'secondary:[A-Za-z_$]+==="success"&&window\.__nisseEnd\(' "$tmp/real.js" && ok "the real bundle's end page uses the helper (Restart in a live install)" || bad "the real bundle's end page is not patched"
    if command -v node >/dev/null 2>&1; then
        cp "$tmp/real.js" "$tmp/real.mjs"; node --check "$tmp/real.mjs" && ok "the patched bundle still parses (node --check)" || bad "patched bundle does not parse"
    fi
fi
[ "$fail" = 0 ] && { echo "PASS: installer text"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
