#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The experience choice (ledger N-925a, docs/experiences.md): the built nisse-experience RPM and the way the real choices engine drives its manifest.
# Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-experience   (the engine: cargo build -p nisse-choices, in services/)
#   bash tests/rpm/test_nisse_experience.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-experience-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || { echo "FAIL: nisse-experience RPM not found (run tools/rpm/build-rpm.sh nisse-experience)"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-experience /usr/share/nisse/choices.d/20-experience.toml /etc/xdg/autostart/nisse-experience.desktop /usr/libexec/nisse/experience.d; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done

tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
rpm2cpio "$rpmf" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null)
exe="$tmp/usr/bin/nisse-experience"
engine="services/target/debug/nisse-choices"
[ -x "$engine" ] || engine="services/target/release/nisse-choices"
[ -x "$engine" ] || { echo "FAIL: the choices engine is not built (cd services && cargo build -p nisse-choices)"; exit 1; }

# the manifest is valid for the real engine
mf="$tmp/manifests"; mkdir -p "$mf"; cp "$tmp/usr/share/nisse/choices.d/20-experience.toml" "$mf/"
"$engine" validate "$mf" >/dev/null 2>&1 && ok "the engine accepts the manifest" || bad "the engine refuses the manifest: $("$engine" validate "$mf" 2>&1)"
# the labels a person sees
grep -q 'title = "Windows-like Experience"' "$mf/20-experience.toml" && grep -q 'title = "Unix-like Experience"' "$mf/20-experience.toml" && ok "the two options carry their names" || bad "the option names are wrong"
grep -q '^default = "unix-like"' "$mf/20-experience.toml" && ok "the default is Unix-like (nisse as it is)" || bad "the default is not unix-like"

# the engine drives the program: set an answer, apply it, read it back
state="$tmp/state"; answers="$tmp/answers"; mkdir -p "$state" "$answers"
# the manifest's command is /usr/bin/nisse-experience: a copy of the manifest points at the extracted program, with the system file in the scratch folder
sed "s|/usr/bin/nisse-experience|$exe|g" "$mf/20-experience.toml" > "$mf/20-experience.toml.new" && mv "$mf/20-experience.toml.new" "$mf/20-experience.toml"
export NISSE_EXPERIENCE_SYSTEM="$tmp/etc/nisse/experience" NISSE_EXPERIENCE_USER="$tmp/home/a/experience" NISSE_EXPERIENCE_STATE="$tmp/home/a/state" NISSE_EXPERIENCE_HOOKS="$tmp/hooks"
export NISSE_CHOICES_MANIFESTS="$mf"
"$engine" list --json 2>/dev/null | grep -q '"id": "experience"' && ok "the engine lists the choice" || bad "the engine does not list the choice: $("$engine" list --json 2>&1 | head -3)"
[ "$("$exe" system-status)" = "unix-like" ] && ok "before any answer the system's status is the default" || bad "system-status before an answer: $("$exe" system-status)"
"$exe" system windows-like && [ "$("$exe" system-status)" = "windows-like" ] && ok "the system's answer is stored and read back" || bad "the system's answer was not stored"

# two people on one computer
A_USER="$tmp/home/a/experience"; B_USER="$tmp/home/b/experience"
[ "$("$exe" status)" = "windows-like" ] && ok "a person with no choice of their own gets the system's" || bad "person A status: $("$exe" status)"
"$exe" set unix-like
[ "$(NISSE_EXPERIENCE_USER=$B_USER NISSE_EXPERIENCE_STATE="$tmp/home/b/state" "$exe" status)" = "windows-like" ] \
    && [ "$("$exe" status)" = "unix-like" ] && ok "two people keep different experiences" || bad "the two people do not differ"

# the login hook: both people get their own, and the hook sees which
mkdir -p "$tmp/hooks"; printf '#!/bin/sh\necho "$1" >> "$HOME_LOG"\n' > "$tmp/hooks/10-test"; chmod +x "$tmp/hooks/10-test"
export HOME_LOG="$tmp/hook.log"
"$exe" apply >/dev/null && NISSE_EXPERIENCE_USER=$B_USER NISSE_EXPERIENCE_STATE="$tmp/home/b/state" "$exe" apply >/dev/null
[ "$(paste -sd, "$HOME_LOG")" = "unix-like,windows-like" ] && ok "the login hook ran once for each person, with their own experience" || bad "hook log: $(paste -sd, "$HOME_LOG")"
[ "$(cat "$tmp/home/a/state/experience.active")" = "unix-like" ] && [ "$(cat "$tmp/home/b/state/experience.active")" = "windows-like" ] && ok "each person's active experience is recorded" || bad "the active records are wrong"
grep -q "Exec=/usr/bin/nisse-experience apply" "$tmp/etc/xdg/autostart/nisse-experience.desktop" && ok "the autostart entry runs apply at login" || bad "the autostart entry does not run apply"

[ "$fail" -eq 0 ] && { echo "PASS: nisse-experience"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
