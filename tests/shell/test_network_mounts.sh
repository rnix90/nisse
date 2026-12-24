#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-901q part 2 / N-929: the nisse-mounts command against a REAL Samba share on this computer (build VM, needs sudo; installs nothing): add a drive, use it (it
# mounts on first use, the files look like the person's, a write works), see it listed as connected, stop the server (first use fails fast and the automount
# stays), start it again (the drive is back), remove it. Run: cargo build -p nisse-mounts, then bash tests/shell/test_network_mounts.sh (in the build VM).
set -u
cd "$(dirname "$0")/.."/..
bin="$PWD/services/target/debug/nisse-mounts"
[ -x "$bin" ] || { echo "FAIL: cargo build -p nisse-mounts first"; exit 1; }
command -v smbd >/dev/null && sudo -n true 2>/dev/null || { echo "skip: needs samba and sudo (the build VM)"; exit 0; }
fail=0; ok() { echo "ok   $1"; }; bad() { echo "FAIL $1"; fail=$((fail + 1)); }
me="$(id -u)"

sudo mkdir -p "/srv/nm-test/my share" && sudo chmod -R 777 /srv/nm-test && echo hello | sudo tee "/srv/nm-test/my share/hello.txt" >/dev/null
sudo useradd -M -s /sbin/nologin nmtest 2>/dev/null; printf 'nmpass\nnmpass\n' | sudo smbpasswd -s -a nmtest >/dev/null
sudo cp /etc/samba/smb.conf /tmp/smb.conf.nm-bak 2>/dev/null
printf '[global]\n workgroup = WORKGROUP\n server role = standalone server\n map to guest = never\n bind interfaces only = yes\n interfaces = lo\n[my share]\n path = /srv/nm-test/my share\n read only = no\n valid users = nmtest\n' | sudo tee /etc/samba/smb.conf >/dev/null
sudo setenforce 0 2>/dev/null
sudo systemctl restart smb; sleep 3

# add: run as root here (the person's own run asks for a password through pkexec)
out="$(printf 'nmpass\n' | sudo env SUDO_UID="$me" "$bin" add --kind smb --server 127.0.0.1 --share "my share" --username nmtest --password-stdin --name nmtest --letter K 2>&1)"
echo "$out" | grep -q '"letter":"K"' && ok "add says the drive and its letter" || bad "add: $out"
[ "$(sudo stat -c %a /etc/nisse/mounts.d/nmtest.cred)" = 600 ] && ok "the credentials file is 0600" || bad "credentials mode"
systemctl is-enabled mnt-nisse-nmtest.automount >/dev/null 2>&1 && ok "the automount is enabled, the mount unit is not" || bad "automount not enabled"
! systemctl is-enabled mnt-nisse-nmtest.mount 2>/dev/null | grep -q enabled && ok "the mount unit itself is not enabled (nothing waits for the server at boot)" || bad "the mount unit is enabled"
[ "$("$bin" list | python3 -c 'import json,sys; print(json.load(sys.stdin)[0]["connected"])')" = False ] && ok "listed as not connected before first use" || bad "connected before use"
cat "/mnt/nisse/nmtest/hello.txt" 2>&1 | grep -q hello && ok "first use mounts it and the file reads (a share name with a space works)" || bad "first use: $(ls /mnt/nisse/nmtest 2>&1)"
[ "$(stat -c %u /mnt/nisse/nmtest/hello.txt)" = "$me" ] && ok "the files look like the person's own" || bad "owner is $(stat -c %u /mnt/nisse/nmtest/hello.txt)"
touch /mnt/nisse/nmtest/new.txt 2>/dev/null && ok "the person can write" || bad "cannot write"
[ "$("$bin" list | python3 -c 'import json,sys; print(json.load(sys.stdin)[0]["connected"])')" = True ] && ok "listed as connected after use" || bad "not connected after use"

# the server goes away
sudo umount /mnt/nisse/nmtest; sudo systemctl stop smb
start=$(date +%s); ls /mnt/nisse/nmtest >/dev/null 2>&1; rc=$?; took=$(( $(date +%s) - start ))
{ [ $rc != 0 ] && [ "$took" -le 20 ]; } && ok "with the server away first use fails in ${took}s and nothing hangs" || bad "away: rc=$rc took ${took}s"
[ "$(systemctl is-active mnt-nisse-nmtest.automount)" = active ] && ok "the automount is still waiting" || bad "automount gone"
sudo systemctl start smb; sleep 3
ls /mnt/nisse/nmtest 2>&1 | grep -q hello && ok "the drive is back when the server is" || bad "not back: $(ls /mnt/nisse/nmtest 2>&1)"

# remove
sudo umount /mnt/nisse/nmtest 2>/dev/null
sudo "$bin" remove nmtest | grep -q removed && ok "remove" || bad "remove"
{ [ ! -e /etc/nisse/mounts.d/nmtest.toml ] && [ ! -e /etc/nisse/mounts.d/nmtest.cred ] && [ ! -e /etc/systemd/system/mnt-nisse-nmtest.automount ]; } && ok "every file is gone" || bad "files left"
sudo rmdir /mnt/nisse/nmtest 2>/dev/null
sudo cp /tmp/smb.conf.nm-bak /etc/samba/smb.conf 2>/dev/null; sudo systemctl restart smb; sudo rm -rf /srv/nm-test
[ "$fail" = 0 ] && echo "PASS: test_network_mounts.sh" || { echo "$fail failed"; exit 1; }
