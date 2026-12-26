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
for f in nisse-install-mode nisse-install-session nisse-install-client nisse-install-mode.service; do [ -f "$dir/$f" ] || { echo "FAIL: $dir/$f does not exist"; exit 1; }; done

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
grep -q 'kwin_wayland' "$s" && grep -q -- '--exit-with-session' "$s" && grep -q 'nisse-install-client' "$s" && grep -q 'liveinst' "$dir/nisse-install-client" && ok "nisse-install-session runs KWin with one client, which starts liveinst, and ends with it" || bad "session script: $(cat "$s")"
grep -q 'plasmashell\|startplasma' "$s" && bad "the install session starts Plasma" || ok "the install session does not start Plasma"
grep -q 'dbus-run-session\|dbus-launch' "$s" && ok "it has its own session bus (the installer needs one)" || bad "no session bus in the install session"

# Found 2026-12-23 booting the real "Install nisse" row (N-901n): the session started and the installer began, then ended within a second, and the login manager
# fell back to its greeter. Anaconda's viewer script (webui-desktop) runs under set -eu, starts the viewer with DISPLAY=$DISPLAY and the environment of the user's
# systemd manager; a bare session sets no DISPLAY (KWin needs --xwayland) and never gives the user manager WAYLAND_DISPLAY (Plasma's startup does), so the script died at once.
grep -q -- '--xwayland' "$s" && ok "KWin runs with Xwayland (the viewer script needs DISPLAY)" || bad "the install session has no --xwayland"
grep -q -- '--exit-with-session /usr/libexec/nisse/nisse-install-client' "$s" && ok "the session's one client is nisse-install-client" || bad "the session does not run the client"
c="$dir/nisse-install-client"
grep -q '^exec ' "$c" && tail -1 "$c" | grep -q '^exec ' && ok "the client ends by exec'ing the installer (the session ends with it)" || bad "the client does not exec the installer last"
fake="$work/fake"; mkdir -p "$fake"; : > "$work/calls"
for cmd in systemctl dbus-update-activation-environment; do
    printf '#!/bin/sh\necho "%s $*" >> "%s"\n' "$cmd" "$work/calls" > "$fake/$cmd"; chmod +x "$fake/$cmd"
done
printf '#!/bin/sh\necho "liveinst" >> "%s"\n' "$work/calls" > "$fake/liveinst"; chmod +x "$fake/liveinst"
notice() { printf '#!/bin/sh\necho notice >> "%s"\nexit %s\n' "$work/calls" "$1" > "$fake/notice"; chmod +x "$fake/notice"; }
notice 0
export NISSE_INSTALL_NOTICE="$fake/notice"
PATH="$fake:$PATH" NISSE_LIVEINST="$fake/liveinst" WAYLAND_DISPLAY=wayland-0 DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/1000 sh "$c"
[ "$(cut -d' ' -f1 "$work/calls" | tr '\n' ' ')" = "systemctl dbus-update-activation-environment notice liveinst " ] && ok "the client hands the display to the user manager and the bus first, shows the notice, then starts the installer" || bad "client calls: $(cat "$work/calls")"
grep -q '^systemctl --user import-environment .*WAYLAND_DISPLAY' "$work/calls" && grep -q '^systemctl --user import-environment .*DISPLAY' "$work/calls" && ok "it imports WAYLAND_DISPLAY and DISPLAY into the user manager" || bad "import-environment: $(cat "$work/calls")"
grep -q '^dbus-update-activation-environment --systemd .*WAYLAND_DISPLAY' "$work/calls" && ok "and into the bus activation environment" || bad "dbus-update-activation-environment: $(cat "$work/calls")"
# a failing helper must not stop the installer
printf '#!/bin/sh\nexit 1\n' > "$fake/systemctl"; : > "$work/calls"
PATH="$fake:$PATH" NISSE_LIVEINST="$fake/liveinst" WAYLAND_DISPLAY=wayland-0 DISPLAY=:0 sh "$c"
grep -qx 'liveinst' "$work/calls" && ok "the installer still starts when the environment handoff fails" || bad "the installer did not start after a failed handoff: $(cat "$work/calls")"
# only the person's Not Now (exit 1) stops the installer (N-901s); a notice that is missing or breaks does not
notice 1; : > "$work/calls"
PATH="$fake:$PATH" NISSE_LIVEINST="$fake/liveinst" sh "$c"; rc=$?
[ "$rc" = 0 ] && ! grep -qx 'liveinst' "$work/calls" && ok "Not Now in the notice: the installer does not start" || bad "Not Now: rc=$rc, $(cat "$work/calls")"
rm "$fake/notice"; : > "$work/calls"
PATH="$fake:$PATH" NISSE_LIVEINST="$fake/liveinst" sh "$c" 2>/dev/null
grep -qx 'liveinst' "$work/calls" && ok "the installer still starts when the notice cannot run" || bad "a notice that cannot run stops the installer"

# the unit
u="$dir/nisse-install-mode.service"
grep -qx 'ConditionKernelCommandLine=nisse.install' "$u" && grep -qx 'After=livesys.service livesys-late.service' "$u" && grep -qx 'Before=display-manager.service' "$u" && grep -qx 'ExecStart=/usr/libexec/nisse/nisse-install-mode' "$u" && ok "the unit runs only with nisse.install on the kernel line, after livesys and before the display manager" || bad "unit: $(cat "$u")"
LC_ALL=C grep -q '[^ -~	]' "$dir"/nisse-install-mode "$dir"/nisse-install-session "$dir"/nisse-install-client "$u" && bad "non-ASCII in an install-mode file" || ok "the install-mode files are ASCII"

[ "$failures" = 0 ] && { echo "PASS: install mode"; exit 0; } || { echo "$failures failed"; exit 1; }
