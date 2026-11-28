#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The SSH choice against a real sshd (ledger N-517), run in the Fedora build VM from the repo copy (tools/build/vm.sh sync first).
# The VM's own sshd (port 22, how the host reaches it) is NOT touched: the script runs against a scratch root (NISSE_ROOT) with stand-in
# systemctl and firewall-cmd, and a second sshd on port 2299 reads the drop-in it wrote. What is proven here: the written rules are valid for
# the real sshd, a password login is refused and a key login works. The real systemctl and firewalld effect is an ISO-level check.
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

sudo dnf -y -q install openssh-server openssh-clients >/dev/null 2>&1 || true
[ -x /usr/sbin/sshd ] || { echo "FAIL no sshd in this VM"; exit 1; }

tmp="$(mktemp -d)"; trap 'sudo kill "$(cat "$tmp/sshd.pid" 2>/dev/null)" 2>/dev/null; sudo rm -rf "$tmp"' EXIT
mkdir -p "$tmp/bin" "$tmp/root"
printf '#!/bin/sh\nexit 0\n' > "$tmp/bin/systemctl"
printf '#!/bin/sh\nexit 1\n' > "$tmp/bin/firewall-cmd"
printf '#!/bin/sh\nexit 0\n' > "$tmp/bin/firewall-offline-cmd"
chmod +x "$tmp/bin"/*
NISSE_ROOT="$tmp/root" PATH="$tmp/bin:$PATH" sh packaging/rpm/nisse-ssh/nisse-ssh-setup true || bad "the script failed"
drop="$tmp/root/etc/ssh/sshd_config.d/10-nisse.conf"
[ -f "$drop" ] && ok "the drop-in was written" || bad "no drop-in"

# a scratch sshd_config that reads the drop-in the way Fedora's does (first value wins), with a permissive base so only the drop-in decides
ssh-keygen -q -t ed25519 -N '' -f "$tmp/hostkey"
ssh-keygen -q -t ed25519 -N '' -f "$tmp/userkey"
user="$(id -un)"
cat > "$tmp/sshd_config" <<CONF
Include $tmp/root/etc/ssh/sshd_config.d/*.conf
Port 2299
ListenAddress 127.0.0.1
HostKey $tmp/hostkey
PidFile $tmp/sshd.pid
PasswordAuthentication yes
KbdInteractiveAuthentication yes
PermitRootLogin yes
UsePAM yes
AuthorizedKeysFile $tmp/authorized_keys
StrictModes no
CONF
cp "$tmp/userkey.pub" "$tmp/authorized_keys"
t="$(sudo /usr/sbin/sshd -T -f "$tmp/sshd_config" 2>&1)"
echo "$t" | grep -qx 'passwordauthentication no' && ok "sshd -T: password login is off" || bad "passwordauthentication: $(echo "$t" | grep -i passwordauth)"
echo "$t" | grep -qx 'kbdinteractiveauthentication no' && ok "sshd -T: keyboard-interactive login is off" || bad "kbdinteractive"
echo "$t" | grep -qx 'permitrootlogin no' && ok "sshd -T: root login is off" || bad "permitrootlogin: $(echo "$t" | grep -i permitroot)"
echo "$t" | grep -qx 'authenticationmethods publickey' && ok "sshd -T: only publickey" || bad "authenticationmethods"

sudo /usr/sbin/sshd -f "$tmp/sshd_config" || bad "the second sshd did not start"
sleep 1
o="$(ssh -p 2299 -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o PubkeyAuthentication=no -o PreferredAuthentications=password,keyboard-interactive "$user@127.0.0.1" true 2>&1 || true)"
echo "$o" | grep -q 'Permission denied (publickey)' && ok "a password login is refused (the server offers only publickey)" || bad "password attempt: $o"
o="$(ssh -p 2299 -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -i "$tmp/userkey" -o IdentitiesOnly=yes "$user@127.0.0.1" 'echo key-login-ok' 2>&1 || true)"
echo "$o" | grep -q 'key-login-ok' && ok "a key login works" || bad "key login: $o"

NISSE_ROOT="$tmp/root" PATH="$tmp/bin:$PATH" sh packaging/rpm/nisse-ssh/nisse-ssh-setup false
[ ! -e "$drop" ] && ok "false removes the drop-in" || bad "drop-in left"
[ "$fail" = 0 ] && { echo "PASS: ssh check"; exit 0; } || { echo "$fail failure(s)"; exit 1; }
