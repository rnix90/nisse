#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927k: every patch in nisse's own Wine has a record of where it came from and why it is there (tools/wine/patches.py)
set -euo pipefail
cd "$(dirname "$0")/../.."
python="$(command -v python3 || command -v python)"
"$python" tools/wine/patches.py check
