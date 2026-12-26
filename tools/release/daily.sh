#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Publishes a test build to the daily channel, from the computer where `gh` is signed in: the build VM signs (its key never leaves it), only what is new crosses over, and that
# goes to GitHub. Bert's standing yes covers daily, not stable (2026-12-26). The packages must be built and the commit pushed.
#   tools/release/daily.sh            prepare, fetch what is new, upload
#   tools/release/daily.sh --dry-run  prepare, and say what would be sent
set -euo pipefail
cd "$(dirname "$0")/../.."
vm=tools/build/vm.sh
[ -z "$(git status --porcelain)" ] || { echo "daily.sh: there are changes that are not committed, and the packages name the commit as their source" >&2; exit 1; }
commit="$(git rev-parse HEAD)"
"$vm" sync
# a package whose spec is newer than its newest build would go out as the old one
"$vm" ssh "cd ~/nisse && python3 tools/release/check_built.py && GNUPGHOME=~/.nisse-keys/daily NISSE_COMMIT=$commit python3 tools/release/publish.py prepare daily \"\$(cat ~/.nisse-keys/daily.id)\"" < /dev/null
work="${NISSE_PUBLISH_DIR:-${TEMP:-/tmp}/nisse-publish}"
rm -rf "$work"; mkdir -p "$work/assets"
"$vm" ssh 'cd ~/nisse/out/publish/daily && tar -cf - site manifest.json notes.md commit' < /dev/null | tar -C "$work" -xf -
out="$work"; command -v cygpath > /dev/null && out="$(cygpath -m "$work")"
new="$(python tools/release/publish.py missing daily --out "$out" | tr -d '\r')"
echo "new: $(grep -c . <<< "$new" || true) files"; echo "$new"
[ "${1:-}" = --dry-run ] && exit 0
if [ -n "$new" ]; then "$vm" ssh "cd ~/nisse/out/publish/daily/assets && tar -cf - $(tr '\n' ' ' <<< "$new")" < /dev/null | tar -C "$work/assets" -xf -; fi
python tools/release/publish.py upload daily --yes --out "$out"
rm -rf "$work"
