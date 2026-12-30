#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch DXVK and what it builds with for nisse's own DXVK (ledger N-927q) into the folder given as the first argument, checked against sources.sha256. GitHub's archives leave out submodules, so each
# is an archive of its own, at the commit DXVK's release names. Nothing here is committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$dest"
cp "$here"/patches/*.patch "$dest/"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "the DXVK sources are already in $dest"
    exit 0
fi
while read -r name repo commit; do
    curl -sfL --retry 3 -o "$dest/$name-$commit.tar.gz" "https://github.com/$repo/archive/$commit.tar.gz"
done < "$here/sources.txt"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
