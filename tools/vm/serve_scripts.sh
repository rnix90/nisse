#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-313a: hand a VM short scripts without typing them. Serves FOLDER on this computer's loopback (127.0.0.1:PORT, nothing else can
# reach it); inside a QEMU VM with user networking this computer is 10.0.2.2, so in the guest
#
#     curl -fsS http://10.0.2.2:PORT/NAME.sh | sh
#
# runs FOLDER/NAME.sh. Used in the hand test of 2026-12-04, where typing long commands into the VM window was slow.
# Run from Git Bash; Ctrl+C stops it.
#
#   tools/vm/serve_scripts.sh FOLDER [PORT]      (PORT defaults to 8765)
set -euo pipefail
folder="${1:?usage: serve_scripts.sh FOLDER [PORT]}"
port="${2:-8765}"
case "$port" in '' | *[!0-9]*) echo "the port must be a number" >&2; exit 64 ;; esac
[ -d "$folder" ] || { echo "no such folder: $folder" >&2; exit 2; }
echo "serving $folder; in the guest: curl -fsS http://10.0.2.2:$port/NAME.sh | sh"
for f in "$folder"/*.sh; do
    [ -f "$f" ] && echo "  curl -fsS http://10.0.2.2:$port/$(basename "$f") | sh"
done
exec python -m http.server "$port" --bind 127.0.0.1 --directory "$folder"
