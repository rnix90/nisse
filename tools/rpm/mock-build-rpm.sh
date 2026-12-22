#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-906: build packaging/rpm/NAME/NAME.spec in a clean mock chroot that sees only Fedora's release repository (build/mock/nisse-f44-x86_64.cfg), the
# repository the ISO is built from. The RPMs land in out/rpmbuild/RPMS/<arch>, where tools/rpm/build-rpm.sh puts them. Run in the Fedora build VM.
#   tools/rpm/mock-build-rpm.sh NAME
# A staged copy of the tree is bind mounted into the chroot (mock --rebuild wipes anything copied in), so a build never writes into the repository (cargo's
# target directory lands in the copy), and the specs get the same defines as build-rpm.sh. Needs mock; a user outside the mock group runs it through sudo.
set -euo pipefail
name="${1:?usage: mock-build-rpm.sh NAME}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
dir="$root/packaging/rpm/$name"
cfg="$root/build/mock/nisse-f44-x86_64.cfg"
[ -f "$dir/$name.spec" ] || { echo "no such spec: $dir/$name.spec" >&2; exit 1; }
[ -f "$cfg" ] || { echo "no mock config: $cfg" >&2; exit 1; }
release="$(tr -d '[:space:]' < "$root/build/FEDORA_RELEASE")"
case "$cfg" in *"-f$release-"*) ;; *) echo "the mock config is not for Fedora $release (build/FEDORA_RELEASE)" >&2; exit 1 ;; esac
if id -nG | tr ' ' '\n' | grep -qx mock; then mock=(mock); else mock=(sudo mock); fi

work="$(mktemp -d)"
res="$work/result"; stage="$work/nisse-src"; mkdir -p "$res" "$stage"
# on a failure the mock logs are kept in out/mock-logs (the result directory is a temporary one)
keep_logs() { rc=$?; if [ "$rc" != 0 ]; then mkdir -p "$root/out/mock-logs"; cp -r "$res"/. "$root/out/mock-logs/" 2>/dev/null || true; echo "the build failed: mock logs are in out/mock-logs (the build.log in rpms/)" >&2; fi; rm -rf "$work"; exit "$rc"; }
trap keep_logs EXIT
in_chroot=/builddir/nisse-src
defs=(--define "nisse_root $in_chroot" --define "fedora_release $release" --define "nisse_product $(tr -d '[:space:]' < "$root/build/PRODUCT_VERSION")")

# the tree without the build output and the git history, writable by the chroot's build user
tar -C "$root" --exclude=./out --exclude=./.git --exclude=./services/target --exclude=./panel/build -cf - . | tar -C "$stage" -xf -
chmod -R a+rwX "$stage"
# this run's config: the checked-in one plus the bind mount of that copy
run_cfg="$work/nisse-run.cfg"
# (the checked-in file is copied, not include()d: mock fails on a nested include of an absolute path, seen 2026-12-21)
{ cat "$cfg"; cat <<CFG
config_opts['root'] = 'nisse-f$release-x86_64-run'
config_opts['plugin_conf']['bind_mount_enable'] = True
config_opts['plugin_conf']['bind_mount_opts']['dirs'].append(('$stage', '$in_chroot'))
CFG
} > "$run_cfg"
m() { "${mock[@]}" -r "$run_cfg" "$@"; }

# 1. the source RPM (a spec parse and the sources next to the spec)
m "${defs[@]}" --buildsrpm --spec "$dir/$name.spec" --sources "$dir" --resultdir "$res/srpm"
srpm="$(ls "$res"/srpm/*.src.rpm | head -1)"
# 2. the build, in a fresh chroot (mock installs the build requirements)
m "${defs[@]}" --rebuild "$srpm" --resultdir "$res/rpms"

for f in "$res"/rpms/*.rpm; do
    case "$f" in *.src.rpm) continue ;; esac
    arch="$(rpm -qp --qf '%{ARCH}' "$f")"
    mkdir -p "$root/out/rpmbuild/RPMS/$arch"
    cp -f "$f" "$root/out/rpmbuild/RPMS/$arch/"
    echo "built: out/rpmbuild/RPMS/$arch/$(basename "$f")"
done
