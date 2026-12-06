#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-welcome RPM (the Claude Code setup window, ledger N-515c and N-515a). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-welcome
set -euo pipefail
cd "$(dirname "$0")/../.."

fail() { echo "FAIL: $*" >&2; exit 1; }
ok() { echo "ok   $*"; }
rpm_path="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-welcome-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpm_path" ] || fail "nisse-welcome RPM not found (run tools/rpm/build-rpm.sh nisse-welcome)"

files="$(rpm -qlp "$rpm_path")"
for f in /usr/bin/nisse-welcome /usr/share/applications/nisse-claude-setup.desktop /etc/xdg/autostart/nisse-claude-setup-autostart.desktop \
         /etc/xdg/autostart/nisse-live-desktop.desktop /usr/share/nisse/live/nisse-install-claude-code.desktop /usr/libexec/nisse/nisse-live-desktop \
         /usr/share/applications/nisse-welcome-tour.desktop /etc/xdg/autostart/nisse-welcome-tour-autostart.desktop; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "nisse-welcome lacks $f"
done
echo "ok   the program, the menu entry, the two autostart entries, the live launcher and the live script are in the package"

req="$(rpm -qp --requires "$rpm_path")"
printf '%s\n' "$req" | grep -qxE "nisse-firstboot( .*)?" || fail "nisse-welcome must require nisse-firstboot (the install step runs nisse-fetch-claude)"
printf '%s\n' "$req" | grep -qx "nisse-firstboot >= 0.1-4" || fail "nisse-welcome must require nisse-firstboot >= 0.1-4 (its room check, exit 73, N-515d)"
printf '%s\n' "$req" | grep -qxE "nisse-avatars( .*)?" || fail "nisse-welcome must require nisse-avatars (the tour's sticker)"
[ "$(rpm -qp --qf '%{LICENSE}' "$rpm_path")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"
echo "ok   requires nisse-firstboot, GPL-2.0-or-later"

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
cmp -s <(tail -n +2 "$scratch/usr/libexec/nisse/nisse-live-desktop") <(tail -n +2 packaging/rpm/nisse-welcome/nisse-live-desktop) || fail "the live script differs from its source"
# the program starts and answers --help without a display (the QML module is inside the binary)
help="$(QT_QPA_PLATFORM=offscreen "$scratch/usr/bin/nisse-welcome" --help 2>&1 | head -3)"
printf '%s\n' "$help" | grep -q -- '--claude\|Usage' && ok "the installed program starts and answers --help" || fail "the program does not run: $help"

out="$(rpmlint "$rpm_path" 2>&1 || true)"
errs="$(printf '%s\n' "$out" | grep -c ': E: ' || true)"
[ "$errs" = 0 ] || { printf '%s\n' "$out" | grep ': E: '; fail "rpmlint: $errs error(s)"; }
echo "ok   rpmlint: 0 errors"
echo "PASS: nisse-welcome"
