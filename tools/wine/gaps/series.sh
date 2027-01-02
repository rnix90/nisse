#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# series.sh SOURCES WORK: do all patches of nisse-wine-engine fit, without fuzz, on the source the package is built from?
# SOURCES holds wine-VERSION.tar.xz and wine-staging-VERSION.tar.gz; WORK is a new folder for the tree. About half a minute.
# The trees of the lanes cannot answer this: they hold work that is not in the package.
set -euo pipefail
E=$(cd "$(dirname "$0")/../../../packaging/rpm/nisse-wine-engine" && pwd); S=$(cd "$1" && pwd); W=$2
V=$(sed -n 's/^Version: *//p' "$E/nisse-wine-engine.spec")
mkdir "$W"; cd "$W"
tar -xJf "$S/wine-$V.tar.xz" --strip-components=1; tar -xzf "$S/wine-staging-$V.tar.gz" --strip-components=1
# the same steps as %prep of the package
staging/patchinstall.py DESTDIR="$PWD" --all -W dcomp-DCompositionCreateDevice2 > staging.log 2>&1
patch -p1 -F0 -s -i patches/dcomp-DCompositionCreateDevice2/0001-HACK-dxgi-Add-a-dxgi_factory_CreateSwapChainForComposi.patch
n=0
for p in "$E"/patches/[0-9]*.patch; do
    patch -p1 -F0 -s --no-backup-if-mismatch -i "$p" || { echo "FAIL: $(basename "$p") does not fit"; exit 1; }
    n=$((n+1))
done
echo "PASS: $n patches fit"
