#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306h: the desktop's style lets the wheel change a drop-down or number box, so scrolling a page of the panel changed
# whatever passed under the pointer. Every one in the panel turns that off.
set -u
cd "$(dirname "$0")/../.."
bad="$(awk '
    FNR == 1 { if (open) print open; open = "" }
    open && /^[ \t]*wheelEnabled:[ \t]*false/ { open = "" }
    /(^|[ \t])(ComboBox|SpinBox)[ \t]*\{/ {
        if (open) print open
        open = FILENAME ":" FNR
        if ($0 ~ /wheelEnabled:[ \t]*false/) open = ""
    }
    END { if (open) print open }
' panel/qml/*.qml)"
[ -z "$bad" ] && { echo "PASS: no drop-down or number box in the panel follows the wheel"; exit 0; }
echo "$bad" | sed 's/^/FAIL no wheelEnabled: false /'
exit 1
