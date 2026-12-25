#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The SSH install choice (ledger N-517): the root step against stand-ins for systemctl and firewall-cmd, and the manifest. Needs only sh, no VM.
#   bash tests/rpm/test_ssh_script.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

dir=packaging/rpm/nisse-ssh
setup="$dir/nisse-ssh-setup"
for f in "$setup" "$dir/choice-ssh.toml"; do
    [ -f "$f" ] || { echo "FAIL missing $f"; exit 1; }
done

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
bin="$tmp/bin"; fx="$tmp/fx"; log="$tmp/log"; mkdir -p "$bin" "$fx"
export STUB_FX="$fx" STUB_LOG="$log"
cat > "$bin/systemctl" <<'STUB'
#!/bin/sh
echo "systemctl $*" >> "$STUB_LOG"
case "$1" in
    is-enabled) [ -e "$STUB_FX/sshd-on" ] ;;
    enable|restart) [ ! -e "$STUB_FX/sshd-down" ] ;;
esac
STUB
cat > "$bin/firewall-cmd" <<'STUB'
#!/bin/sh
case "$*" in
    "--state") [ ! -e "$STUB_FX/fw-down" ] ;;
    *) echo "firewall-cmd $*" >> "$STUB_LOG" ;;
esac
STUB
cat > "$bin/firewall-offline-cmd" <<'STUB'
#!/bin/sh
echo "firewall-offline-cmd $*" >> "$STUB_LOG"
STUB
chmod +x "$bin"/*
run() { : > "$log"; PATH="$bin:$PATH" "$@"; }

root="$tmp/root"; mkdir -p "$root"
export NISSE_ROOT="$root"
conf="$root/etc/ssh/sshd_config.d/10-nisse.conf"

[ "$(run sh "$setup" status)" = "unset" ] && ok "status is unset before anything is chosen" || bad "initial status: $(run sh "$setup" status)"

run sh "$setup" true || bad "true failed"
[ -f "$conf" ] && ok "on: the nisse sshd drop-in is written" || bad "no drop-in"
grep -qx 'PasswordAuthentication no' "$conf" && grep -qx 'KbdInteractiveAuthentication no' "$conf" && ok "on: password and keyboard-interactive login are off (key-only)" || bad "conf: $(cat "$conf" 2>/dev/null)"
grep -qx 'PermitRootLogin no' "$conf" && ok "on: root cannot log in over ssh" || bad "root login not refused"
grep -qx 'AuthenticationMethods publickey' "$conf" && ok "on: the only method is a public key" || bad "no AuthenticationMethods line"
grep -q 'systemctl enable sshd.service' "$log" && ok "on: sshd is enabled" || bad "sshd not enabled: $(cat "$log")"
# review N-812d: enable --now leaves an sshd that already runs as it is, and so without the key-only drop-in just written
grep -q 'systemctl restart sshd.service' "$log" && ok "on: sshd is (re)started, so a running one reads the key-only drop-in" || bad "sshd not restarted: $(cat "$log")"
grep -q 'firewall-cmd --permanent --zone=home --add-service=ssh' "$log" && ok "on: the ssh firewall service is in the home zone, permanently" || bad "no firewall add: $(cat "$log")"
grep -q 'firewall-cmd --reload' "$log" && ok "and the firewall is reloaded" || bad "no reload"
grep -q 'firewall-cmd --permanent --zone=public --remove-service=ssh' "$log" && ok "on: the ssh firewall service is taken OUT of the public zone (the stock public zone has it, which would open port 22 on every network)" || bad "ssh left in the public zone: $(cat "$log")"
grep -q 'zone=public --add-service' "$log" && bad "something added a service to the public zone" || ok "nothing is ever added to the public zone"
[ "$(run sh "$setup" status)" = "true" ] && ok "status says true" || bad "status after true"
run sh "$setup" true; [ "$(grep -c 'systemctl restart sshd.service' "$log")" = 1 ] && ok "saying yes again is harmless" || bad "second yes"

run sh "$setup" false || bad "false failed"
[ ! -e "$conf" ] && ok "off: the drop-in is removed" || bad "drop-in still there"
grep -q 'systemctl disable --now sshd.service' "$log" && ok "off: sshd is stopped and disabled" || bad "sshd not disabled: $(cat "$log")"
grep -q 'firewall-cmd --permanent --zone=home --remove-service=ssh' "$log" && ok "off: the ssh firewall service leaves the home zone" || bad "no firewall remove"
grep -q 'firewall-cmd --permanent --zone=public --remove-service=ssh' "$log" && ok "off: public stays without ssh too" || bad "off did not keep public closed"
[ "$(run sh "$setup" status)" = "false" ] && ok "status says false" || bad "status after false"

: > "$fx/fw-down"
run sh "$setup" true; grep -q 'firewall-offline-cmd --zone=home --add-service=ssh' "$log" && grep -q 'firewall-offline-cmd --zone=public --remove-service=ssh' "$log" && ok "with no firewall running the permanent configuration is written directly (home gets ssh, public loses it)" || bad "no offline changes: $(cat "$log")"
rm -f "$fx/fw-down"

run sh "$setup" maybe 2>/dev/null; [ "$?" = 2 ] && ok "a bad argument exits 2" || bad "bad argument not refused"

# N-306h: sshd that was asked for and did not start is left off, not shown as on.
: > "$fx/sshd-down"
run sh "$setup" true 2>/dev/null && bad "a start that failed was reported as done" || ok "a start that failed is reported"
grep -q 'systemctl disable --now sshd.service' "$log" && ! grep -q 'add-service' "$log" && ok "a failed start leaves sshd disabled and the firewall closed" || bad "after a failed start: $(cat "$log")"
[ "$(run sh "$setup" status)" = "false" ] && ok "status says false after a failed start" || bad "after a failed start status: $(run sh "$setup" status)"
rm -f "$fx/sshd-down"
# whoever runs it (the panel's password box passes on the person's umask), the recorded answer stays readable
rm -f "$root/var/lib/nisse/ssh.state"
(umask 077; run sh "$setup" false)
if [ "$(uname)" != Linux ]; then echo "note: no Unix modes here"
elif [ "$(stat -c %a "$root/var/lib/nisse/ssh.state")" = 644 ]; then ok "the recorded answer is readable by everyone"
else bad "state mode: $(stat -c %a "$root/var/lib/nisse/ssh.state")"
fi

# N-306h: the drop-in folder is root's alone on Fedora (0700), and the panel asks as the person: status must not read
# "I may not look" as "off".
folder="$(dirname "$conf")"
if [ "$(id -u)" != 0 ] && mkdir -p "$folder" && chmod 000 "$folder" && [ ! -x "$folder" ]; then
    chmod 700 "$folder"
    run sh "$setup" true; : > "$fx/sshd-on"
    chmod 000 "$folder"
    [ "$(run sh "$setup" status)" = "true" ] && ok "as the person: status says true when SSH login is on" || bad "person, on: $(run sh "$setup" status)"
    rm -f "$fx/sshd-on"
    [ "$(run sh "$setup" status)" = "false" ] && ok "as the person: asked for but sshd not enabled says false" || bad "person, not enabled: $(run sh "$setup" status)"
    chmod 700 "$folder"
    run sh "$setup" false; : > "$fx/sshd-on"
    chmod 000 "$folder"
    [ "$(run sh "$setup" status)" = "false" ] && ok "as the person: status says false after an answer of no" || bad "person, off: $(run sh "$setup" status)"
    rm -f "$fx/sshd-on" "$root/var/lib/nisse/ssh.state"
    [ "$(run sh "$setup" status)" = "unset" ] && ok "as the person: status is unset before any answer" || bad "person, unset: $(run sh "$setup" status)"
    chmod 700 "$folder"
else
    echo "note: this system cannot shut a folder to its owner: the person's status was not checked"
fi

# the preset: Fedora's 90-default.preset enables sshd.service, so the package ships a lower-numbered preset that disables it
pre="$dir/84-nisse-ssh.preset"
[ -f "$pre" ] && grep -qx 'disable sshd.service' "$pre" && ok "the package ships a preset that disables sshd.service (Fedora's own preset enables it)" || bad "no disabling preset"

# the manifest: on by default (Bert, N-901j; safe because it is key-only and listens on trustworthy networks only), in the firstboot stage, applied by the script, not at boot-time retries
m="$dir/choice-ssh.toml"
grep -qx 'id = "ssh"' "$m" && grep -qx 'kind = "bool"' "$m" && grep -qx 'default = true' "$m" && grep -qx 'stage = "firstboot"' "$m" && ok "the manifest is a bool choice, on by default, in the firstboot stage" || bad "manifest basics"
grep -q '/usr/libexec/nisse/nisse-ssh-setup' "$m" && grep -q '"{value}"' "$m" && grep -q 'status' "$m" && ok "the manifest applies and reports through the script" || bad "manifest commands"
grep -q 'key' "$m" && ok "the description tells the person a key is needed" || bad "description does not mention a key"
engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    d="$tmp/choices.d"; mkdir -p "$d"; cp "$m" "$d/60-ssh.toml"
    "$engine" validate "$d" >/dev/null && ok "the manifest passes nisse-choices validate" || bad "validate rejects the manifest"
else
    echo "note: no built nisse-choices here: the manifest was not validated by the engine"
fi
[ "$fail" = 0 ] && { echo "PASS: ssh script"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
