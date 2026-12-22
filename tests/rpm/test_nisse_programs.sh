#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Installed Programs (ledger N-925c): the built nisse-programs RPM installed for real in the build VM (needs sudo), its record of what came with nisse, and the program's
# list on this machine's real rpm database. It removes the package again at the end. Run after: tools/rpm/build-rpm.sh nisse-programs
#   bash tests/rpm/test_nisse_programs.sh
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-programs-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || { echo "FAIL: build nisse-programs first"; exit 1; }
sudo -n true 2>/dev/null || { echo "FAIL: this test installs the package, so it needs sudo"; exit 1; }

sudo rm -f /var/lib/nisse/system-packages
sudo rpm -U --nodeps --force "$rpmf" >/dev/null 2>&1 && ok "the package installs" || { bad "the package does not install"; exit 1; }
rec=/var/lib/nisse/system-packages
[ -s "$rec" ] && ok "the record of what came with nisse is written at the first install" || bad "no record after the install"
for p in nisse-programs bash rpm; do grep -qx "$p" "$rec" && ok "the record has $p" || bad "the record lacks $p"; done
n="$(wc -l < "$rec")"; [ "$n" -gt 50 ] && ok "the record has the whole system ($n packages)" || bad "the record is too short ($n)"
sort -c "$rec" 2>/dev/null && ok "the record is sorted, one name per line" || bad "the record is not sorted"

# a later install does not move the record: it is what came with nisse, not what the person added since
cp "$rec" /tmp/record.before
sudo rpm -U --nodeps --force "$rpmf" >/dev/null 2>&1
cmp -s "$rec" /tmp/record.before && ok "an upgrade leaves the record as it was" || bad "an upgrade changed the record"
sudo rpm -e --nodeps nisse-programs >/dev/null 2>&1; sudo rpm -i --nodeps "$rpmf" >/dev/null 2>&1
cmp -s "$rec" /tmp/record.before && ok "even a removal and a new install keep the record" || bad "a reinstall rewrote the record"

# the list on this machine's real rpm database: everything in the record stays, with the sentence
out="$(/usr/bin/nisse-programs list)"
python3 - "$out" <<'PY' && ok "the list is JSON; every program that came with nisse says so and is not removable" || bad "the list is wrong"
import json, sys
d = json.loads(sys.argv[1])
progs = d["programs"]
assert progs, "no programs listed"
for p in progs:
    if p["source"] == "rpm":
        assert p["removable"] is False, p
        assert p["why_not"], p
PY
# a program installed after the record is the person's own: build and install a test package
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"; sudo rpm -e --nodeps zz-later-testapp >/dev/null 2>&1; rm -f /tmp/record.before' EXIT
mkdir -p "$tmp/SPECS" "$tmp/BUILD"
cat > "$tmp/SPECS/t.spec" <<'SPEC'
Name: zz-later-testapp
Version: 1
Release: 1
Summary: test
License: GPL-2.0-or-later
BuildArch: noarch
%description
test
%install
mkdir -p %{buildroot}/usr/share/applications
printf '[Desktop Entry]\nType=Application\nName=Zzz Later Program\nExec=/bin/true\nIcon=x\n' > %{buildroot}/usr/share/applications/zzz-later.desktop
%files
/usr/share/applications/zzz-later.desktop
SPEC
rpmbuild -bb --define "_topdir $tmp" --define "_builddir $tmp/BUILD" "$tmp/SPECS/t.spec" >/dev/null 2>&1
sudo rpm -i --nodeps "$tmp"/RPMS/noarch/zz-later-testapp-1-1.noarch.rpm >/dev/null 2>&1 && ok "a program is installed after the record" || bad "could not install the test program"
line="$(/usr/bin/nisse-programs list | python3 -c 'import json,sys; [print(p["removable"], p["package"]) for p in json.load(sys.stdin)["programs"] if p["id"]=="zzz-later.desktop"]')"
[ "$line" = "True zz-later-testapp" ] && ok "the later program is listed and can be removed" || bad "unexpected: $line"
sudo /usr/bin/nisse-programs remove zzz-later.desktop >/dev/null 2>&1; rpm -q zz-later-testapp >/dev/null 2>&1 && bad "the program is still installed after removing it" || ok "removing it from the list removed the package"
/usr/bin/nisse-programs list | grep -q zzz-later.desktop && bad "it is still listed" || ok "and it is gone from the list"
# a program that came with nisse is refused, in a sentence
/usr/bin/nisse-programs remove org.kde.kmenuedit.desktop 2>&1 | grep -q "stays" && ok "removing something that came with nisse is refused with a sentence" || bad "no refusal for a system program"
rpm -q kmenuedit >/dev/null 2>&1 && ok "and it is still installed" || echo "note: kmenuedit not installed in this VM"

[ "$fail" -eq 0 ] && { echo "PASS: nisse-programs"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
