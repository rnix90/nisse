#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Runs a build command and copies the packages it made to out/new, for tools/build/runner.sh: out/rpmbuild on the second computer also holds
# packages of earlier jobs and the big ones that are not rebuilt.
#   tools/build/collect-built.sh CMD...
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p out
rm -rf out/new
touch out/.build-started
"$@"
mkdir -p out/new out/rpmbuild
# mock keeps its own copies of the packages beside the source package, which is only there
find out/rpmbuild -name '*.rpm' -newer out/.build-started ! -name '*-debuginfo-*' ! -name '*-debugsource-*' \
    \( ! -path '*/mock/*' -o -name '*.src.rpm' \) -print0 |
    (cd out && sed -z 's|^out/||' | xargs -0 -r cp --parents -t new)
echo "collect-built: $(find out/new -name '*.rpm' | wc -l) packages were built"
