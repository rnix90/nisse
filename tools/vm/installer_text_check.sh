#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The installer wording patch (ledger N-516) against the REAL anaconda-webui package, run in the Fedora build VM from the repo copy.
# Downloads the package (network needed), unpacks it, patches a copy and scans the result. When a new anaconda-webui changes its wording the
# patch finds nothing and this fails, so it is also the check to run before a release.
set -u
cd "$(dirname "$0")/../.."
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
(cd "$work" && dnf download -q anaconda-webui && rpm2cpio anaconda-webui-*.rpm | cpio -idm --quiet 2>/dev/null) || { echo "FAIL could not fetch anaconda-webui"; exit 1; }
command -v node >/dev/null 2>&1 || sudo dnf -y -q install nodejs >/dev/null 2>&1 || true
REAL_BUNDLE_DIR="$work/usr/share/cockpit/anaconda-webui" bash tests/rpm/test_installer_text.sh
