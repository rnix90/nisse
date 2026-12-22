#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the Steam Linux Runtime 4 ("steamrt4") image that Proton-GE asks for (its toolmanifest names app 4183110) into the folder given as the first
# argument. Valve publishes a SHA256SUMS file beside each versioned image; sources.sha256 is that hash, checked again on the first download (2026-12-22).
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
ver="4.0.20261110.268882"
mkdir -p "$dest"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "Steam Runtime sources are already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/SteamLinuxRuntime_4-$ver.tar.xz" "https://repo.steampowered.com/steamrt4/images/$ver/SteamLinuxRuntime_4.tar.xz"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
