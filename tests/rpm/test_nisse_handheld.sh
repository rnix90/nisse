#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Handheld mode (ledger N-940c, docs/handheld.md): the package's files, the session switch that writes the login manager's file, the setup script, Steam's Switch to Desktop,
# the rearm at desktop login and Return to Handheld, all against stand-in programs. Run in the build VM after: tools/rpm/build-rpm.sh nisse-handheld
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(ls -v out/rpmbuild/RPMS/noarch/nisse-handheld-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || { echo "FAIL: build nisse-handheld first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/libexec/nisse/nisse-handheld-select /usr/libexec/nisse/nisse-handheld-setup /usr/libexec/nisse/nisse-handheld-session /usr/libexec/nisse/nisse-handheld-rearm /usr/libexec/nisse/nisse-handheld-return /usr/bin/steamos-session-select /usr/share/wayland-sessions/nisse-handheld.desktop /usr/share/applications/nisse-handheld-return.desktop /etc/xdg/autostart/nisse-handheld-rearm.desktop /usr/share/polkit-1/actions/org.nisse.handheld.policy /usr/share/nisse/choices.d/97-handheld.toml; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
rpm -qRp "$rpmf" | grep -q '^gamescope' && ok "it needs gamescope" || bad "no gamescope requirement"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
rpm2cpio "$rpmf" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null)
sel="$tmp/usr/libexec/nisse/nisse-handheld-select"
setup="$tmp/usr/libexec/nisse/nisse-handheld-setup"
bin="$tmp/bin"; mkdir -p "$bin" "$tmp/root"
export NISSE_ROOT="$tmp/root"
conf="$NISSE_ROOT/etc/plasmalogin.conf.d/50-nisse-handheld.conf"

# the switch writes the login manager's file for the person who asked, and only that
[ "$(sh "$sel" status)" = off ] && ok "nothing written: off" || bad "status of nothing"
NISSE_HANDHELD_USER=bert sh "$sel" handheld >/dev/null && grep -qx 'User=bert' "$conf" && grep -qx 'Session=nisse-handheld' "$conf" && grep -qx 'Relogin=true' "$conf" && grep -qx '\[Autologin\]' "$conf" && ok "handheld: bert is signed in to the Handheld session" || bad "handheld file wrong: $(cat "$conf" 2>/dev/null)"
[ "$(sh "$sel" status)" = handheld ] && ok "status reads handheld" || bad "status handheld"
NISSE_HANDHELD_USER=bert sh "$sel" desktop >/dev/null && grep -qx 'Session=plasma' "$conf" && ok "desktop: the base session instead" || bad "desktop file wrong"
[ "$(sh "$sel" status)" = desktop ] && ok "status reads desktop" || bad "status desktop"
sh "$sel" off >/dev/null; [ ! -e "$conf" ] && [ "$(sh "$sel" status)" = off ] && ok "off removes the file" || bad "off"
getent_bin="$bin/getent"; printf '#!/bin/sh\necho "alice:x:1001:1001::/home/alice:/bin/bash"\n' > "$getent_bin"; chmod +x "$getent_bin"
PATH="$bin:$PATH" PKEXEC_UID=1001 sh "$sel" handheld >/dev/null && grep -qx 'User=alice' "$conf" && ok "pkexec's caller is the person (PKEXEC_UID)" || bad "PKEXEC_UID not used"
sh "$sel" off >/dev/null
for badname in 'root' 'bad name' 'x;rm' 'A' '-x' ''; do
    NISSE_HANDHELD_USER="$badname" sh "$sel" handheld >/dev/null 2>&1; rc=$?
    { [ "$rc" -ne 0 ] && [ ! -e "$conf" ]; } && ok "refused as the person: '$badname'" || bad "accepted '$badname'"
done
sh "$sel" bogus >/dev/null 2>&1; [ $? -eq 2 ] && ok "an unknown action is refused" || bad "unknown action"
printf '#!/bin/sh\nexit 1\n' > "$bin/fail"

# the setup script: on needs Steam (outside the test root), records state, off undoes both
cat > "$bin/select" <<'STUB'
#!/bin/sh
echo "$*" >> "$STUB_DIR/select-calls"
STUB
chmod +x "$bin/select"; export STUB_DIR="$tmp/stub"; mkdir -p "$STUB_DIR"
[ "$(sh "$setup" status)" = off ] && ok "setup: off to begin with" || bad "setup status"
NISSE_HANDHELD_SELECT="$bin/select" sh "$setup" on >/dev/null && [ "$(sh "$setup" status)" = on ] && grep -qx 'handheld' "$STUB_DIR/select-calls" && ok "setup on: signs in to Handheld and remembers it" || bad "setup on"
NISSE_HANDHELD_SELECT="$bin/select" sh "$setup" off >/dev/null && [ "$(sh "$setup" status)" = off ] && tail -1 "$STUB_DIR/select-calls" | grep -qx off && ok "setup off: stops it and remembers" || bad "setup off"
sh "$setup" maybe >/dev/null 2>&1; [ $? -eq 2 ] && ok "setup refuses an unknown value" || bad "setup unknown"
unset NISSE_ROOT
PATH="$bin:/usr/bin:/bin" NISSE_HANDHELD_SELECT="$bin/select" sh -c "command -v steam >/dev/null 2>&1" ; has_steam=$?
if [ "$has_steam" -ne 0 ]; then
    NISSE_HANDHELD_SELECT="$bin/select" sh "$setup" on >/dev/null 2>&1; [ $? -eq 1 ] && ok "setup on without Steam installed is refused" || bad "setup on without Steam"
fi

# Steam's Switch to Desktop: the desktop is chosen through pkexec, then this session ends
cat > "$bin/pkexec" <<'STUB'
#!/bin/sh
echo "pkexec $*" >> "$STUB_DIR/calls"
STUB
cat > "$bin/loginctl" <<'STUB'
#!/bin/sh
echo "loginctl $*" >> "$STUB_DIR/calls"
STUB
chmod +x "$bin/pkexec" "$bin/loginctl"; rm -f "$STUB_DIR/calls"
shim="$tmp/usr/bin/steamos-session-select"
NISSE_PKEXEC="$bin/pkexec" NISSE_LOGINCTL="$bin/loginctl" XDG_SESSION_ID=7 sh "$shim" desktop
[ "$(cat "$STUB_DIR/calls")" = "$(printf 'pkexec /usr/libexec/nisse/nisse-handheld-select desktop\nloginctl terminate-session 7')" ] && ok "Switch to Desktop: choose the desktop, end the session" || bad "shim calls: $(cat "$STUB_DIR/calls")"
rm -f "$STUB_DIR/calls"
NISSE_PKEXEC="$bin/pkexec" NISSE_LOGINCTL="$bin/loginctl" XDG_SESSION_ID=7 sh "$shim" gamescope
head -1 "$STUB_DIR/calls" | grep -qx 'pkexec /usr/libexec/nisse/nisse-handheld-select handheld' && ok "gamescope chooses Handheld" || bad "shim gamescope"
rm -f "$STUB_DIR/calls"
NISSE_PKEXEC="$bin/fail" NISSE_LOGINCTL="$bin/loginctl" sh "$shim" desktop >/dev/null 2>&1; rc=$?
{ [ "$rc" -eq 1 ] && [ ! -e "$STUB_DIR/calls" ]; } && ok "if the desktop cannot be chosen the session is NOT ended" || bad "session ended anyway (rc $rc)"
NISSE_PKEXEC="$bin/pkexec" sh "$shim" reboot >/dev/null 2>&1; [ $? -eq 2 ] && ok "an unknown target is refused" || bad "shim unknown"

# the rearm at desktop login: only when Handheld is on
rearm="$tmp/usr/libexec/nisse/nisse-handheld-rearm"
echo off > "$tmp/state"; rm -f "$STUB_DIR/calls"
NISSE_PKEXEC="$bin/pkexec" NISSE_HANDHELD_STATE="$tmp/state" sh "$rearm"; [ ! -e "$STUB_DIR/calls" ] && ok "rearm: nothing when Handheld is off" || bad "rearm ran when off"
echo on > "$tmp/state"
NISSE_PKEXEC="$bin/pkexec" NISSE_HANDHELD_STATE="$tmp/state" sh "$rearm"; grep -qx 'pkexec /usr/libexec/nisse/nisse-handheld-select handheld' "$STUB_DIR/calls" && ok "rearm: the next start is Handheld again" || bad "rearm did not run"
rm -f "$tmp/state2"; rm -f "$STUB_DIR/calls"
NISSE_PKEXEC="$bin/pkexec" NISSE_HANDHELD_STATE="$tmp/no-such-file" sh "$rearm"; [ ! -e "$STUB_DIR/calls" ] && ok "rearm: no state file means off" || bad "rearm with no state"

# Return to Handheld
ret="$tmp/usr/libexec/nisse/nisse-handheld-return"
cat > "$bin/notify" <<'STUB'
#!/bin/sh
echo "$*" >> "$STUB_DIR/notified"
STUB
chmod +x "$bin/notify"; echo off > "$tmp/state"; rm -f "$STUB_DIR/calls" "$STUB_DIR/notified"
NISSE_NOTIFY="$bin/notify" NISSE_PKEXEC="$bin/pkexec" NISSE_LOGINCTL="$bin/loginctl" NISSE_HANDHELD_STATE="$tmp/state" sh "$ret"; rc=$?
{ [ "$rc" -eq 1 ] && [ ! -e "$STUB_DIR/calls" ] && grep -q "Turn Handheld on in Settings first." "$STUB_DIR/notified"; } && ok "Return to Handheld while it is off: says so and ends nothing" || bad "return while off"
echo on > "$tmp/state"; rm -f "$STUB_DIR/calls"
NISSE_NOTIFY="$bin/notify" NISSE_PKEXEC="$bin/pkexec" NISSE_LOGINCTL="$bin/loginctl" NISSE_HANDHELD_STATE="$tmp/state" XDG_SESSION_ID=3 sh "$ret"
[ "$(cat "$STUB_DIR/calls")" = "$(printf 'pkexec /usr/libexec/nisse/nisse-handheld-select handheld\nloginctl terminate-session 3')" ] && ok "Return to Handheld: choose Handheld, end this desktop" || bad "return calls: $(cat "$STUB_DIR/calls")"

# the session script starts Big Picture in gamescope, the policy and the choice are well formed
cat > "$bin/gamescope" <<'STUB'
#!/bin/sh
echo "gamescope $*" > "$STUB_DIR/session"
STUB
chmod +x "$bin/gamescope"
NISSE_GAMESCOPE="$bin/gamescope" NISSE_STEAM=steam sh "$tmp/usr/libexec/nisse/nisse-handheld-session"
[ "$(cat "$STUB_DIR/session")" = "gamescope -e -- steam -gamepadui -steamos3" ] && ok "the session runs Big Picture inside gamescope" || bad "session: $(cat "$STUB_DIR/session")"
command -v xmllint >/dev/null 2>&1 && { xmllint --noout --nonet "$tmp/usr/share/polkit-1/actions/org.nisse.handheld.policy" 2>&1 | grep -v "DTD" | grep -q . && bad "the polkit policy is not well formed" || ok "the polkit policy is well formed"; }
grep -q '<annotate key="org.freedesktop.policykit.exec.path">/usr/libexec/nisse/nisse-handheld-select</annotate>' "$tmp/usr/share/polkit-1/actions/org.nisse.handheld.policy" && ok "the policy covers the select helper only" || bad "policy path"
grep -q 'DesktopNames=nisse-handheld' "$tmp/usr/share/wayland-sessions/nisse-handheld.desktop" && grep -q '^OnlyShowIn=KDE;' "$tmp/etc/xdg/autostart/nisse-handheld-rearm.desktop" && ok "the session and the rearm are named and limited" || bad "desktop files"
if [ -x services/target/debug/nisse-choices ] || command -v nisse-choices >/dev/null 2>&1; then
    cbin="$(command -v nisse-choices || echo services/target/debug/nisse-choices)"
    d="$tmp/choices.d"; mkdir -p "$d"; cp "$tmp/usr/share/nisse/choices.d/97-handheld.toml" "$d/"
    out="$(NISSE_CHOICES_MANIFESTS="$d" "$cbin" list --json 2>&1)"
    grep -q '"id": *"handheld"' <<< "$out" && ok "nisse-choices lists Handheld Mode" || bad "the engine does not list it: $(head -c 300 <<< "$out")"
fi
for f in "$sel" "$setup" "$shim" "$rearm" "$ret" "$tmp/usr/libexec/nisse/nisse-handheld-session" "$tmp/usr/share/nisse/choices.d/97-handheld.toml" "$tmp/usr/share/polkit-1/actions/org.nisse.handheld.policy"; do
    LC_ALL=C grep -qP '[^\x00-\x7F]' "$f" && bad "$f is not ASCII"
done
ok "ASCII only"
command -v desktop-file-validate >/dev/null 2>&1 && { desktop-file-validate "$tmp/usr/share/applications/nisse-handheld-return.desktop" "$tmp/etc/xdg/autostart/nisse-handheld-rearm.desktop" "$tmp/usr/share/wayland-sessions/nisse-handheld.desktop" 2>&1 | grep -v -e hint: -e DesktopNames | grep -q . && bad "desktop files do not validate" || ok "the desktop files validate"; }
[ "$fail" -eq 0 ] && { echo "PASS: nisse-handheld"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
