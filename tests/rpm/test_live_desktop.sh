#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-515a, N-901n item 2: the live desktop's "Set Up Your AI" icon (it was "Install Claude Code"). Needs only sh.
#   bash tests/rpm/test_live_desktop.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-welcome
script="$d/nisse-live-desktop"
for f in "$script" "$d/nisse-install-claude-code.desktop" "$d/nisse-live-desktop.desktop" "$d/nisse-claude-setup.desktop" "$d/nisse-claude-setup-autostart.desktop"; do
    [ -f "$f" ] || { echo "FAIL missing $f"; exit 1; }
done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/launchers"; cp "$d/nisse-install-claude-code.desktop" "$tmp/launchers/"

HOME="$tmp/live" NISSE_CMDLINE="ro quiet rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
[ -f "$tmp/live/Desktop/nisse-install-claude-code.desktop" ] && ok "on live media the launcher is put on the desktop" || bad "no launcher on the live desktop"
[ -x "$tmp/live/Desktop/nisse-install-claude-code.desktop" ] && ok "and it is executable (Plasma runs only trusted launchers)" || bad "not executable"
grep -qx 'Name=Set Up Your AI' "$tmp/live/Desktop/nisse-install-claude-code.desktop" && ok "it is called Set Up Your AI, not after one provider" || bad "wrong name"
grep -qx 'Exec=nisse-welcome --claude --pick' "$tmp/live/Desktop/nisse-install-claude-code.desktop" && ok "it opens the list of AIs to pick from, without the login policy" || bad "wrong exec"

echo "# edited by the person" >> "$tmp/live/Desktop/nisse-install-claude-code.desktop"
HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
tail -1 "$tmp/live/Desktop/nisse-install-claude-code.desktop" | grep -q 'edited by the person' && ok "a launcher that is already there is not overwritten" || bad "overwritten"

# N-515e: the live person has no password, so no wallet can be opened for them: it is switched off, or the first browser start opens its wizard
grep -qx 'Enabled=false' "$tmp/live/.config/kwalletrc" && ok "on live media the wallet is switched off for the live person" || bad "no wallet setting on live media"
printf '[Wallet]\nEnabled=true\n' >"$tmp/live/.config/kwalletrc"
HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
grep -qx 'Enabled=true' "$tmp/live/.config/kwalletrc" && ok "a wallet setting that is already there is left alone" || bad "wallet setting overwritten"
# KDE writes its own kwalletrc ([Migration] alreadyMigrated=true) before this script runs (seen in a live session, 2026-12-07): a file
# that does not say Enabled still gets the wallet switched off, and KDE's own group stays
printf '[Migration]\nalreadyMigrated=true\n' >"$tmp/live/.config/kwalletrc"
HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
grep -qx 'Enabled=false' "$tmp/live/.config/kwalletrc" && grep -qx 'alreadyMigrated=true' "$tmp/live/.config/kwalletrc" \
    && ok "a kwalletrc KDE already wrote still gets the wallet switched off" || bad "KDE's own kwalletrc stopped the switch-off: $(tr '\n' ' ' <"$tmp/live/.config/kwalletrc")"
printf '[Migration]\nalreadyMigrated=true\n\n[Wallet]\nFirst Use=false\n' >"$tmp/live/.config/kwalletrc"
HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
[ "$(grep -c '^\[Wallet\]$' "$tmp/live/.config/kwalletrc")" = 1 ] && sed -n '/^\[Wallet\]$/,/^\[/p' "$tmp/live/.config/kwalletrc" | grep -qx 'Enabled=false' \
    && ok "a [Wallet] group without Enabled gets it, in that group" || bad "Enabled=false is not in the one [Wallet] group: $(tr '\n' ' ' <"$tmp/live/.config/kwalletrc")"

# the live person has no password, so a lock screen would ask for one that does not exist (found 2026-12-25: it came after five idle minutes, and the
# lock service only reads the setting again when it is told to)
mkdir -p "$tmp/bin"; printf '#!/bin/sh\necho "$*" >> "%s"\n' "$tmp/bus" > "$tmp/bin/busctl"; chmod +x "$tmp/bin/busctl"
rm -rf "$tmp/live"; PATH="$tmp/bin:$PATH" HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
[ "$(grep -v '^#' "$tmp/live/.config/kscreenlockerrc" 2>/dev/null | tr '\n' ' ')" = "[Daemon] Autolock=false LockOnResume=false " ] && ok "the live session does not lock itself, idle or after sleep" || bad "the live session locks itself"
grep -qx -- '--user call org.freedesktop.ScreenSaver /ScreenSaver org.kde.screensaver configure' "$tmp/bus" 2>/dev/null && ok "the running lock service is told" || bad "the running lock service keeps its old setting"
printf '[Daemon]\nAutolock=true\n' > "$tmp/live/.config/kscreenlockerrc"
PATH="$tmp/bin:$PATH" HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
[ "$(tr '\n' ' ' < "$tmp/live/.config/kscreenlockerrc")" = "[Daemon] Autolock=true " ] && ok "a lock setting that is already there is left alone" || bad "lock setting overwritten"
printf '[Greeter]\nTheme=x\n' > "$tmp/live/.config/kscreenlockerrc"
PATH="$tmp/bin:$PATH" HOME="$tmp/live" NISSE_CMDLINE="rd.live.image" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
grep -qx 'Autolock=false' "$tmp/live/.config/kscreenlockerrc" && grep -qx 'Theme=x' "$tmp/live/.config/kscreenlockerrc" && ok "a file with other lock screen settings gets this one too" || bad "another program's kscreenlockerrc stopped the switch-off"

rm -f "$tmp/bus"
PATH="$tmp/bin:$PATH" HOME="$tmp/installed" NISSE_CMDLINE="ro quiet" NISSE_LIVE_LAUNCHERS="$tmp/launchers" sh "$script"
[ ! -e "$tmp/installed/.config/kscreenlockerrc" ] && [ ! -e "$tmp/bus" ] && ok "an installed system still locks" || bad "switched the lock off on an installed system"
[ ! -e "$tmp/installed/.config/kwalletrc" ] && ok "on an installed system the wallet is left as it is" || bad "wrote a wallet setting on an installed system"
[ ! -e "$tmp/installed/Desktop" ] && ok "on an installed system it does nothing" || bad "created a desktop on an installed system"

grep -qx 'Exec=nisse-welcome --claude --auto' "$d/nisse-claude-setup-autostart.desktop" && ok "the login autostart uses --auto (the policy: once, never live, only when needed)" || bad "autostart exec"
grep -qx 'Exec=nisse-welcome --claude' "$d/nisse-claude-setup.desktop" && ok "the menu entry opens it by hand" || bad "menu exec"
# the window's app id has to match a desktop file, or the taskbar shows no icon (N-516b)
grep -q 'QStringLiteral("nisse-claude-setup")' welcome/src/main.cpp && grep -q 'QStringLiteral("nisse-welcome-tour")' welcome/src/main.cpp && grep -q 'setDesktopFileName' welcome/src/main.cpp && ok "each window sets the desktop file name of its own menu entry (nisse-claude-setup, nisse-welcome-tour)" || bad "desktop file names"
grep -qx 'Exec=nisse-welcome --tour --auto' "$d/nisse-welcome-tour-autostart.desktop" && grep -qx 'Exec=nisse-welcome --tour' "$d/nisse-welcome-tour.desktop" && ok "the tour has its login autostart and its menu entry" || bad "tour desktop files"
for f in nisse-claude-setup nisse-install-claude-code; do grep -qx 'StartupWMClass=nisse-welcome' "$d/$f.desktop" || bad "$f lacks StartupWMClass"; done
[ "$fail" = 0 ] && { echo "PASS: live desktop"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
