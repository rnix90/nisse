#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The drive letters (ledger N-925b, docs/experiences.md): the built nisse-drives RPM, driven the way a login drives it (nisse-experience apply runs the hook), on the
# build VM's real disks (real lsblk) and a scratch home. Needs nisse-experience built too. Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-experience; tools/rpm/build-rpm.sh nisse-drives; bash tests/rpm/test_nisse_drives.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-drives-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
erpm="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-experience-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
{ [ -n "$rpmf" ] && [ -n "$erpm" ]; } || { echo "FAIL: build nisse-experience and nisse-drives first"; exit 1; }
files="$(rpm -qlp "$rpmf")"
for f in /usr/bin/nisse-drive-letters /usr/libexec/nisse/experience.d/20-drive-letters /usr/libexec/nisse/nisse-system-partition-hint /usr/lib/udev/rules.d/90-nisse-system-partitions.rules; do
    grep -qxF "$f" <<< "$files" && ok "the package has $f" || bad "the package lacks $f"
done
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
rpm2cpio "$rpmf" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null)
rpm2cpio "$erpm" | (cd "$tmp" && cpio -idm --quiet 2>/dev/null)
sed -i "s|/usr/bin/nisse-drive-letters|$tmp/usr/bin/nisse-drive-letters|g" "$tmp/usr/libexec/nisse/experience.d/20-drive-letters"

home="$tmp/home"; mkdir -p "$home/Documents" "$home/share" "$home/state"
printf '<?xml version="1.0" encoding="UTF-8"?>\n<xbel xmlns:bookmark="http://www.freedesktop.org/standards/desktop-bookmarks">\n <bookmark href="file:///home/bert">\n  <title>Home</title>\n </bookmark>\n</xbel>\n' > "$home/share/user-places.xbel"
cp "$home/share/user-places.xbel" "$tmp/places.orig"
export HOME="$home" XDG_STATE_HOME="$home/state" XDG_DATA_HOME="$home/share"
export NISSE_EXPERIENCE_SYSTEM="$tmp/etc-experience" NISSE_EXPERIENCE_USER="$home/experience" NISSE_EXPERIENCE_STATE="$home/state/nisse" NISSE_EXPERIENCE_HOOKS="$tmp/usr/libexec/nisse/experience.d"
exe="$tmp/usr/bin/nisse-experience"

# Unix-like (the default): nothing of the drive letters exists
"$exe" apply >/dev/null
{ [ ! -e "$home/This PC" ] && cmp -s "$home/share/user-places.xbel" "$tmp/places.orig"; } && ok "Unix-like: no This PC folder and Places is exactly as it was" || bad "Unix-like shows drive letters"

# Windows-like: C: is the real root, This PC exists, Places has the lines
"$exe" set windows-like
"$exe" apply | grep -q "windows-like: 1 hook ran" && ok "the login ran the drive letters hook" || bad "the hook did not run"
[ "$(readlink "$home/This PC/Local Disk (C:)")" = "/" ] && ok "C: is the system disk, the real root" || bad "C: is not the root: $(ls "$home/This PC" 2>&1)"
[ -L "$home/This PC/Documents" ] && ok "This PC links the person's folders" || bad "no Documents link in This PC"
for hidden in etc usr var; do [ ! -e "$home/This PC/$hidden" ] || bad "This PC shows /$hidden"; done
ok "This PC does not show /etc, /usr or /var"
grep -q "<ID>nisse-drive-C</ID>" "$home/share/user-places.xbel" && grep -q "<title>This PC</title>" "$home/share/user-places.xbel" && grep -q "<title>Home</title>" "$home/share/user-places.xbel" \
    && ok "Places has This PC and C:, and still Home" || bad "Places is wrong"
before="$(cat "$home/share/user-places.xbel")"; "$exe" apply >/dev/null
[ "$before" = "$(cat "$home/share/user-places.xbel")" ] && ok "a second login changes nothing" || bad "a second login changed Places"
python3 -c 'import sys,xml.dom.minidom as m; m.parse(sys.argv[1])' "$home/share/user-places.xbel" 2>/dev/null && ok "Places is still well-formed XML" || bad "Places is no longer well-formed XML"

# back to Unix-like: everything is gone and Places is the file it was
"$exe" set unix-like; "$exe" apply >/dev/null
{ [ ! -e "$home/This PC" ] && cmp -s "$home/share/user-places.xbel" "$tmp/places.orig"; } && ok "switching back to Unix-like removes it all, exactly" || bad "switching back left something"

# the letters survive: the remembered file is there after the switch
[ -s "$home/state/nisse/drive-letters.json" ] && ok "the letters are remembered in the person's state folder" || bad "no remembered letters"

[ "$fail" -eq 0 ] && { echo "PASS: nisse-drives"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
