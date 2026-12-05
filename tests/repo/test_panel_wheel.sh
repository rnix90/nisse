#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306h: scrolling a page of the panel must not change what passes under the pointer. Plasma's Breeze style gives every
# drop-down a wheel handler that wheelEnabled does not govern, so the panel's drop-downs are all PageComboBox, which turns
# it off; a number box follows wheelEnabled alone.
set -u
cd "$(dirname "$0")/../.."

# the number boxes in these files that do not say "wheelEnabled: false" before their own closing brace
open_boxes() {
    awk '
        FNR == 1 { if (open) print open; open = "" }
        open && /^[ \t]*wheelEnabled:[ \t]*false/ { open = "" }
        open && match($0, /^[ \t]*\}/) && RLENGTH - 1 == depth { print open; open = "" }
        /(^|[ \t])SpinBox[ \t]*\{/ {
            if (open) print open
            match($0, /^[ \t]*/)
            depth = RLENGTH
            open = FILENAME ":" FNR
            if ($0 ~ /wheelEnabled:[ \t]*false/) open = ""
            else if ($0 ~ /\}[ \t]*$/) { print open; open = "" }
        }
        END { if (open) print open }
    ' "$@"
}

# the guard itself: a later item's line must not count for a number box that has closed
fixture="$(mktemp)"
trap 'rm -f "$fixture"' EXIT
printf '    SpinBox {\n        from: 1\n    }\n    PageComboBox {\n        wheelEnabled: false\n    }\n    SpinBox { to: 2 }\n    SpinBox {\n        wheelEnabled: false\n    }\n' > "$fixture"
found="$(open_boxes "$fixture" | sed 's/.*://' | tr '\n' ' ')"
[ "$found" = "1 7 " ] || { echo "FAIL the guard misses number boxes: it found lines '$found' of the fixture, expected '1 7 '"; exit 1; }

bare="$(grep -nE '(^|[^A-Za-z])ComboBox[[:space:]]*\{' panel/qml/*.qml | grep -v 'PageComboBox\.qml')"
bad="$(open_boxes panel/qml/*.qml)"
[ -z "$bare$bad" ] && { echo "PASS: no drop-down or number box in the panel follows the wheel"; exit 0; }
[ -n "$bare" ] && echo "$bare" | sed 's/^/FAIL use PageComboBox: /'
[ -n "$bad" ] && echo "$bad" | sed 's/^/FAIL no wheelEnabled: false /'
exit 1
