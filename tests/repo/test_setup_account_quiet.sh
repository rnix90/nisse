#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-306g: the first-boot setup's temporary account runs nothing meant for a person. Every autostart entry and user service a
# nisse package ships must be switched off in that account's home (the fork's tmpfiles), or a later package slips through.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 1
conf=forks/nisse-setup/files/nisse-setup-tmpfiles.conf.in
home=/run/nisse-setup
fails=0
bad() { echo "FAIL $*"; fails=$((fails + 1)); }

hidden() { grep -qE "^f[+]? $home/\.config/autostart/$1 .*Hidden=true" "$conf"; }
masked() { grep -qE "^L[+]? $home/\.config/systemd/user/$1 .* /dev/null\$" "$conf"; }

autostarts="$(grep -hoE '%\{_sysconfdir\}/xdg/autostart/[A-Za-z0-9._-]+\.desktop' packaging/rpm/*/*.spec | sed 's|.*/||' | sort -u)"
units="$(grep -hoE '%\{_userunitdir\}/[A-Za-z0-9_@-]+\.service( |$)' packaging/rpm/*/*.spec | sed 's|.*/||; s| *$||' | sort -u)"
[ -n "$autostarts" ] || bad "found no autostart entry in any spec: the test looks in the wrong place"
[ -n "$units" ] || bad "found no user service in any spec: the test looks in the wrong place"

for entry in $autostarts org.kde.kdeconnect.daemon.desktop org.kde.discover.notifier.desktop; do
    hidden "$entry" || bad "$entry still starts in the setup account"
done
for unit in $units; do
    masked "$unit" || bad "$unit can still start in the setup account"
done
# the wizard's own entry must stay
hidden nisse-setup.desktop && bad "the setup's own autostart entry is hidden"

[ "$fails" = 0 ] || { echo "$fails failure(s)"; exit 1; }
echo "PASS: the setup account starts none of: $(echo $autostarts $units)"
