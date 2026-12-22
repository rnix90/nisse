#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-904: a signed repo. tools/rpm/sign-repo.sh signs every RPM and the repository metadata; a machine with gpgcheck and repo_gpgcheck on installs from
# it, and refuses a tampered package, tampered metadata and an unsigned package. Run in the Fedora build VM (needs rpm-build, rpm-sign, createrepo_c,
# dnf and sudo for the install root). Uses a throwaway key in a scratch GNUPGHOME: the real key (N-903) is never touched by a test.
set -u
cd "$(dirname "$0")/../.."
root="$PWD"
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
sign="$root/tools/rpm/sign-repo.sh"
[ -x "$sign" ] || { echo "FAIL no executable $sign"; exit 1; }

w="$(mktemp -d)"; trap 'sudo rm -rf "$w"' EXIT
export GNUPGHOME="$w/gnupg"; mkdir -m 700 "$GNUPGHOME"
gpg --batch --quiet --passphrase '' --quick-generate-key "nisse test key <test@nisse.invalid>" rsa3072 sign never 2>/dev/null
keyid="$(gpg --list-keys --with-colons | awk -F: '/^fpr/ {print $10; exit}')"
[ -n "$keyid" ] && ok "a throwaway key was made" || { bad "no throwaway key"; exit 1; }

# a tiny package, built twice with different names so one can be tampered and one left unsigned
mkpkg() { # NAME
    mkdir -p "$w/rpmbuild"/{SPECS,SOURCES,RPMS,BUILD}
    cat > "$w/rpmbuild/SPECS/$1.spec" <<SPEC
Name: $1
Version: 1
Release: 1
Summary: test package
License: GPL-2.0-or-later
BuildArch: noarch
%description
test
%install
mkdir -p %{buildroot}/usr/share/$1
echo $1 > %{buildroot}/usr/share/$1/id
%files
/usr/share/$1/id
SPEC
    rpmbuild -bb --quiet --define "_topdir $w/rpmbuild" "$w/rpmbuild/SPECS/$1.spec" >/dev/null 2>&1
}
mkpkg nisse-test-good; mkpkg nisse-test-bad
good="$w/rpmbuild/RPMS/noarch/nisse-test-good-1-1.noarch.rpm"; badp="$w/rpmbuild/RPMS/noarch/nisse-test-bad-1-1.noarch.rpm"
[ -f "$good" ] && [ -f "$badp" ] && ok "two test packages were built" || { bad "test packages were not built"; exit 1; }

# the signed repo
repo="$w/repo"
NISSE_REPO_SRC="$w/rpmbuild/RPMS/noarch" NISSE_REPO_OUT="$repo" "$sign" "$keyid" >"$w/sign.log" 2>&1 && ok "sign-repo.sh ran" || { bad "sign-repo.sh failed: $(tail -3 "$w/sign.log")"; exit 1; }
[ -f "$repo/RPM-GPG-KEY-nisse" ] && ok "the public key is exported next to the repo" || bad "no RPM-GPG-KEY-nisse in the repo"
[ -f "$repo/repodata/repomd.xml.asc" ] && ok "the metadata has a detached signature" || bad "no repomd.xml.asc"
rpm -qp --qf '%{SIGPGP:pgpsig}%{RSAHEADER:pgpsig}\n' "$repo/nisse-test-good-1-1.noarch.rpm" 2>/dev/null | grep -qi "key id" && ok "the package carries a signature" || bad "the package is not signed"

# a machine's view of it
conf() { # DIR GPGCHECK REPOGPGCHECK : a reposdir with the one repo
    mkdir -p "$1/repos"
    cat > "$1/repos/test.repo" <<REPO
[nisse-test]
name=nisse test
baseurl=file://$repo
enabled=1
gpgcheck=$2
repo_gpgcheck=$3
gpgkey=file://$repo/RPM-GPG-KEY-nisse
REPO
}
install_try() { # DIR PACKAGE : try to install into an empty root, with the repo of DIR; returns dnf's status
    sudo rm -rf "$1/root"; mkdir -p "$1/root"
    sudo dnf --quiet --assumeyes --releasever=44 --installroot="$1/root" --setopt=reposdir="$1/repos" --setopt=cachedir="$1/cache" --setopt=install_weak_deps=0 \
        --disablerepo='*' --enablerepo=nisse-test install "$2" >"$1/dnf.log" 2>&1
}
m="$w/machine"; conf "$m" 1 1
install_try "$m" nisse-test-good && [ -f "$m/root/usr/share/nisse-test-good/id" ] && ok "gpgcheck and repo_gpgcheck on: the signed package installs" || bad "the signed package did not install: $(tail -3 "$m/dnf.log")"

# 1. an attacker swaps a package and rebuilds the metadata unsigned: repo_gpgcheck refuses it
t1="$w/t1"; cp -r "$repo" "$t1"; printf 'tamper' >> "$t1/nisse-test-good-1-1.noarch.rpm"; rm -rf "$t1/repodata"; createrepo_c --quiet "$t1"
cp "$repo/RPM-GPG-KEY-nisse" "$t1/"; sed "s#file://$repo#file://$t1#g" "$m/repos/test.repo" > "$m/repos/t1.repo"; mv "$m/repos/t1.repo" "$m/repos/test.repo"
sudo rm -rf "$m/cache"
install_try "$m" nisse-test-good && bad "tampered package with unsigned metadata was INSTALLED" || { grep -qi "signature\|gpg\|verif" "$m/dnf.log" && ok "a tampered package with rebuilt unsigned metadata is refused (repo_gpgcheck): $(grep -i -m1 "signature\|gpg\|verif" "$m/dnf.log" | cut -c1-110)" || bad "refused, but not for a signature reason: $(tail -2 "$m/dnf.log")"; }

# 2. the same with repo_gpgcheck off: the package signature itself must refuse it
conf "$m" 1 0; sed -i "s#file://$repo#file://$t1#g" "$m/repos/test.repo"; sudo rm -rf "$m/cache"
install_try "$m" nisse-test-good && bad "a tampered package was INSTALLED with gpgcheck on" || { grep -qi "signature\|gpg\|verif\|digest" "$m/dnf.log" && ok "a tampered package is refused by its own signature (gpgcheck): $(grep -i -m1 "signature\|gpg\|verif\|digest" "$m/dnf.log" | cut -c1-110)" || bad "refused, but not for a signature reason: $(tail -2 "$m/dnf.log")"; }

# 3. an unsigned package put in a repo: refused
t3="$w/t3"; mkdir -p "$t3"; cp "$repo/RPM-GPG-KEY-nisse" "$t3/"; cp "$badp" "$t3/"; createrepo_c --quiet "$t3"
conf "$m" 1 0; sed -i "s#file://$repo#file://$t3#g" "$m/repos/test.repo"; sudo rm -rf "$m/cache"
install_try "$m" nisse-test-bad && bad "an unsigned package was INSTALLED with gpgcheck on" || { grep -qi "signature\|gpg\|verif" "$m/dnf.log" && ok "an unsigned package is refused with gpgcheck on: $(grep -i -m1 "signature\|gpg\|verif" "$m/dnf.log" | cut -c1-110)" || bad "refused, but not for a signature reason: $(tail -2 "$m/dnf.log")"; }

echo
[ "$fail" = 0 ] && echo "PASS: signed repo" || { echo "$fail failed"; exit 1; }
