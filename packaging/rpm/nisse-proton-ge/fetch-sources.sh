#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the Proton-GE release archive (ledger N-927a) into the folder given as the first argument. The sha256 in sources.sha256 is the one GitHub publishes for
# the release asset AND the one computed on the first download (2026-12-22): they agree. A changed or damaged download stops the build.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
tag="GE-Proton11-19"
mkdir -p "$dest"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "Proton-GE sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/$tag-x86_64.tar.gz" "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$tag/$tag-x86_64.tar.gz"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
