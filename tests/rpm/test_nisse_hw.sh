#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-hw RPM. Run in the Fedora build VM after: tools/rpm/build-rpm.sh nisse-hw
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }

rpmf="$(ls -v out/rpmbuild/RPMS/noarch/nisse-hw-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || fail "nisse-hw RPM not found (run tools/rpm/build-rpm.sh nisse-hw)"
member() { local t; t="$(mktemp)"; rpm2cpio "$rpmf" | cpio -i --to-stdout --quiet "./$1" > "$t"; cat "$t"; rm -f "$t"; }   # through a file: "member | grep -q" would cut cpio off (SIGPIPE)

files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-hwroute /usr/share/nisse/hw/profiles.toml /usr/lib/systemd/system/nisse-hwroute.service \
         /usr/lib/systemd/system-preset/81-nisse-hw.preset /usr/lib/systemd/system/nisse-hwroute-report.service          /usr/share/anaconda/post-scripts/90-nisse-hwroute.ks \
         /usr/share/nisse/hw/linux-surface.repo /usr/share/nisse/hw/surface.asc /usr/libexec/nisse/nisse-hw-notice /etc/xdg/autostart/nisse-hw-notice.desktop; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "RPM lacks $f"
done
printf '%s\n' "$files" | grep -qx '/usr/share/nisse' && fail "nisse-hw must not own /usr/share/nisse itself (nisse-release-common does)"
rpm -qp --requires "$rpmf" | grep -q 'nisse-release-common' || fail "nisse-hw must require nisse-release-common (owner of /usr/share/nisse)"
printf '%s\n' "$files" | grep -qE '/site-packages/nisse_hw/route\.py$' || fail "RPM lacks the nisse_hw package"
printf '%s\n' "$files" | grep -qE '/site-packages/nisse_hw/detect\.py$' || fail "RPM lacks nisse_hw.detect"

member usr/lib/systemd/system-preset/81-nisse-hw.preset | grep -qx 'enable nisse-hwroute.service' || fail "preset must enable nisse-hwroute.service"
member usr/lib/systemd/system/nisse-hwroute.service | grep -qx 'ConditionKernelCommandLine=!rd.live.image' || fail "unit must skip live sessions"
member usr/lib/systemd/system/nisse-hwroute.service | grep -qx 'RestartPreventExitStatus=1' || fail "unit must not restart after nisse-hwroute gives up (exit 1)"
# review N-812d: as a oneshot it held multi-user.target until the kernel and drivers were in, past the update watchdog's limit
member usr/lib/systemd/system/nisse-hwroute.service | grep -qx 'Type=exec' || fail "unit must be Type=exec so the boot targets do not wait for it"
member usr/lib/systemd/system-preset/81-nisse-hw.preset | grep -qx 'enable nisse-hwroute-report.service' || fail "preset must enable the live report unit"
report="$(member usr/lib/systemd/system/nisse-hwroute-report.service)"
printf '%s
' "$report" | grep -qx 'ConditionKernelCommandLine=rd.live.image' || fail "report unit must run only in live sessions"
printf '%s
' "$report" | grep -qx 'ExecStart=/usr/bin/nisse-hwroute --dry-run' || fail "report unit must only do a dry run"
member usr/share/anaconda/post-scripts/90-nisse-hwroute.ks | grep -q 'nisse-hwroute' || fail "anaconda post-script must call nisse-hwroute"
# N-910b: the key that is shipped is the pinned one, and the installer leaves the blue screen to the first login
fpr="$(member usr/share/nisse/hw/surface.asc | gpg --show-keys --with-colons 2>/dev/null | awk -F: '/^fpr/ {print $10; exit}')"
grep -q "^PINNED_FPR=\"$fpr\"$" tools/rpm/mirror-surface.sh || fail "the linux-surface key in the RPM is not the pinned one ($fpr)"
member usr/share/anaconda/post-scripts/90-nisse-hwroute.ks | grep -q 'nisse-hwroute --installing' || fail "the installer must not ask for a Secure Boot enrollment nobody has explained yet"
# the notice: which words for which state, and silence everywhere else
n="$(mktemp -d)"; member usr/libexec/nisse/nisse-hw-notice > "$n/notice"
printf '#!/bin/sh\nprintf "%%s\\n" "$@" >> "%s"\n' "$n/said" > "$n/dialog"; chmod +x "$n/dialog"
notice() { # STATE KERNEL
    : > "$n/said"; printf '%s' "$1" > "$n/state.json"
    NISSE_HW_STATE="$n/state.json" NISSE_HW_KERNEL="$2" NISSE_HW_DIALOG="$n/dialog" NISSE_HW_RESTART="touch $n/restarted" bash "$n/notice"
}
notice '{"profile": "surface", "status": "waiting-for-secure-boot-key", "attempts": 1}' 6.19.10
grep -q 'Enroll MOK' "$n/said" && grep -q 'password: surface' "$n/said" && [ -e "$n/restarted" ] || fail "the notice does not explain the blue screen, or Restart Now does not restart"
notice '{"profile": "surface", "status": "done", "attempts": 1}' 6.19.10-200.fc44; grep -q 'is installed' "$n/said" || fail "nothing says that a restart is needed for the new kernel"
notice '{"profile": "surface", "status": "done", "attempts": 1}' 7.3.10-1.surface.fc44; [ ! -s "$n/said" ] || fail "the notice speaks although all is done"
notice '{"profile": "generic", "status": "done", "attempts": 1}' 6.19.10; [ ! -s "$n/said" ] || fail "the notice speaks on a computer that is no Surface"
rm -rf "$n"
# with --live: linux-surface's repository really gives the packages, checked against the pinned key
if [ "${1:-}" = "--live" ]; then
    l="$(mktemp -d)"; mkdir -p "$l/repos"; member usr/share/nisse/hw/linux-surface.repo | sed "s#file:///usr/share/nisse/hw/surface.asc#file://$l/surface.asc#" > "$l/repos/linux-surface.repo"
    member usr/share/nisse/hw/surface.asc > "$l/surface.asc"
    cp /etc/yum.repos.d/fedora.repo "$l/repos/"
    sudo dnf --quiet -y --releasever=44 --installroot="$l/root" --setopt=reposdir="$l/repos" --setopt=cachedir="$l/cache" --setopt=install_weak_deps=0 --setopt=tsflags=test \
        install kernel-surface kernel-surface-default-watchdog iptsd libwacom-surface surface-secureboot > "$l/log" 2>&1 && echo "ok   dnf takes every Surface package from the project's repository, signatures checked" \
        || { tail -8 "$l/log"; sudo rm -rf "$l"; fail "dnf did not take the Surface packages"; }
    sudo rm -rf "$l"
fi
rpm -qp --requires "$rpmf" | grep -q 'dnf5-plugins' || fail "RPM must require dnf5-plugins (config-manager, copr)"
[ "$(rpm -qp --qf '%{LICENSE}' "$rpmf")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"

out="$(rpmlint "$rpmf" 2>&1 || true)"
echo "$out" | tail -3
errors="$(echo "$out" | grep -oE '[0-9]+ errors' | tail -1 | cut -d' ' -f1)"
[ "${errors:-0}" = "0" ] || fail "rpmlint reported $errors errors"
echo "PASS: nisse-hw"
