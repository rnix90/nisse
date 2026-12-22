#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the files of the model qwen3-vl:2b-instruct (ledger N-923b) into the folder given as the first argument: the manifest and the five blobs it
# lists, straight from Ollama's registry. Every file is checked against the sha256 in sources.sha256 (the blobs are named by their own digest, and
# the manifest's digest was taken on 2026-12-22), so a changed or damaged download stops the build. The blobs are 1.9 GB in all. Nothing here is
# committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
base="https://registry.ollama.ai/v2/library/qwen3-vl"
mkdir -p "$dest"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "model sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -H "Accept: application/vnd.docker.distribution.manifest.v2+json" -o "$dest/manifest-2b-instruct.json" "$base/manifests/2b-instruct"
while read -r sum name; do
    case "$name" in
        blob-sha256-*) [ -f "$dest/$name" ] && [ "$(sha256sum "$dest/$name" | cut -d' ' -f1)" = "$sum" ] || \
            curl -fL --retry 3 -C - -o "$dest/$name" "$base/blobs/sha256:$sum" ;;
    esac
done < "$here/sources.sha256"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
