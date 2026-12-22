#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-910: mirror the linux-surface packages for this Fedora release into a local repo (the nisse repo's Surface part).
#
#   tools/rpm/mirror-surface.sh list           what the newest versions are (no download)
#   tools/rpm/mirror-surface.sh fetch          download the newest of each package, verify each against the pinned key, write repodata
#   tools/rpm/mirror-surface.sh verify DIR     check every RPM in DIR against the pinned key (non-zero if any fails)
#
# The linux-surface signing key is kept in the repo (tools/rpm/surface.asc) and pinned by fingerprint: a different key is refused before anything is
# downloaded. Packages are copied as the project built them; nisse's own repo signature (tools/rpm/sign-repo.sh) is put on top at publish time.
#
# Environment: NISSE_SURFACE_RELEASE (default: VERSION_ID of /etc/os-release), NISSE_SURFACE_REPO (default: the project's address for that release),
# NISSE_SURFACE_PKGS (space-separated names), NISSE_SURFACE_OUT (default: out/surface-mirror), NISSE_SURFACE_KEY (default: tools/rpm/surface.asc).
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"

PINNED_FPR="87DEFA4AB94A99A4C8C3112556C464BAAC421453"
key="${NISSE_SURFACE_KEY:-$here/surface.asc}"
release="${NISSE_SURFACE_RELEASE:-$(. /etc/os-release && echo "$VERSION_ID")}"
repo="${NISSE_SURFACE_REPO:-https://pkg.surfacelinux.com/fedora/f$release/}"
out="${NISSE_SURFACE_OUT:-$root/out/surface-mirror}"
pkgs="${NISSE_SURFACE_PKGS:-kernel-surface kernel-surface-core kernel-surface-modules kernel-surface-modules-core kernel-surface-modules-extra kernel-surface-modules-internal kernel-surface-default-watchdog iptsd libwacom-surface libwacom-surface-data libwacom-surface-utils surface-control surface-dtx-daemon surface-secureboot}"

die() { echo "mirror-surface: $*" >&2; exit 1; }
tmps=()
trap 'for d in "${tmps[@]+"${tmps[@]}"}"; do rm -rf "$d"; done' EXIT
mktmp() { local d; d="$(mktemp -d)"; tmps+=("$d"); echo "$d"; }

check_key() {
    local got
    got="$(gpg --show-keys --with-colons "$key" 2>/dev/null | awk -F: '/^fpr/ {print $10; exit}')"
    [ -n "$got" ] || die "no key in $key"
    [ "$got" = "$PINNED_FPR" ] || die "the key in $key has the fingerprint $got, not the pinned $PINNED_FPR"
}

dnf_repo() { dnf --quiet --repofrompath="surface,$repo" --repo=surface --setopt=surface.gpgcheck=0 "$@"; }

cmd_list() {
    # shellcheck disable=SC2086
    dnf_repo repoquery --latest-limit 1 --qf '%{name} %{version}-%{release} %{downloadsize}' $pkgs | sort
}

cmd_verify() {
    local dir="${1:-}" db n=0 badcount=0 f
    [ -d "$dir" ] || die "verify needs a folder"
    check_key
    db="$(mktmp)"
    rpm --dbpath "$db" --import "$key"
    while IFS= read -r f; do
        n=$((n + 1))
        if ! rpm --dbpath "$db" -K "$f" > "$db/result" 2>&1 || grep -qE "NOT OK|NOKEY|BAD|MISSING" "$db/result"; then
            echo "BAD  $(basename "$f"): $(head -1 "$db/result")"
            badcount=$((badcount + 1))
        fi
    done < <(find "$dir" -name '*.rpm' | sort)
    [ "$n" -gt 0 ] || die "no RPMs in $dir"
    [ "$badcount" -eq 0 ] || die "$badcount of $n packages failed the signature check"
    echo "verified $n packages against the linux-surface key"
}

cmd_fetch() {
    check_key
    local tmp
    tmp="$(mktmp)"
    # shellcheck disable=SC2086
    dnf_repo download --destdir "$tmp" $pkgs
    cmd_verify "$tmp"
    mkdir -p "$out"
    cp -f "$tmp"/*.rpm "$out"/
    createrepo_c --quiet "$out"
    echo "mirrored $(find "$out" -name '*.rpm' | wc -l) packages into $out"
}

case "${1:-}" in
    list) cmd_list ;;
    fetch) cmd_fetch ;;
    verify) shift; cmd_verify "$@" ;;
    *) die "usage: mirror-surface.sh list | fetch | verify DIR" ;;
esac
