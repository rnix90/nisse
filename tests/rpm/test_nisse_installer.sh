#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-installer RPM (the nisse Anaconda profile, N-304). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-installer
# The last step runs Anaconda's own automatic partitioning (tools/spike/autopart_dryrun.py, nothing is written) with the
# packaged profile and needs anaconda-core, libblockdev-btrfs, libblockdev-lvm and libblockdev-dm in the VM.
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }

rpmf="$(ls -v out/rpmbuild/RPMS/noarch/nisse-installer-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || fail "nisse-installer RPM not found (run tools/rpm/build-rpm.sh nisse-installer)"
member() { local t; t="$(mktemp)"; rpm2cpio "$rpmf" | cpio -i --to-stdout --quiet "./$1" > "$t"; cat "$t"; rm -f "$t"; }   # through a file: "member | grep -q" would cut cpio off (SIGPIPE)

files="$(rpm -qlp "$rpmf")"
printf '%s\n' "$files" | grep -qxF /etc/anaconda/profile.d/nisse.conf || fail "RPM lacks /etc/anaconda/profile.d/nisse.conf"
printf '%s\n' "$files" | grep -qx '/etc/anaconda/profile.d' && fail "must not own /etc/anaconda/profile.d (anaconda-core does)"
printf '%s
' "$files" | grep -qxF /usr/libexec/nisse/nisse-installer-text || fail "RPM lacks the installer wording script (N-516)"
rpm -qp --filetriggers "$rpmf" 2>/dev/null | grep -q "anaconda-webui" || fail "RPM lacks the file trigger on anaconda-webui (N-516)"
rpm -qp --requires "$rpmf" | grep -q 'anaconda-core' || fail "RPM must require anaconda-core (it reads the profile)"
[ "$(rpm -qp --qf '%{LICENSE}' "$rpmf")" = "GPL-2.0-or-later" ] || fail "License must be GPL-2.0-or-later"

# N-901e: the install-only start (a session of its own, a unit that is conditional on nisse.install, a preset that enables it)
for f in /usr/libexec/nisse/nisse-install-mode /usr/libexec/nisse/nisse-install-session /usr/libexec/nisse/nisse-install-client /usr/lib/systemd/system/nisse-install-mode.service \
         /usr/lib/systemd/system-preset/83-nisse-installer.preset /usr/share/doc/nisse-installer/install-only-start.md; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "RPM lacks $f (N-901e)"
done
modes="$(rpm -qp --qf '[%{FILEMODES:perms} %{FILENAMES}\n]' "$rpmf")"
for f in /usr/libexec/nisse/nisse-install-mode /usr/libexec/nisse/nisse-install-session /usr/libexec/nisse/nisse-install-client; do
    grep -q "^-rwxr-xr-x $f\$" <<< "$modes" || fail "$f must be mode 0755"
done
member usr/lib/systemd/system-preset/83-nisse-installer.preset | grep -qx 'enable nisse-install-mode.service' || fail "the preset must enable nisse-install-mode.service"
printf '%s\n' "$files" | grep -q 'wayland-sessions' && fail "the install session file must not ship (it would be a login choice on an installed system); the unit writes it for one start"

conf="$(member etc/anaconda/profile.d/nisse.conf)"
printf '%s\n' "$conf" | grep -qx 'profile_id = nisse' || fail "profile_id must be nisse"
printf '%s\n' "$conf" | grep -qx 'os_id = nisse' || fail "must be detected from os-release ID=nisse (Anaconda ignores ID_LIKE)"
printf '%s\n' "$conf" | grep -qx 'base_profile = fedora' || fail "must inherit the fedora profile (efi_dir = fedora, btrfs defaults)"
printf '%s\n' "$conf" | grep -qx 'default_scheme = BTRFS' || fail "default_scheme must be BTRFS"
printf '%s\n' "$conf" | grep -qx 'btrfs_compression = zstd:1' || fail "btrfs_compression must be zstd:1"
for mp in '/ ' '/home ' '/var/log ' '/var/cache '; do
    printf '%s\n' "$conf" | grep -qE "^    ${mp}" || fail "default_partitioning must list $mp"
done
printf '%s\n' "$conf" | grep -qE '^    /var/lib/' && fail "no model-store subvolume until a backend defines a path (N-302)"

# Anaconda itself: load the packaged profile for ID=nisse and plan a disk (UEFI, nothing written)
python3 -c "import pyanaconda" 2>/dev/null || fail "anaconda-core is not installed in this VM (see docs/storage-spike.md, Reproduce)"
sudo cp "$(dirname "$0")/../../packaging/rpm/nisse-installer/nisse.conf" /etc/anaconda/profile.d/nisse.conf
trap 'sudo rm -f /etc/anaconda/profile.d/nisse.conf' EXIT
plan="$(sudo python3 tools/spike/autopart_dryrun.py --id nisse 2>&1 | grep -v 'failed to load')"
echo "$plan" | grep -E 'default_scheme|subvolume|partition ' | cut -c1-120
echo "$plan" | grep -q 'default_scheme    : 1' || fail "Anaconda did not select the BTRFS scheme for ID=nisse"
echo "$plan" | grep -q 'btrfs_compression : zstd:1' || fail "compression not zstd:1"
subs="$(echo "$plan" | grep -c 'btrfs subvolume')"
[ "$subs" = "4" ] || fail "expected exactly 4 subvolumes, Anaconda planned $subs"
for want in 'root  .*mount=/ ' 'home  .*mount=/home ' 'var_log  .*mount=/var/log ' 'var_cache  .*mount=/var/cache '; do
    echo "$plan" | grep -E "^ +${want}" | grep -q 'btrfs subvolume' || fail "no planned subvolume for: $want"
done

# N-901s: the notice about a locked Windows, only there, and Not Now stops
n="$(mktemp -d)"
rpm2cpio "$rpmf" | (cd "$n" && cpio -idm --quiet './usr/libexec/nisse/*')
notice="$n/usr/libexec/nisse/nisse-install-notice"
printf '#!/bin/sh\nprintf "%%s\\n" "$@" > %s/said\nexit $(cat %s/answer)\n' "$n" "$n" > "$n/dialog"; chmod +x "$n/dialog"
printf '#!/bin/sh\ncat %s/kinds\n' "$n" > "$n/lsblk"; chmod +x "$n/lsblk"
ask() { rm -f "$n/said"; echo "$1" > "$n/answer"; NISSE_LSBLK="$n/lsblk" NISSE_KDIALOG="$n/dialog" sh "$notice"; }
printf 'vfat\n\nBitLocker\nntfs\n' > "$n/kinds"
ask 0 && grep -q 'recovery key' "$n/said" || fail "no word about BitLocker's recovery key"
if ask 1; then fail "Not Now does not stop the installer"; fi
ask 254 || fail "a dialog that cannot be shown stops the install"
printf 'vfat\nntfs\nbtrfs\n' > "$n/kinds"
ask 1 && [ ! -e "$n/said" ] || fail "the notice speaks where nothing is locked"
# anaconda-live's own file says "Exec=liveinst"; the full path is accepted too, in case a later version writes it
for start in liveinst /usr/bin/liveinst; do
    printf '[Desktop Entry]\nName=Install to Hard Drive\nExec=%s\n' "$start" > "$n/icon.desktop"
    sh "$n/usr/libexec/nisse/nisse-installer-icon" "$n/icon.desktop"; sh "$n/usr/libexec/nisse/nisse-installer-icon" "$n/icon.desktop"
    grep -qx 'Exec=/usr/libexec/nisse/nisse-install-client' "$n/icon.desktop" || fail "the live desktop's icon does not open the installer through the notice (Exec=$start)"
done
rm -rf "$n"
out="$(rpmlint "$rpmf" 2>&1 || true)"
echo "$out" | tail -3
errors="$(echo "$out" | grep -oE '[0-9]+ errors' | tail -1 | cut -d' ' -f1)"
[ "${errors:-0}" = "0" ] || fail "rpmlint reported $errors errors"
echo "PASS: nisse-installer"
