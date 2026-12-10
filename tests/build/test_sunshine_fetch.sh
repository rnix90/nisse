#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# packaging/rpm/sunshine/fetch-sources.sh reuses a tarball that is already there (review N-812d): the tarball must therefore be written
# beside it and moved into place only once whole, or a run stopped half way leaves a cut tarball that every later build takes as good.
# A text check: the script itself needs the network and 1.6 GB.
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }
f=packaging/rpm/sunshine/fetch-sources.sh
grep -q 'zstd .*-o "\$out"$' "$f" && fail "the tarball is written straight to its final name"
grep -q 'zstd .*-o "\$out.partial"' "$f" || fail "the tarball is not written to \$out.partial"
grep -q '^mv -f "\$out.partial" "\$out"$' "$f" || fail "the finished tarball is not moved into place"
echo "ok   the Sunshine tarball is moved into place only once it is whole"
echo "PASS: sunshine fetch"
