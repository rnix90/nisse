#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch the source of Wine Mono for nisse's own build of it (ledger N-927p), and that of Microsoft's OLE DB library for .NET and the texts of its WCF (both MIT), into the folder given as the first argument, checked against sources.sha256. The archive is the one WineHQ releases, with
# the compiler it is built with (llvm-mingw). Nothing here is committed: out/sources is a build folder.
set -euo pipefail
dest="${1:?usage: fetch-sources.sh DEST_DIR}"
here="$(cd "$(dirname "$0")" && pwd)"
ver="11.3.0"
mkdir -p "$dest"
cp "$here"/patches/*.patch "$dest/"
if (cd "$dest" && sha256sum --quiet -c "$here/sources.sha256" >/dev/null 2>&1); then
    echo "the source of Wine Mono is already in $dest"
    exit 0
fi
curl -sfL --retry 3 -o "$dest/wine-mono-$ver-src.tar.xz" "https://dl.winehq.org/wine/wine-mono/$ver/wine-mono-$ver-src.tar.xz"
# only its OLE DB library is used
curl -sfL --retry 3 -o "$dest/corefx-3.1.32.tar.gz" "https://github.com/dotnet/corefx/archive/refs/tags/v3.1.32.tar.gz"
# the texts of WCF (MIT)
curl -sfL --retry 3 -o "$dest/Strings.resx" "https://raw.githubusercontent.com/dotnet/wcf/509219a98df6abccc5a67065f10ca003eb231e45/src/System.ServiceModel.Primitives/src/Resources/Strings.resx"
(cd "$dest" && sha256sum -c "$here/sources.sha256")
