#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901e: the install-only start. nisse-install-mode (a unit run only when the kernel line has nisse.install, after livesys and before the display
# manager) points the live autologin at a session that runs only the installer; nisse-install-session is that session. No SDDM, no KWin here.
set -u
cd "$(dirname "$0")/../.."
dir="packaging/rpm/nisse-installer"
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }
for f in nisse-install-mode nisse-install-session nisse-install-mode.service; do [ -f "$dir/$f" ] || { echo "FAIL: $dir/$f does not exist"; exit 1; }; done

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
mkdir -p "$work/sessions"
# what livesys writes for the live user (livesys-scripts' livesys-kde)
printf '[Autologin]\nUser=liveuser\nSession=plasma\n' > "$work/sddm.conf"
mkdir -p "$work/rules"
run() { NISSE_LOGIN_CONFS="$work/plasmalogin.conf $work/sddm.conf" NISSE_SESSION_DIR="$work/sessions" NISSE_POLKIT_DIR="$work/rules" sh "$dir/nisse-install-mode" "$@"; }

# Found 2026-12-23 on Bert's USB stick: Fedora 44's live image uses Plasma Login Manager, whose config is /etc/plasmalogin.conf (livesys writes the autologin there when
# plasma-login-manager is installed) and there is NO /etc/sddm.conf, so a script that only knew sddm.conf did nothing and the "Install nisse" row started the live desktop.
rm -f "$work/sddm.conf"
cat > "$work/plasmalogin.conf" << 'PLM'
[Autologin]
# Whether plasmalogin should automatically log back into sessions when they exit
#Relogin=false

# Name of session file for autologin session (if empty try last logged in)
Session=plasma.desktop

# Username for autologin session
User=liveuser


[General]
# Comma-separated list of Linux namespaces for user session to enter
#Namespaces=
PLM
run; rc=$?
[ "$rc" = 0 ] && grep -qx 'Session=nisse-install.desktop' "$work/plasmalogin.conf" && grep -qx 'User=liveuser' "$work/plasmalogin.conf" && [ "$(grep -c '^Session=' "$work/plasmalogin.conf")" = 1 ] && ok "Plasma Login Manager (the real image): its autologin now starts the installer session" || bad "plasmalogin.conf was not changed: $(cat "$work/plasmalogin.conf")"
[ ! -e "$work/sddm.conf" ] && ok "and no sddm.conf was invented" || bad "created an sddm.conf"
rm -f "$work/plasmalogin.conf"
printf '[Autologin]\nUser=liveuser\nSession=plasma\n' > "$work/sddm.conf"
run; rc=$?
[ "$rc" = 0 ] && ok "nisse-install-mode: exit 0" || bad "nisse-install-mode: rc=$rc"
grep -qx 'Session=nisse-install.desktop' "$work/sddm.conf" && grep -qx 'User=liveuser' "$work/sddm.conf" && [ "$(grep -c '^Session=' "$work/sddm.conf")" = 1 ] && ok "the live autologin now starts the install session (the user is unchanged, one Session line)" || bad "sddm.conf: $(cat "$work/sddm.conf")"
d="$work/sessions/nisse-install.desktop"
[ -f "$d" ] && grep -qx 'Exec=/usr/libexec/nisse/nisse-install-session' "$d" && grep -qx 'Name=nisse Installer' "$d" && ok "the session file is written where SDDM looks (a local sessions folder that exists only while installing)" || bad "session file: $(cat "$d" 2>&1)"
cp "$work/sddm.conf" "$work/once.conf"; run; cmp -s "$work/sddm.conf" "$work/once.conf" && ok "a second run changes nothing" || bad "a second run changed the file"
# no autologin section (a machine that is not live): the file is not invented
printf '[General]\nNumlock=on\n' > "$work/sddm.conf"; run
grep -q 'nisse-install' "$work/sddm.conf" && bad "wrote an autologin session into a config that has none: $(cat "$work/sddm.conf")" || ok "a config with no autologin section is left alone (the mode needs the live autologin)"

# the bare session has no polkit prompt (Plasma's agent is not running), and liveinst asks polkit through pkexec: one rule, for the live user and
# that one action, written only for this start
r="$work/rules/10-nisse-install.rules"
[ -f "$r" ] && grep -q 'org.fedoraproject.pkexec.liveinst' "$r" && grep -q 'subject.user == "liveuser"' "$r" && grep -q 'polkit.Result.YES' "$r" && ok "a polkit rule lets the live user run the installer without a prompt (only that action, only the live user)" || bad "polkit rule: $(cat "$r" 2>&1)"
[ "$(grep -c 'action.id' "$r")" = 1 ] && ok "the rule names exactly one action" || bad "the rule names more than one action"
printf '[General]\nNumlock=on\n' > "$work/sddm.conf"; rm -f "$r"; run
[ ! -e "$r" ] && ok "no polkit rule is written on a machine that is not live (no autologin section)" || bad "wrote a polkit rule outside live media"

# the session: a bare compositor with the installer as its one client
s="$dir/nisse-install-session"
grep -q 'kwin_wayland' "$s" && grep -q -- '--exit-with-session' "$s" && grep -q 'liveinst' "$s" && ok "nisse-install-session runs KWin with liveinst as its only client and ends with it" || bad "session script: $(cat "$s")"
grep -q 'plasmashell\|startplasma' "$s" && bad "the install session starts Plasma" || ok "the install session does not start Plasma"
grep -q 'dbus-run-session\|dbus-launch' "$s" && ok "it has its own session bus (the installer needs one)" || bad "no session bus in the install session"

# the unit
u="$dir/nisse-install-mode.service"
grep -qx 'ConditionKernelCommandLine=nisse.install' "$u" && grep -qx 'After=livesys.service livesys-late.service' "$u" && grep -qx 'Before=display-manager.service' "$u" && grep -qx 'ExecStart=/usr/libexec/nisse/nisse-install-mode' "$u" && ok "the unit runs only with nisse.install on the kernel line, after livesys and before the display manager" || bad "unit: $(cat "$u")"
LC_ALL=C grep -q '[^ -~	]' "$dir"/nisse-install-mode "$dir"/nisse-install-session "$u" && bad "non-ASCII in an install-mode file" || ok "the install-mode files are ASCII"

[ "$failures" = 0 ] && { echo "PASS: install mode"; exit 0; } || { echo "$failures failed"; exit 1; }
