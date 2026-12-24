#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-925k, N-925l: rebuild a Fedora package with nisse's patch (docs/experiences.md, the last section). Run in the Fedora build VM.
#   tools/rpm/mock-build-patched.sh kf6-kio       (the patch is in packaging/rpm/kf6-kio-nisse)
# packaging/rpm/NAME-nisse holds BASE (the exact Fedora version the patch was written for, name-version-release.dist) and the patches (0001-*.patch, ...). The
# source package is fetched at exactly that version and fails when it is gone (Fedora moved on: re-base the patch, see tools/rpm/check-patched-current.sh). The
# release gets ".nisse1" appended, so the result wins over Fedora's of the same version, and the result is built in mock with the nisse repo's own library
# (nisse-pathview-devel) added beside Fedora's. The RPMs land in out/rpmbuild/RPMS/<arch>, where the rest of the nisse packages are.
set -euo pipefail
name="${1:?usage: mock-build-patched.sh NAME}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
dir="$root/packaging/rpm/$name-nisse"
cfg="$root/build/mock/nisse-f44-x86_64.cfg"
[ -f "$dir/BASE" ] || { echo "no such patch directory: $dir (BASE is missing)" >&2; exit 1; }
base="$(tr -d '[:space:]' < "$dir/BASE")"
release="$(tr -d '[:space:]' < "$root/build/FEDORA_RELEASE")"
if id -nG | tr ' ' '\n' | grep -qx mock; then mock=(mock); else mock=(sudo mock); fi
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# the source package at exactly the version the patch was written for
mkdir -p "$work/srpm" "$work/top"
dnf download --source --destdir "$work/srpm" "$base" >/dev/null 2>&1 || { echo "cannot fetch the source package $base: has Fedora moved on? (tools/rpm/check-patched-current.sh)" >&2; exit 1; }
srpm="$(ls "$work"/srpm/*.src.rpm | head -1)"
rpm -ivh --define "_topdir $work/top" "$srpm" >/dev/null
spec="$work/top/SPECS/$name.spec"
cp "$dir"/*.patch "$work/top/SOURCES/"

# the spec: the release says it is nisse's, the patches are applied, and the library is a build requirement
python3 - "$spec" "$dir" <<'PY'
import glob, os, re, sys, time
spec, d = sys.argv[1], sys.argv[2]
s = open(spec).read()
s, n = re.subn(r"^(Release:\s*\S*%\{\?dist\})\s*$", r"\1.nisse1", s, count=1, flags=re.M)
assert n == 1, "the Release line is not the usual one"
patches = sorted(os.path.basename(p) for p in glob.glob(os.path.join(d, "*.patch")))
lines = "".join("Patch%d: %s\n" % (900 + i, p) for i, p in enumerate(patches))
# only the file manager patches use nisse's path library; a patch directory with a NO_PATHVIEW file (plasma-breeze-nisse) does not
needs = "" if os.path.exists(os.path.join(d, "NO_PATHVIEW")) else "BuildRequires: pkgconfig(nisse-pathview)\n"
s, n = re.subn(r"^(Release:.*\n)", lambda m: m.group(1) + lines + needs, s, count=1, flags=re.M)
assert n == 1
when = time.strftime("%a %b %d %Y")
# the changelog line: a CHANGELOG file in the patch directory says why, else the file manager's reason
why = open(os.path.join(d, "CHANGELOG")).read().strip() if os.path.exists(os.path.join(d, "CHANGELOG")) else "nisse: paths read Windows-style for a person in the Windows-like experience"
entry = "* %s Bert <266182601+rnix90@users.noreply.github.com> - %s.nisse1\n- %s (%s)\n\n" % (when, re.search(r"^Version:\s*(\S+)", s, re.M).group(1), why, ", ".join(patches))
s, n = re.subn(r"^%changelog\n", "%changelog\n" + entry, s, count=1, flags=re.M)
if n == 0:
    s += "\n%changelog\n" + entry
open(spec, "w").write(s)
PY
rpmbuild -bs "$spec" --define "_topdir $work/top" >/dev/null
nsrpm="$(ls "$work"/top/SRPMS/*.src.rpm | head -1)"

# nisse's own library, in a repository the chroot can see
mkdir -p "$work/repo"
if [ ! -f "$dir/NO_PATHVIEW" ]; then
    cp "$root"/out/rpmbuild/RPMS/*/nisse-pathview-*.rpm "$work/repo/" 2>/dev/null || { echo "build nisse-pathview first: tools/rpm/build-rpm.sh nisse-pathview" >&2; exit 1; }
fi
createrepo_c --quiet "$work/repo"
res="$work/result"
mkdir -p "$res"
keep_logs() { rc=$?; if [ "$rc" != 0 ]; then mkdir -p "$root/out/mock-logs"; cp -r "$res"/. "$root/out/mock-logs/" 2>/dev/null || true; echo "the build failed: mock logs are in out/mock-logs" >&2; fi; rm -rf "$work"; exit "$rc"; }
trap keep_logs EXIT
run_cfg="$work/nisse-run.cfg"
{ cat "$cfg"; cat <<CFG
config_opts['root'] = 'nisse-f$release-x86_64-patched'
CFG
} > "$run_cfg"
"${mock[@]}" -r "$run_cfg" --addrepo="file://$work/repo" --resultdir "$res" --rebuild "$nsrpm"
mkdir -p "$root/out/rpmbuild/RPMS/x86_64" "$root/out/rpmbuild/SRPMS"
for f in "$res"/*.x86_64.rpm "$res"/*.noarch.rpm; do
    [ -f "$f" ] || continue
    case "$f" in *-debuginfo-*|*-debugsource-*) continue ;; esac
    cp "$f" "$root/out/rpmbuild/RPMS/x86_64/"
done
cp "$res"/*.src.rpm "$root/out/rpmbuild/SRPMS/"
ls "$root"/out/rpmbuild/RPMS/x86_64/ | grep "^$name-.*nisse1" | head -20
