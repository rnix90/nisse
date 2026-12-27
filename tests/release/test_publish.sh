#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-905: tools/release/publish.py. A machine with every check on installs from what it lays out, the index at one address and the packages at another, as on GitHub. Uploading
# is tried against a stand-in gh and a local git repository. Run in the Fedora build VM; the key is a throwaway one and nothing leaves the computer.
set -u
cd "$(dirname "$0")/../.."
root="$PWD"
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
w="$(mktemp -d)"
trap 'kill $(jobs -p) 2>/dev/null; sudo rm -rf "$w"' EXIT
export GNUPGHOME="$w/gnupg" NISSE_COMMIT=0123456789abcdef0123456789abcdef01234567
mkdir -m 700 "$GNUPGHOME"
gpg --batch --quiet --passphrase '' --quick-generate-key "nisse test key <test@nisse.invalid>" rsa3072 sign never 2>/dev/null
key="$(gpg --list-keys --with-colons | awk -F: '/^fpr/ {print $10; exit}')"
gpg --batch --armor --export "$key" > "$w/shipped-key"

mkpkg() { # NAME VERSION RELEASE LICENSE [WORDS]
    mkdir -p "$w/b"/{SPECS,SOURCES,RPMS,BUILD,SRPMS}
    cat > "$w/b/SPECS/$1.spec" <<SPEC
Name: $1
Version: $2
Release: $3
Summary: test package
License: $4
BuildArch: noarch
%description
test
%install
mkdir -p %{buildroot}/usr/share/$1
echo "${5:-$2-$3}" > %{buildroot}/usr/share/$1/id
%files
/usr/share/$1/id
SPEC
    rpmbuild -ba --quiet --define "_topdir $w/b" "$w/b/SPECS/$1.spec" >/dev/null 2>&1 || bad "building $1"
}
publish() { python3 tools/release/publish.py "$@" --built "$w/b" --out "$w/out" --store "$w/store" --pages "$w/pages.git" --shipped-key "${shipped:-$w/shipped-key}" --packaging "$w/packaging" >"$w/log" 2>&1; }
prepare() { publish prepare daily "$key" --assets-url http://127.0.0.1:18081; }

mkpkg nisse-one 1 1 GPL-2.0-or-later
mkpkg nisse-one 1 2 GPL-2.0-or-later
mkpkg nisse-one 1 10 GPL-2.0-or-later
mkpkg other '6.2.0^20261105git3f' 1.nisse1 GPL-3.0-or-later
mkpkg free-one 2 1.nisse1 MIT
mkpkg held-one 1 1 LGPL-2.1-or-later
mkdir -p "$w/packaging/held-one"; echo "Not before the test." > "$w/packaging/held-one/HOLD"
shipped=packaging/rpm/nisse-release/RPM-GPG-KEY-nisse-daily prepare && bad "signed with a key no computer has" || { grep -q "not the key of the daily channel" "$w/log" && ok "a key that computers do not have is refused" || bad "refused for another reason: $(cat "$w/log")"; }
prepare && ok "prepare ran: $(cat "$w/log")" || bad "prepare: $(cat "$w/log")"
files="$(ls "$w/out/assets")"
[ "$(grep -c '^nisse-one' <<< "$files")" = 1 ] && grep -qx 'nisse-one-1-10.noarch.rpm' <<< "$files" && ok "only the newest build (10 is after 2)" || bad "builds: $files"
! grep -q '^held-one' <<< "$files" && grep -q "held-one stays here: Not before the test." "$w/log" && ok "a package on hold stays, and it is said" || bad "a package on hold went along: $files $(cat "$w/log")"
grep -qx 'other-6.2.0.20261105git3f-1.nisse1.noarch.rpm' <<< "$files" && ok "a name GitHub would change is changed already" || bad "names: $files"
grep -qx 'other-6.2.0.20261105git3f-1.nisse1.src.rpm' <<< "$files" && ! grep -q 'free-one.*src' <<< "$files" && ! grep -q 'nisse-one.*src' <<< "$files" && ok "source goes along where a license asks for it" || bad "sources: $files"
grep -q "$NISSE_COMMIT" "$w/out/notes.md" && ok "the notes name the commit nisse's own packages come from" || bad "the notes name no commit"

(cd "$w/out/site" && exec python3 -m http.server 18080 --bind 127.0.0.1) >/dev/null 2>&1 &
(cd "$w/out/assets" && exec python3 -m http.server 18081 --bind 127.0.0.1) >"$w/assets.log" 2>&1 &
sleep 1
mkdir -p "$w/m/repos"
cat > "$w/m/repos/nisse.repo" <<'REPO'
[nisse-daily]
name=nisse daily
baseurl=http://127.0.0.1:18080/daily/$basearch
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=http://127.0.0.1:18080/RPM-GPG-KEY-nisse-daily
REPO
sudo dnf --quiet --assumeyes --releasever=44 --installroot="$w/m/root" --setopt=reposdir="$w/m/repos" --setopt=cachedir="$w/m/cache" --setopt=install_weak_deps=0 --disablerepo='*' --enablerepo=nisse-daily install nisse-one other >"$w/dnf.log" 2>&1 \
    && [ "$(cat "$w/m/root/usr/share/nisse-one/id" 2>/dev/null)" = 1-10 ] && [ -f "$w/m/root/usr/share/other/id" ] && ok "a machine with every check on installs from it" || bad "dnf: $(tail -4 "$w/dnf.log")"
grep -q 'GET /other-6.2.0' "$w/assets.log" && ok "the packages came from the other address" || bad "the packages did not come from the release: $(tail -3 "$w/assets.log")"

grep -qx "want=\"$key\"" "$w/out/site/join-daily.sh" && sh -n "$w/out/site/join-daily.sh" && ok "the command that joins the channel knows the key" || bad "join-daily.sh: $(grep want= "$w/out/site/join-daily.sh")"

# published files never change
before="$(cd "$w/out/assets" && sha256sum ./*.rpm)"
prepare && [ "$before" = "$(cd "$w/out/assets" && sha256sum ./*.rpm)" ] && ok "preparing again gives the same files" || bad "a second prepare changed the files: $(cat "$w/log")"
mkpkg nisse-one 1 10 GPL-2.0-or-later "other words"
prepare && bad "other contents under a published name were taken" || { grep -q "raise its Release" "$w/log" && ok "other contents under a published name are refused" || bad "refused for another reason: $(cat "$w/log")"; }
mkpkg nisse-one 1 11 GPL-2.0-or-later
prepare || bad "the raised build was not taken: $(cat "$w/log")"
mkpkg lost 1 1.nisse1 LGPL-2.1-or-later; rm "$w/b/SRPMS"/lost-*
prepare && bad "a GPL program went without its source" || { grep -q "lost" "$w/log" && ok "a program whose source is missing is refused" || bad "refused for another reason: $(cat "$w/log")"; }
rm "$w/b/RPMS/noarch"/lost-*; prepare || bad "prepare: $(cat "$w/log")"

# uploading, against stand-ins
mkdir -p "$w/bin" "$w/release"; git init --quiet --bare "$w/pages.git"
cat > "$w/bin/gh" <<'GH'
#!/usr/bin/env bash
echo "$*" >> "$GH_LOG"
case "$1 $2" in
    "api repos/rnix90/nisse/commits/"*) [ ! -e "$GH_DIR/../unpushed" ] ;;
    "release view") [ -e "$GH_DIR/.made" ] || exit 1; cd "$GH_DIR" && python3 -c 'import json,os; print(json.dumps({"assets":[{"name":f,"size":os.path.getsize(f),"createdAt":"2020-01-01T00:00:00Z" if f.startswith("old") else "2999-01-01T00:00:00Z"} for f in os.listdir(".") if f[0] != "."]}))' ;;
    "release delete-asset") rm "$GH_DIR/$4" ;;
    "release create") touch "$GH_DIR/.made" ;;
    "release edit") ;;
    "release upload") git --git-dir="$GH_PAGES" rev-parse gh-pages >/dev/null 2>&1 && [ ! -e "$GH_DIR/.second" ] && echo "INDEX BEFORE PACKAGES" >> "$GH_LOG"; cp "$4" "$GH_DIR/" ;;
esac
GH
chmod +x "$w/bin/gh"
export PATH="$w/bin:$PATH" GH_LOG="$w/gh.log" GH_DIR="$w/release" GH_PAGES="$w/pages.git"
export GIT_CONFIG_GLOBAL="$w/gitconfig"; git config --global user.name "A Person"; git config --global user.email person@home.invalid
: > "$GH_LOG"
publish upload daily && bad "it went without a yes" || { [ ! -s "$GH_LOG" ] && ok "without --yes nothing is sent" || bad "something was sent without a yes"; }
touch "$w/unpushed"; publish upload daily --yes && bad "packages of an unpublished commit went out" || { grep -q "push it first" "$w/log" && ok "a commit that is not on GitHub is refused" || bad "$(cat "$w/log")"; }; rm "$w/unpushed"
publish upload daily --yes && ok "upload ran: $(cat "$w/log")" || bad "upload: $(cat "$w/log")"
grep -q -- '--latest=false' "$GH_LOG" && ok "it is not the latest release" || bad "it takes the place of the latest release"
grep -q 'INDEX BEFORE' "$GH_LOG" && bad "the index went before the packages" || ok "the packages went before the index"
[ "$(ls "$w/release" | wc -l)" = "$(ls "$w/out/assets" | wc -l)" ] && git --git-dir="$w/pages.git" ls-tree -r --name-only gh-pages | grep -qx 'daily/x86_64/repodata/repomd.xml.asc' && ok "packages and signed index arrived" || bad "not everything arrived"
git --git-dir="$w/pages.git" log --format='%an %ae %cn %ce' gh-pages | grep -qi 'person' && bad "the computer's own git identity went public" || ok "the index is not committed under the computer's own git identity"
touch "$w/release/.second" "$w/release/old-1.rpm" "$w/release/recent-1.rpm"; mkpkg free-one 3 1.nisse1 MIT; prepare
publish missing daily; [ "$(cat "$w/log")" = free-one-3-1.nisse1.noarch.rpm ] && ok "it can say what is not published yet" || bad "missing: $(cat "$w/log")"
find "$w/out/assets" -type f ! -name 'free-one-3-*' -delete   # the computer that uploads fetches only those
: > "$GH_LOG"; publish upload daily --yes || bad "upload: $(cat "$w/log")"
[ ! -e "$w/release/old-1.rpm" ] && [ -e "$w/release/recent-1.rpm" ] && ok "a package no index has named for two weeks goes, a recent one stays" || bad "pruning: $(ls "$w/release")"
[ "$(grep -c '^release upload' "$GH_LOG")" = 1 ] && ok "the next time only the new package is sent" || bad "sent again: $(grep '^release upload' "$GH_LOG")"
[ "$fail" -eq 0 ] && { echo "PASS: publish"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
