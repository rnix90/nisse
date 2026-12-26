#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The private network step (ledger N-928): the built RPM's files, the setup script, the first-login offer, and the command against stand-in programs.
# Run in the build VM after: tools/rpm/build-rpm.sh nisse-private-network ; bash tests/rpm/test_nisse_private_network.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-private-network-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || { echo "FAIL: build nisse-private-network first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-private-network /usr/libexec/nisse/nisse-private-network-setup /usr/libexec/nisse/nisse-private-network-first /usr/libexec/nisse/nisse-private-network-window /usr/share/nisse/choices.d/81-private-network.toml /usr/share/applications/nisse-private-network.desktop /etc/xdg/autostart/nisse-private-network-first.desktop /usr/libexec/nisse/nisse-tailscale-up /usr/share/polkit-1/actions/org.nisse.tailscale.policy "/usr/lib/systemd/user/app-com.cloudflare.WarpTaskbar@autostart.service.d/50-nisse.conf"; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
req="$(rpm -qRp "$rpmf")"
for r in wireguard-tools NetworkManager-openvpn NetworkManager-openconnect NetworkManager-vpnc; do grep -q "$r" <<< "$req" && ok "it brings $r" || bad "it does not require $r"; done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
rpm2cpio "$rpmf" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null)

# the setup script, in a scratch root
setup="$tmp/usr/libexec/nisse/nisse-private-network-setup"
export NISSE_ROOT="$tmp/root"
[ "$(sh "$setup" status)" = none ] && ok "no pick recorded: none" || bad "status of nothing"
for v in tailscale warp vpn none; do
    sh "$setup" "$v" >/dev/null && [ "$(sh "$setup" status)" = "$v" ] && ok "pick $v is recorded and read back" || bad "pick $v"
done
sh "$setup" "rm -rf /" >/dev/null 2>&1; [ $? -eq 2 ] && ok "an unknown value is refused" || bad "unknown value accepted"
[ "$(stat -c %a "$tmp/root/var/lib/nisse/private-network")" = 644 ] && ok "the record is readable by the person" || bad "record mode"
unset NISSE_ROOT

# the choice is a real manifest that the engine lists, with each option's `needs` a real item
if command -v nisse-choices >/dev/null 2>&1 || [ -x services/target/debug/nisse-choices ]; then
    bin="$(command -v nisse-choices || echo services/target/debug/nisse-choices)"
    d="$tmp/choices.d"; mkdir -p "$d"; cp "$tmp/usr/share/nisse/choices.d/81-private-network.toml" "$d/"
    out="$(NISSE_CHOICES_MANIFESTS="$d" "$bin" list --json 2>&1)"
    grep -q '"id": *"private-network"' <<< "$out" && ok "nisse-choices lists the Private Network choice" || bad "the engine does not list it: $(head -c 300 <<< "$out")"
fi

# the first-login offer, with stand-in programs: nothing picked -> nothing; a pick that is up -> nothing; a pick that is down -> one notice, once, and no window unless its
# button is pressed (Bert's first desktop, 2026-12-26: a terminal, a password box and WARP's window by themselves)
first="$tmp/usr/libexec/nisse/nisse-private-network-first"
window="$tmp/usr/libexec/nisse/nisse-private-network-window"
bin="$tmp/bin"; mkdir -p "$bin" "$tmp/home"
stub() { printf '#!/bin/sh\n%s\n' "$2" > "$bin/$1"; chmod +x "$bin/$1"; }
stub nisse-private-network 'case "$1" in
    pick) cat "$STUB_DIR/pick" 2>/dev/null || echo none ;;
    status) cat "$STUB_DIR/status" ;;
    import-file) echo "$2" >> "$STUB_DIR/imported"; exit "${STUB_IMPORT_RC:-0}" ;;
    set-team) cat > "$STUB_DIR/team" ;;
    connect) echo "$*" >> "$STUB_DIR/connect-calls"; [ -n "${STUB_SAYS:-}" ] && { echo "$STUB_SAYS"; sleep 2; }; exit "${STUB_CONNECT_RC:-0}" ;;
esac'
stub win 'echo opened >> "$STUB_DIR/window-calls"'
stub note 'echo "$*" >> "$STUB_DIR/notes"; echo "${STUB_ANSWER:-}"'
stub pg 'n=$(cat "$STUB_DIR/setup-window" 2>/dev/null || echo 0); [ "$n" -gt 0 ] || exit 1; echo $((n - 1)) > "$STUB_DIR/setup-window"; [ ! -e "$STUB_DIR/notes" ] || echo early > "$STUB_DIR/early"'
stub kd 'echo "$*" >> "$STUB_DIR/kdialog-calls"; case "$*" in *--error*) exit 0 ;; esac; [ "${STUB_FILE-unset}" = unset ] && exit 1; echo "$STUB_FILE"'
stub opener 'echo "$1" >> "$STUB_DIR/opened"'
stub systemctl 'echo "$*" >> "$STUB_DIR/systemctl-calls"'
export STUB_DIR="$tmp/stub" HOME="$tmp/home" XDG_STATE_HOME="$tmp/state" PATH="$bin:$PATH"
export NISSE_WINDOW="$bin/win" NISSE_NOTIFY="$bin/note" NISSE_PGREP="$bin/pg" NISSE_KDIALOG="$bin/kd" NISSE_OPEN="$bin/opener" NISSE_FIRST_WAIT=0 NISSE_FIRST_POLL=0
mark="$XDG_STATE_HOME/nisse/private-network-asked"
fresh() { rm -rf "$STUB_DIR" "$XDG_STATE_HOME"; mkdir -p "$STUB_DIR"; echo "$1" > "$STUB_DIR/pick"; echo "{\"state\":\"$2\"}" > "$STUB_DIR/status"; }
has() { grep -q -- "$2" "$STUB_DIR/$1" 2>/dev/null; }
fresh none not-picked; sh "$first"
[ ! -e "$STUB_DIR/notes" ] && [ ! -e "$mark" ] && ok "nothing picked: nothing happens, and nothing is marked" || bad "something happened with no pick"
fresh tailscale connected; sh "$first"
[ ! -e "$STUB_DIR/notes" ] && ok "a network that is already up: no notice" || bad "a notice for a network that is up"
fresh warp signed-out; echo 3 > "$STUB_DIR/setup-window"; STUB_ANSWER=later sh "$first"
has notes "Sign In to Cloudflare WARP" && has notes "go=Sign In" && has notes "You picked it in setup" && ok "a network that is down: one notice that says what it is" || bad "the notice: $(cat "$STUB_DIR/notes" 2>&1)"
[ "$(cat "$STUB_DIR/setup-window")" = 0 ] && [ ! -e "$STUB_DIR/early" ] && ok "it waits until nisse's setup window is closed" || bad "the notice came over the setup window"
[ ! -e "$STUB_DIR/window-calls" ] && ok "Not Now opens nothing" || bad "a window opened by itself"
STUB_ANSWER=go sh "$first"; [ "$(wc -l < "$STUB_DIR/notes")" = 1 ] && ok "asked once: the second login does not ask again" || bad "asked twice"
fresh warp signed-out; STUB_ANSWER=go sh "$first"; [ -e "$STUB_DIR/window-calls" ] && ok "Sign In opens the sign-in" || bad "Sign In did nothing"

# WARP: the team is asked, handed to connect, and kept once it worked; empty is no team; Cancel is nothing at all
fresh warp signed-out; STUB_FILE="acme.cloudflareaccess.com" sh "$window"
has kdialog-calls "team name" && has connect-calls "^connect --team acme$" && [ "$(cat "$STUB_DIR/team")" = acme ] && ok "WARP: the team is asked, used and kept" || bad "team: $(cat "$STUB_DIR/connect-calls" 2>&1)"
has notes "Cloudflare WARP Is Connected" && has systemctl-calls "WarpTaskbar@autostart" && ok "WARP: it says it is connected and starts WARP's tray icon" || bad "after the sign-in"
fresh warp signed-out; STUB_FILE="" sh "$window"
has connect-calls "^connect --team $" && [ ! -e "$STUB_DIR/team" ] && ok "WARP: an empty name is WARP without a team" || bad "no team: $(cat "$STUB_DIR/connect-calls" 2>&1)"
fresh warp signed-out; sh "$window"; [ ! -e "$STUB_DIR/connect-calls" ] && ok "WARP: Cancel connects nothing" || bad "Cancel connected"
fresh warp signed-out; STUB_FILE=acme STUB_CONNECT_RC=1 STUB_SAYS="nisse-private-network: The sign-in did not finish." sh "$window"
has kdialog-calls "--error The sign-in did not finish." && [ ! -e "$STUB_DIR/team" ] && ! has notes "Is Connected" && ok "a failure is said in a box, with the reason" || bad "failure: $(cat "$STUB_DIR/kdialog-calls" 2>&1)"

# Tailscale: the page it prints is opened, once
fresh tailscale signed-out; STUB_SAYS="To authenticate, visit: https://login.tailscale.com/a/1234" sh "$window"
[ "$(cat "$STUB_DIR/opened" 2>/dev/null)" = "https://login.tailscale.com/a/1234" ] && ok "Tailscale: its sign-in page is opened, once" || bad "opened: $(cat "$STUB_DIR/opened" 2>&1)"

# a VPN with no file yet asks for the file first, then connects; cancelling the chooser does nothing
fresh vpn signed-out; sh "$window"; [ ! -e "$STUB_DIR/imported" ] && [ ! -e "$STUB_DIR/connect-calls" ] && ok "a VPN with no file: cancelling the chooser does nothing" || bad "cancel did something"
fresh vpn signed-out; STUB_FILE="/home/me/work.conf" sh "$window"
has imported "^/home/me/work.conf$" && has connect-calls "^connect$" && ok "a VPN with no file: the chosen file is imported, then connected" || bad "the chosen file was not used"
fresh vpn stopped; sh "$window"; [ ! -e "$STUB_DIR/kdialog-calls" ] && has connect-calls "^connect$" && ok "a VPN that already has its file: connected without a question" || bad "a VPN with a file was asked about again"
grep -q 'konsole' "$first" "$window" && bad "a terminal is still opened" || ok "no terminal is opened"

# WARP's own window at login waits for the sign-in: systemd itself reads the file
conf="$tmp/usr/lib/systemd/user/app-com.cloudflare.WarpTaskbar@autostart.service.d/50-nisse.conf"
grep -qx 'ExecCondition=/usr/bin/nisse-private-network warp-signed-in' "$conf" && ok "WARP's own window waits for the sign-in" || bad "nothing holds WARP's own window back"
command -v xmllint >/dev/null 2>&1 && { xmllint --noout --nonet --nowarning "$tmp/usr/share/polkit-1/actions/org.nisse.tailscale.policy" 2>/dev/null && ok "the password box's words are valid" || bad "the policy file is not valid XML"; }

# ASCII only, and the desktop files validate
for f in "$setup" "$first" "$window" "$tmp/usr/share/applications/nisse-private-network.desktop" "$tmp/usr/share/nisse/choices.d/81-private-network.toml"; do
    LC_ALL=C grep -qP '[^\x00-\x7F]' "$f" && bad "$f is not ASCII" || true
done
ok "ASCII only"
command -v desktop-file-validate >/dev/null 2>&1 && { desktop-file-validate "$tmp/usr/share/applications/nisse-private-network.desktop" "$tmp/etc/xdg/autostart/nisse-private-network-first.desktop" 2>&1 | grep -v hint: | grep -q . && bad "desktop files do not validate" || ok "the desktop files validate"; }
[ "$fail" -eq 0 ] && { echo "PASS: nisse-private-network"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
