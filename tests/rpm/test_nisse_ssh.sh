#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-ssh RPM (the SSH install choice, ledger N-517). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-ssh
set -euo pipefail
cd "$(dirname "$0")/../.."

RPMS=out/rpmbuild/RPMS/noarch
fail() { echo "FAIL: $*" >&2; exit 1; }
rpm_path="$(ls -v "$RPMS"/nisse-ssh-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpm_path" ] || fail "nisse-ssh RPM not found (run tools/rpm/build-rpm.sh nisse-ssh)"

files="$(rpm -qlp "$rpm_path")"
for f in /usr/share/nisse/choices.d/60-ssh.toml /usr/libexec/nisse/nisse-ssh-setup /usr/lib/systemd/system-preset/84-nisse-ssh.preset; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "nisse-ssh lacks $f"
done
printf '%s\n' "$files" | grep -q '/etc/ssh' && fail "the package ships something under /etc/ssh: nothing may be switched on at install"
echo "ok   the manifest and the script are in the package, and nothing under /etc/ssh"

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
[ -x "$scratch/usr/libexec/nisse/nisse-ssh-setup" ] || fail "the script is not executable"
cmp -s <(tail -n +2 "$scratch/usr/libexec/nisse/nisse-ssh-setup") <(tail -n +2 packaging/rpm/nisse-ssh/nisse-ssh-setup) || fail "the script differs from its source"
cmp -s "$scratch/usr/share/nisse/choices.d/60-ssh.toml" packaging/rpm/nisse-ssh/choice-ssh.toml || fail "the manifest differs from its source"
echo "ok   the script is executable and both are the sources"

engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    "$engine" validate "$scratch/usr/share/nisse/choices.d" >/dev/null || fail "nisse-choices validate rejects the shipped manifest"
    echo "ok   the manifest passes nisse-choices validate"
fi

req="$(rpm -qp --requires "$rpm_path")"
for dep in openssh-server firewalld; do
    printf '%s\n' "$req" | grep -qxE "$dep( .*)?" || fail "nisse-ssh must require $dep"
done
[ "$(rpm -qp --qf '%{LICENSE}' "$rpm_path")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"
[ "$(rpm -qp --qf '%{ARCH}' "$rpm_path")" = "noarch" ] || fail "must be noarch"
echo "ok   requires openssh-server and firewalld, GPL-2.0-or-later, noarch"

out="$(rpmlint "$rpm_path" 2>&1 || true)"
errs="$(printf '%s\n' "$out" | grep -c ': E: ' || true)"
[ "$errs" = 0 ] || { printf '%s\n' "$out" | grep ': E: '; fail "rpmlint: $errs error(s)"; }
echo "ok   rpmlint: 0 errors"
echo "PASS: nisse-ssh"
