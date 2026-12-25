#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The Win key and the standard folders (ledger N-925d, docs/experiences.md): what can be shown without a Plasma session. Run in the Fedora build VM (needs xdg-user-dirs).
#   bash tests/rpm/test_experience_basics.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

# the Win key: nisse's taskbar has Plasma's own Application Launcher, and nothing of nisse's takes the Meta key alone
grep -q 'panel.addWidget("org.kde.plasma.kickoff")' assets/theme/lookandfeel/layout.js && ok "the taskbar's first widget is Plasma's own Application Launcher (kickoff)" || bad "the layout has no kickoff launcher"
mine="$(grep -rn -I -E '(^|[^A-Za-z+])Meta($|[^A-Za-z+])' assets packaging panel/qml panel/src forks 2>/dev/null | grep -i -E 'shortcut|keys|key=' | grep -v 'Meta+' | grep -vE '^[^:]+:[0-9]+: *(//|#)' || true)"
# the check itself must be able to see a binding: a planted line is found
probe="$(mktemp -d)"; printf 'X-KDE-Shortcuts=Meta\n' > "$probe/p.desktop"
[ -n "$(grep -rn -I -E '(^|[^A-Za-z+])Meta($|[^A-Za-z+])' "$probe" | grep -i -E 'shortcut|keys|key=' | grep -v 'Meta+')" ] && ok "(the check finds a bare Meta binding when there is one)" || bad "the bare-Meta check cannot see a binding"
[ -z "$mine" ] && ok "nothing of nisse's binds the Meta key alone (the one chord it binds is Meta+N for the panel)" || bad "something binds Meta alone: $mine"
grep -rq "X-KDE-Shortcuts=Meta+N" packaging/rpm/nisse-panel/nisse-panel.desktop && ok "the panel's chord is Meta+N" || bad "the panel's chord changed"

# the standard folders: the preset starts the service, and a real xdg-user-dirs-update makes the six
grep -q "^enable xdg-user-dirs.service" packaging/rpm/nisse-release/90-default-user.preset && ok "the user preset enables xdg-user-dirs.service" || bad "xdg-user-dirs.service is not enabled by the preset"
if command -v xdg-user-dirs-update >/dev/null 2>&1; then
    t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
    HOME="$t" XDG_CONFIG_HOME="$t/.config" xdg-user-dirs-update
    missing=""
    for d in Desktop Documents Downloads Music Pictures Videos; do [ -d "$t/$d" ] || missing="$missing $d"; done
    [ -z "$missing" ] && ok "a real first login's xdg-user-dirs-update makes Desktop, Documents, Downloads, Music, Pictures and Videos" || bad "missing:$missing"
else
    echo "note: xdg-user-dirs-update is not installed here; the folders were not made"
fi
[ "$fail" -eq 0 ] && { echo "PASS: experience basics"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
