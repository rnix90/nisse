#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Every Dialog in nisse's QML sets its own padding, and terms in a scroller keep clear of the scroll bar. The desktop style indents only the title,
# so without it the text touches the box's edge (Bert, 2026-12-21 on the options page, and again 2026-12-26 on the questions page of first setup:
# the first fix was made in one file and the other boxes were missed, so this looks at all of them).
set -u
cd "$(dirname "$0")/../.." || exit 1
failures=0
ok() { echo "ok: $1"; }
bad() { echo "FAIL: $1"; failures=$((failures + 1)); }
seen=0
while IFS= read -r file; do
    while IFS=: read -r line _; do
        seen=$((seen + 1))
        block="$(tr -d '\r' < "$file" | awk -v from="$line" 'NR == from { match($0, /^ */); indent = RLENGTH } NR >= from { print } NR > from && match($0, /^ *}/) && RLENGTH == indent + 1 { exit }')"
        where="$file: $(printf '%s\n' "$block" | sed -n 's/^ *id: *//p' | head -1)"
        printf '%s\n' "$block" | grep -q '^ *padding: ' && ok "$where has padding" || bad "$where has no padding, so its text touches the edges"
        if printf '%s\n' "$block" | grep -q 'ScrollView {'; then
            printf '%s\n' "$block" | grep -q 'width: .*availableWidth - ' && ok "$where keeps its text clear of the scroll bar" || bad "$where runs its text under the scroll bar"
        fi
    done < <(grep -nE '^ *Dialog \{' "$file")
done < <(git ls-files '*.qml' | grep -v '/tests/' | xargs grep -lE '^ *Dialog \{')
[ "$seen" -ge 5 ] && ok "$seen dialogs looked at" || bad "only $seen dialogs found: the search is broken"
[ "$failures" = 0 ] && echo "PASS: dialog padding" || { echo "$failures failed"; exit 1; }
