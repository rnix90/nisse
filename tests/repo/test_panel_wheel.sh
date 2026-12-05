#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306h: scrolling a page of the panel must not change what passes under the pointer. Plasma's Breeze style gives every
# drop-down a wheel handler that wheelEnabled does not govern, so the panel's drop-downs are all PageComboBox, which turns
# it off; a number box follows wheelEnabled alone.
set -u
cd "$(dirname "$0")/../.."
bare="$(grep -nE '(^|[^A-Za-z])ComboBox[[:space:]]*\{' panel/qml/*.qml | grep -v 'PageComboBox\.qml')"
bad="$(awk '
    FNR == 1 { if (open) print open; open = "" }
    open && /^[ \t]*wheelEnabled:[ \t]*false/ { open = "" }
    /(^|[ \t])SpinBox[ \t]*\{/ {
        if (open) print open
        open = FILENAME ":" FNR
        if ($0 ~ /wheelEnabled:[ \t]*false/) open = ""
    }
    END { if (open) print open }
' panel/qml/*.qml)"
[ -z "$bare$bad" ] && { echo "PASS: no drop-down or number box in the panel follows the wheel"; exit 0; }
[ -n "$bare" ] && echo "$bare" | sed 's/^/FAIL use PageComboBox: /'
[ -n "$bad" ] && echo "$bad" | sed 's/^/FAIL no wheelEnabled: false /'
exit 1
