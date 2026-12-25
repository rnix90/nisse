#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# A preset file only says what should be enabled. The package has to ask for it when it is installed (%systemd_post, or %systemd_user_post for a unit of the
# person's session), or nothing ever does: nisse-shell shipped a preset and no scriptlet, and no installed computer would have started in AI Native (found
# 2026-12-25 on a fresh install; every live check had switched it on by hand).
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 1
fails=0
seen=0
bad() { echo "FAIL $*"; fails=$((fails + 1)); }
for preset in packaging/rpm/*/*.preset; do
    dir="$(dirname "$preset")"
    name="$(basename "$preset")"
    # nisse-release carries Fedora's own preset files, for units of other packages
    case "$dir" in packaging/rpm/nisse-release) continue ;; esac
    spec="$dir/$(basename "$dir").spec"
    source="$(sed -n "s/^\(Source[0-9]*\):.*[[:space:]]$name\$/\1/p" "$spec" | tr '[:lower:]' '[:upper:]')"
    where="$(grep -F "$name" "$spec"; [ -n "$source" ] && grep -F "%{$source}" "$spec")"
    if printf '%s\n' "$where" | grep -qE '_userpresetdir|systemd/user-preset'; then macro=systemd_user_post; else macro=systemd_post; fi
    for unit in $(sed -n 's/^enable //p' "$preset"); do
        case "$unit" in snapper-cleanup.timer) continue ;; esac   # snapper's own unit: checked on the image instead
        seen=$((seen + 1))
        grep -qE "^%$macro (.* )?$unit( |\$)" "$spec" || bad "$spec ships $name, which enables $unit, but never runs %$macro for it"
    done
done
[ "$seen" -ge 15 ] || bad "found only $seen units in presets: the test looks in the wrong place"
[ "$fails" = 0 ] || { echo "$fails failure(s)"; exit 1; }
echo "PASS: every preset of a nisse package is applied when it is installed ($seen units)"
