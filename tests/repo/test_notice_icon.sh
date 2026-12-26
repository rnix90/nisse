#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# A notice's icon exists: five notices named "nisse", which no icon theme has, and showed a blank page (seen 2026-12-26 in the first login's pictures).
set -u
cd "$(dirname "$0")/../.." || exit 1
bad="$(git grep -nE -- '--icon(=|", "| )nisse("| |$)' -- packaging services panel)"
[ -n "$(git ls-files 'assets/art/assistant/hicolor/*/apps/nisse-assistant.png')" ] || bad="$bad nisse-assistant is gone"
[ -z "$bad" ] && echo "PASS: the notices' icon" || { echo "FAIL: an icon that does not exist: $bad"; exit 1; }
