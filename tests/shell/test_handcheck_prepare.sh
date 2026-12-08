#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-313a: tools/vm/handcheck_prepare.sh makes the HISTORY and BROKEN hand-test disks from the installed disk in NISSE_INSTALL_RUN
# (a fresh install_disk.py folder), not only from the harness's own out/install/run. Runs on the Windows host, from Git Bash. Only
# the checks before any VM starts are tried here.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

said="$(NISSE_INSTALL_RUN="$work/no-such-install" bash tools/vm/handcheck_prepare.sh "$work/out" 2>&1)"
rc=$?
[ "$rc" = 2 ] && ok "a missing installed disk stops it before a VM starts" || bad "exit $rc: $said"
case "$said" in *"$work/no-such-install/target.qcow2"*) ok "it names the disk it looked for in NISSE_INSTALL_RUN" ;;
    *) bad "the message does not name NISSE_INSTALL_RUN's disk: $said" ;; esac

said="$(NISSE_INSTALL_RUN="$work/x" bash tools/vm/handcheck_prepare.sh "T:/somewhere" 2>&1)"
[ $? = 2 ] && ok "a network drive as the output folder is refused" || bad "a network drive was accepted: $said"

# run-vm.sh boots DISK.qcow2 with the firmware variables beside it in DISK.OVMF_VARS.fd (and makes blank ones when there are none),
# so each disk's own variables have to be copied to that name
vars_name="$(grep -o 'vars="${disk%.qcow2}[^"]*"' tools/vm/run-vm.sh | sed 's/.*}//; s/"$//')"
grep -q "\$out/\$name$vars_name\"" tools/vm/handcheck_prepare.sh && ok "the firmware variables are copied to the name run-vm.sh boots with ($vars_name)" \
    || bad "handcheck_prepare.sh does not copy the variables to \$out/\$name$vars_name, the name run-vm.sh looks for"

# N-313b (hand test 2026-12-07): the disks were changed before their first boot, so every undo also went back before the first-boot
# setup (which then ran again) and on BROKEN the setup used up the countdown. The first boot is marked done, the way the setup marks
# it, before the changes, so the snapshots the changes make already have it.
mark="$(grep -n 'nisse-setup-done' tools/vm/handcheck_prepare.sh | head -1 | cut -d: -f1)"
change="$(grep -n 'V run "\$\*"' tools/vm/handcheck_prepare.sh | head -1 | cut -d: -f1)"
[ -n "$mark" ] && [ -n "$change" ] && [ "$mark" -lt "$change" ] && ok "the first boot is marked done before the package changes" \
    || bad "handcheck_prepare.sh does not write /etc/nisse-setup-done before the changes (marker line ${mark:-none}, changes line ${change:-none})"

[ "$failures" = 0 ] && { echo "PASS: handcheck_prepare"; exit 0; }
echo "FAIL: handcheck_prepare ($failures)"
exit 1
