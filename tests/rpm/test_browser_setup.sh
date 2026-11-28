#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The default web browser choice (ledger N-507b): the root step against a stand-in for nisse-extras, the shipped defaults file and the manifest.
# Needs only sh and awk. What a real reader (gio mime, xdg-mime) makes of the file is an ISO-level check (tests/iso/test_iso_contents.sh).
#   bash tests/rpm/test_browser_setup.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-extras
script="$d/nisse-browser-setup"
for f in "$script" "$d/choice-browser.toml" "$d/mimeapps.list"; do [ -f "$f" ] || { echo "FAIL missing $f"; exit 1; }; done

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
root="$tmp/root"; mkdir -p "$root/etc/xdg"
log="$tmp/log"
cat > "$tmp/extras" <<'STUB'
#!/bin/sh
echo "nisse-extras $*" >> "$STUB_LOG"
[ -n "${STUB_FAIL:-}" ] && { echo "no network" >&2; exit 1; }
exit 0
STUB
chmod +x "$tmp/extras"
export STUB_LOG="$log" NISSE_ROOT="$root" NISSE_EXTRAS="$tmp/extras"
run() { : > "$log"; sh "$script" "$@"; }

# the shipped file: Chromium for every web key
cp "$d/mimeapps.list" "$root/etc/xdg/mimeapps.list"
[ "$(run status)" = "chromium" ] && ok "the shipped mimeapps.list makes Chromium the default" || bad "shipped default: $(run status)"
for k in x-scheme-handler/http x-scheme-handler/https text/html application/xhtml+xml; do
    grep -qx "$k=chromium-browser.desktop;" "$d/mimeapps.list" || bad "shipped file lacks $k"
done

run firefox || bad "firefox failed"
grep -qx 'nisse-extras ensure firefox' "$log" && ok "picking Firefox installs it first (nisse-extras ensure firefox)" || bad "no ensure: $(cat "$log")"
[ "$(run status)" = "firefox" ] && ok "and then Firefox is the default" || bad "status after firefox"
for k in x-scheme-handler/http x-scheme-handler/https text/html application/xhtml+xml; do
    grep -qx "$k=org.mozilla.firefox.desktop;" "$root/etc/xdg/mimeapps.list" || bad "no $k for firefox"
done
[ "$(grep -c '^x-scheme-handler/https=' "$root/etc/xdg/mimeapps.list")" = 1 ] && ok "each key is there once (no duplicate lines)" || bad "duplicate keys: $(cat "$root/etc/xdg/mimeapps.list")"

run chrome || bad "chrome failed"
grep -qx 'nisse-extras ensure chrome' "$log" && [ "$(run status)" = "chrome" ] && ok "Google Chrome: installed through nisse-extras, then the default" || bad "chrome: $(cat "$log")"
grep -q 'google-chrome.desktop' "$root/etc/xdg/mimeapps.list" && ok "its desktop file name is google-chrome.desktop" || bad "chrome desktop id"

run chromium || bad "chromium failed"
[ ! -s "$log" ] && ok "Chromium needs no install (it is on the image): nothing is asked of nisse-extras" || bad "chromium asked for an install: $(cat "$log")"
[ "$(run status)" = "chromium" ] && ok "and is the default again" || bad "status after chromium"

# a failed install leaves the default as it was and says so
STUB_FAIL=1 run firefox 2>"$tmp/err"; rc=$?
[ "$rc" = 1 ] && grep -q "stays as it is" "$tmp/err" && [ "$(run status)" = "chromium" ] && ok "a failed download exits 1, says so, and the default stays Chromium" || bad "failed install: rc=$rc $(cat "$tmp/err")"

# lines that are not ours stay, and a missing file is made
printf '[Default Applications]\nimage/png=org.kde.gwenview.desktop;\nx-scheme-handler/https=old.desktop;\n\n[Added Associations]\nx-scheme-handler/http=old.desktop;\n' > "$root/etc/xdg/mimeapps.list"
run firefox
grep -qx 'image/png=org.kde.gwenview.desktop;' "$root/etc/xdg/mimeapps.list" && grep -qx '\[Added Associations\]' "$root/etc/xdg/mimeapps.list" && grep -qx 'x-scheme-handler/http=old.desktop;' "$root/etc/xdg/mimeapps.list" && ok "other lines and other sections are left alone" || bad "other lines lost: $(cat "$root/etc/xdg/mimeapps.list")"
rm -f "$root/etc/xdg/mimeapps.list"
[ "$(run status)" = "unset" ] && ok "no file: status says unset" || bad "unset"
run chromium && [ "$(run status)" = "chromium" ] && ok "no file: it is made" || bad "file not made"
printf '[Default Applications]\nx-scheme-handler/https=brave.desktop;\n' > "$root/etc/xdg/mimeapps.list"
[ "$(run status)" = "other" ] && ok "a default that is none of the three reads as other" || bad "other"
run maybe 2>/dev/null; [ "$?" = 2 ] && ok "a bad argument exits 2" || bad "bad argument"

# the manifest
m="$d/choice-browser.toml"
grep -qx 'id = "browser"' "$m" && grep -qx 'kind = "enum"' "$m" && grep -qx 'default = "chromium"' "$m" && ok "the manifest is an enum choice, Chromium by default" || bad "manifest basics"
o="$(sed -n 's/^order = //p' "$m")"
[ -n "$o" ] && [ "$o" -gt 80 ] && [ "$o" -lt 90 ] && ok "its order ($o) is after the options page (80) and before the taskbar pins (90)" || bad "order $o"
grep -q 'google.com/chrome/terms' "$m" && ok "its description carries the Chrome terms notice (the generic page has no Accept dialog)" || bad "no terms notice"
[ "$(grep -c '^\[\[options\]\]' "$m")" = 3 ] && ok "three options: Chromium, Firefox, Google Chrome" || bad "option count"
grep -qx 'boot = false' "$m" && grep -qx 'timeout_secs = 3600' "$m" && ok "not applied at boot, and an hour to download" || bad "timeouts"
engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    dd="$tmp/choices.d"; mkdir -p "$dd"; cp "$m" "$dd/85-browser.toml"
    "$engine" validate "$dd" >/dev/null && ok "the manifest passes nisse-choices validate" || bad "validate rejects the manifest"
fi
[ "$fail" = 0 ] && { echo "PASS: browser setup"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
