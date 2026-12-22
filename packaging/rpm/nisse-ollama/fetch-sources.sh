#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the Ollama source tarball (ledger N-923a) into the folder given as the first argument. It is the project's own tag archive on GitHub, checked
# against the sha256 in sources.sha256 (taken when the tag was first fetched on 2026-12-22, not compared with a second source), so a changed or damaged
# download stops the build. Nothing here is committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
tag="v0.40.25"
mkdir -p "$dest"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "ollama sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/ollama-${tag#v}.tar.gz" "https://github.com/ollama/ollama/archive/refs/tags/$tag.tar.gz"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
