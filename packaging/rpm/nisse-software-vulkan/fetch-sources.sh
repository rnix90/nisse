#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch Mesa for nisse's software Vulkan (ledger N-927o) into the folder given as the first argument, checked against sources.sha256 (the sum is the one in Mesa's release notes). Nothing here is
# committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
ver="26.3.3"
mkdir -p "$dest"
cp "$here"/patches/*.patch "$dest/"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "the Mesa sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/mesa-$ver.tar.xz" "https://archive.mesa3d.org/mesa-$ver.tar.xz"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
