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
for f in /usr/bin/nisse-private-network /usr/libexec/nisse/nisse-private-network-setup /usr/libexec/nisse/nisse-private-network-first /usr/libexec/nisse/nisse-private-network-window /usr/share/nisse/choices.d/81-private-network.toml /usr/share/applications/nisse-private-network.desktop /etc/xdg/autostart/nisse-private-network-first.desktop; do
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

# the first-login offer, with stand-in programs: nothing picked -> nothing; a pick that is up -> nothing; a pick that is down -> one terminal, once
first="$tmp/usr/libexec/nisse/nisse-private-network-first"
bin="$tmp/bin"; mkdir -p "$bin" "$tmp/home"
cat > "$bin/nisse-private-network" <<'STUB'
#!/bin/sh
case "$1" in
    pick) cat "$STUB_DIR/pick" 2>/dev/null || echo none ;;
    status) cat "$STUB_DIR/status" ;;
    connect) echo connected >> "$STUB_DIR/connect-calls" ;;
esac
STUB
cat > "$bin/term" <<'STUB'
#!/bin/sh
echo "$*" >> "$STUB_DIR/term-calls"
STUB
chmod +x "$bin/nisse-private-network" "$bin/term"
export STUB_DIR="$tmp/stub" HOME="$tmp/home" XDG_STATE_HOME="$tmp/state" NISSE_WINDOW="$bin/term" PATH="$bin:$PATH"
mkdir -p "$STUB_DIR"
echo none > "$STUB_DIR/pick"; echo '{"state":"not-picked"}' > "$STUB_DIR/status"
sh "$first"; [ ! -e "$STUB_DIR/term-calls" ] && [ ! -e "$XDG_STATE_HOME/nisse/private-network-asked" ] && ok "nothing picked: nothing happens, and nothing is marked" || bad "something happened with no pick"
echo tailscale > "$STUB_DIR/pick"; echo '{"state":"connected"}' > "$STUB_DIR/status"
sh "$first"; [ ! -e "$STUB_DIR/term-calls" ] && ok "a network that is already up: no window" || bad "window for a network that is up"
rm -f "$XDG_STATE_HOME/nisse/private-network-asked"
echo '{"state":"signed-out"}' > "$STUB_DIR/status"
sh "$first"; [ "$(wc -l < "$STUB_DIR/term-calls")" = 1 ] && ok "a network that is down: one terminal window that connects" || bad "no window for a network that is down"
sh "$first"; [ "$(wc -l < "$STUB_DIR/term-calls")" = 1 ] && ok "asked once: the second login does not ask again" || bad "asked twice"


# the window: a VPN with no file yet asks for the file first, then connects; cancelling the chooser opens nothing; anything else goes straight to the terminal
window="$tmp/usr/libexec/nisse/nisse-private-network-window"
cat > "$bin/kd" <<'STUB'
#!/bin/sh
echo "$*" >> "$STUB_DIR/kdialog-calls"
[ -n "${STUB_FILE:-}" ] && echo "$STUB_FILE"
[ -n "${STUB_FILE:-}" ]
STUB
cat > "$bin/nisse-private-network" <<'STUB'
#!/bin/sh
case "$1" in
    pick) cat "$STUB_DIR/pick" 2>/dev/null || echo none ;;
    status) cat "$STUB_DIR/status" ;;
    import-file) echo "$2" >> "$STUB_DIR/imported"; exit "${STUB_IMPORT_RC:-0}" ;;
    connect) echo connected >> "$STUB_DIR/connect-calls" ;;
esac
STUB
chmod +x "$bin/kd"
rm -f "$STUB_DIR/term-calls" "$STUB_DIR/kdialog-calls" "$STUB_DIR/imported"
echo vpn > "$STUB_DIR/pick"; echo '{"state":"signed-out"}' > "$STUB_DIR/status"
NISSE_KDIALOG="$bin/kd" NISSE_TERMINAL="$bin/term" STUB_FILE="" sh "$window"
[ ! -e "$STUB_DIR/term-calls" ] && [ ! -e "$STUB_DIR/imported" ] && ok "a VPN with no file: cancelling the chooser opens nothing" || bad "cancel opened something"
NISSE_KDIALOG="$bin/kd" NISSE_TERMINAL="$bin/term" STUB_FILE="/home/me/work.conf" sh "$window"
grep -qx "/home/me/work.conf" "$STUB_DIR/imported" && [ -e "$STUB_DIR/term-calls" ] && ok "a VPN with no file: the chosen file is imported, then the terminal opens" || bad "chosen file not imported"
rm -f "$STUB_DIR/term-calls" "$STUB_DIR/imported"
echo '{"state":"stopped"}' > "$STUB_DIR/status"
NISSE_KDIALOG="$bin/kd" NISSE_TERMINAL="$bin/term" STUB_FILE="" sh "$window"
[ -e "$STUB_DIR/term-calls" ] && [ ! -e "$STUB_DIR/imported" ] && ok "a VPN that already has its file: straight to the terminal" || bad "vpn with a file asked again"

# ASCII only, and the desktop files validate
for f in "$setup" "$first" "$window" "$tmp/usr/share/applications/nisse-private-network.desktop" "$tmp/usr/share/nisse/choices.d/81-private-network.toml"; do
    LC_ALL=C grep -qP '[^\x00-\x7F]' "$f" && bad "$f is not ASCII" || true
done
ok "ASCII only"
command -v desktop-file-validate >/dev/null 2>&1 && { desktop-file-validate "$tmp/usr/share/applications/nisse-private-network.desktop" "$tmp/etc/xdg/autostart/nisse-private-network-first.desktop" 2>&1 | grep -v hint: | grep -q . && bad "desktop files do not validate" || ok "the desktop files validate"; }
[ "$fail" -eq 0 ] && { echo "PASS: nisse-private-network"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
