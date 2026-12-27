#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the sources of nisse's own Wine (ledger N-927k) into the folder given as the first argument: the Wine release and the Wine-Staging release of the same version. Each is
# checked against sources.sha256. On 2026-12-27 both files were also the ones Fedora builds its wine 11.23 from (the SHA512 sums in its package's `sources` file). Nothing here is
# committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
ver="11.23"
mkdir -p "$dest"
# nisse's own patches as one file, because a source package holds no folders; made anew every time
tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -C "$here/patches" -cf "$dest/nisse-patches.tar" .
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "the Wine sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/wine-$ver.tar.xz" "https://dl.winehq.org/wine/source/${ver%%.*}.x/wine-$ver.tar.xz"
curl -sfL --retry 3 -o "$dest/wine-staging-$ver.tar.gz" "https://github.com/wine-staging/wine-staging/archive/v$ver.tar.gz"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
