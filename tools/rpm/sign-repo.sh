#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-904: gather every built RPM into a repository, sign each package, index it, sign the metadata (repodata/repomd.xml.asc) and put the public key
# (RPM-GPG-KEY-nisse) next to it. Run on the build host, where the key lives (N-903: passphrase-protected, never in the repository, never in a test).
#   tools/rpm/sign-repo.sh KEYID
# GNUPGHOME names the key ring that holds the key. A key with a passphrase: NISSE_SIGN_PASSFILE names a file that holds it (the host's own,
# outside the repository), otherwise gpg-agent asks. NISSE_REPO_SRC (default out/rpmbuild/RPMS) is searched for RPMs and NISSE_REPO_OUT
# (default out/repo-signed) is written. The unsigned development repository (out/repo, tools/rpm/make-repo.sh) is not touched.
set -euo pipefail
key="${1:?usage: sign-repo.sh KEYID}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
src="${NISSE_REPO_SRC:-$root/out/rpmbuild/RPMS}"
out="${NISSE_REPO_OUT:-$root/out/repo-signed}"
command -v rpmsign >/dev/null || { echo "rpmsign is missing (dnf install rpm-sign)" >&2; exit 2; }
gpg --list-secret-keys "$key" >/dev/null 2>&1 || { echo "no secret key $key in ${GNUPGHOME:-~/.gnupg}" >&2; exit 2; }

rm -rf "$out"; mkdir -p "$out"
find "$src" -name '*.rpm' ! -name '*.src.rpm' -exec cp {} "$out"/ \;
ls "$out"/*.rpm >/dev/null 2>&1 || { echo "no RPMs under $src" >&2; exit 1; }

defs=(--define "_gpg_name $key" --define "_gpg_path ${GNUPGHOME:-$HOME/.gnupg}")
gpgopts=(--batch --yes --pinentry-mode loopback)
if [ -n "${NISSE_SIGN_PASSFILE:-}" ]; then
    gpgopts+=(--passphrase-file "$NISSE_SIGN_PASSFILE")
    defs+=(--define "__gpg_sign_cmd %{__gpg} gpg --no-verbose --no-armor --batch --no-secmem-warning --pinentry-mode loopback --passphrase-file $NISSE_SIGN_PASSFILE -u %{_gpg_name} -sbo %{__signature_filename} --digest-algo sha256 %{__plaintext_filename}")
fi
rpmsign "${defs[@]}" --addsign "$out"/*.rpm >/dev/null
createrepo_c --quiet "$out"
gpg "${gpgopts[@]}" --detach-sign --armor -u "$key" -o "$out/repodata/repomd.xml.asc" "$out/repodata/repomd.xml"
gpg --batch --yes --armor --export "$key" > "$out/RPM-GPG-KEY-nisse"
echo "signed $(ls "$out"/*.rpm | wc -l) packages and the metadata with key $key: $out"
