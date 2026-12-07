#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-313a: tools/vm/run-vm.sh (the VM window for hand tests) forwards a loopback port to the guest's SSH server with --ssh, and
# only then. A fake QEMU records the arguments. Runs on the Windows host, from Git Bash (the tool is for this host).
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/qemu/share"
printf '#!/bin/sh\nprintf "%%s\\n" "$@" > "%s/args"\n' "$work" > "$work/qemu/qemu-system-x86_64.exe"
printf '#!/bin/sh\n: > "$4"\n' > "$work/qemu/qemu-img.exe"
chmod +x "$work/qemu/qemu-system-x86_64.exe" "$work/qemu/qemu-img.exe"
: > "$work/qemu/share/edk2-i386-vars.fd"
: > "$work/qemu/share/edk2-x86_64-code.fd"
export QEMU_DIR="$work/qemu"

QEMU_DIR="$work/qemu" bash tools/vm/run-vm.sh "$work/disk.qcow2" --ssh 2222 >/dev/null 2>&1
grep -qx 'user,id=n0,hostfwd=tcp:127.0.0.1:2222-:22' "$work/args" && ok "--ssh 2222 forwards 127.0.0.1:2222 (this computer only) to the guest's port 22" || bad "--ssh: $(grep -- 'user,id' "$work/args")"

bash tools/vm/run-vm.sh "$work/disk.qcow2" >/dev/null 2>&1
grep -qx 'user,id=n0' "$work/args" && ok "without --ssh nothing is forwarded into the guest" || bad "no --ssh: $(grep -- 'user,id' "$work/args")"

bash tools/vm/run-vm.sh "$work/disk.qcow2" --ssh abc >/dev/null 2>&1
[ $? = 64 ] && ok "--ssh refuses a port that is not a number" || bad "--ssh abc was accepted"

[ "$failures" = 0 ] && { echo "PASS: run-vm"; exit 0; }
echo "FAIL: $failures failure(s)"; exit 1
