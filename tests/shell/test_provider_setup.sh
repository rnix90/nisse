#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-921g: the provider choice on the setup page: packaging/rpm/nisse-firstboot/nisse-provider-setup, its templates and its manifest.
set -u
cd "$(dirname "$0")/../.."
script="$PWD/packaging/rpm/nisse-firstboot/nisse-provider-setup"
manifest="$PWD/packaging/rpm/nisse-firstboot/choice-provider.toml"
fail=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=$((fail + 1)); }

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
root="$work/root"
mkdir -p "$root/usr/share/nisse/providers" "$root/etc/nisse"
cp packaging/rpm/nisse-firstboot/providers/*.toml "$root/usr/share/nisse/providers/"
cp packaging/rpm/nisse-local-model/backends.toml "$root/etc/nisse/backends.toml"
run() { NISSE_ROOT="$root" sh "$script" "$@"; }

# status: claude until something else is applied
[ "$(run status)" = claude ] && ok "status says claude before anything is applied" || bad "status before: $(run status)"

# each pick writes its template and remembers the pick
for p in openai google xai api local claude; do
    run "$p" >/dev/null 2>&1; rc=$?
    if [ "$rc" = 0 ] && cmp -s "$root/etc/nisse/backends.toml" "packaging/rpm/nisse-firstboot/providers/$p.toml" && [ "$(run status)" = "$p" ]; then
        ok "$p: the system backends file is its template and status says $p"
    else
        bad "$p: exit $rc, status $(run status)"
    fi
done
[ "$(stat -c %a "$root/etc/nisse/backends.toml")" = 644 ] && ok "the file is readable by every person's daemon (0644)" || bad "mode $(stat -c %a "$root/etc/nisse/backends.toml")"

# what it refuses
for v in nonsense '../etc' '' 'openai;x'; do
    before="$(cat "$root/etc/nisse/backends.toml")"
    run "$v" >/dev/null 2>&1; rc=$?
    { [ "$rc" = 2 ] && [ "$before" = "$(cat "$root/etc/nisse/backends.toml")" ]; } && ok "refused with exit 2 and nothing changed: '$v'" || bad "'$v' gave exit $rc"
done

# a missing template is a failure, never a half-written file
rm "$root/usr/share/nisse/providers/xai.toml"
before="$(cat "$root/etc/nisse/backends.toml")"
run xai >/dev/null 2>&1; rc=$?
{ [ "$rc" = 1 ] && [ "$before" = "$(cat "$root/etc/nisse/backends.toml")" ]; } && ok "a missing template fails and leaves the file alone" || bad "missing template exit $rc"

# every template carries the mark that says the AI picker may replace a file made from it
for t in packaging/rpm/nisse-firstboot/providers/*.toml; do grep -q 'nisse-provider-template' "$t" || bad "$(basename "$t") lacks the template mark"; done
ok "every template carries the template mark"

# the local model in every template is the one the package ships (no drift)
for t in packaging/rpm/nisse-firstboot/providers/*.toml; do
    for key in base_url model; do
        a="$(grep -A4 '^name = "local"' "$t" | grep "^$key = ")"; b="$(grep -A4 '^name = "local"' packaging/rpm/nisse-local-model/backends.toml | grep "^$key = ")"
        [ -n "$a" ] && [ "$a" = "$b" ] || bad "$(basename "$t"): local $key differs from nisse-local-model's"
    done
done
ok "the local model in each template matches nisse-local-model"

# the manifest: the six picks in the agreed order, terms on the cloud ones, with the notice and a link
python3 - "$manifest" <<'PY' && ok "the manifest lists the six picks, with the notice and the vendor's terms" || bad "manifest check failed"
import sys, tomllib
m = tomllib.load(open(sys.argv[1], "rb"))
assert m["id"] == "provider" and m["kind"] == "enum" and m["stage"] == "firstboot" and m["default"] == "claude", m["id"]
vals = [o["value"] for o in m["options"]]
assert vals == ["claude", "openai", "google", "xai", "api", "local"], vals
titles = [o["title"] for o in m["options"]]
assert titles == ["Claude", "OpenAI", "Google", "xAI Grok Build", "Other API Key", "Local Model"], titles
for o in m["options"]:
    t = o.get("terms", "")
    if o["value"] == "local":
        assert t == "", "the local model sends nothing away: no terms"
        continue
    if o["value"] == "claude":
        # the default cannot carry terms (the engine refuses it: it is applied without an Accept), so it says where the work goes and links its terms
        assert t == "" and "are sent to Anthropic" in o["description"] and "https://www.anthropic.com/legal/consumer-terms" in o["description"], "claude"
        continue
    assert "go to" in t or "is sent to" in t or "are sent to" in t, o["value"] + ": the plain notice of where code goes"
    if o["value"] != "api":
        assert "https://" in t, o["value"] + ": the vendor's terms link"
assert "unlocked" in m["options"][2]["terms"] or "remove" in m["options"][2]["terms"], "Google says its guard can be removed"
assert m["apply"]["command"][-1] == "{value}" and m["apply"]["status"][-1] == "status"
assert all(ord(c) < 128 for c in open(sys.argv[1], encoding="utf-8").read()), "ASCII only"
PY
[ "$fail" = 0 ] && echo "PASS: provider setup" || { echo "FAILED: $fail"; exit 1; }
