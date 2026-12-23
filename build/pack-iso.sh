#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Resume an ISO build at the packing step: out/kiwi-build/build/image-root is already installed and configured (the 90 minute part), only the EROFS image and the ISO are made again.
# For a build that stopped in "Packing system into dracut live ISO" (found 2026-12-22: mkfs.erofs "Input/output error" with the temporary files in RAM-backed /tmp and the VM short of memory).
# The temporary files go to /var/tmp, which is on disk. Run in the build VM:  bash build/pack-iso.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd -P)"
cd "$root"
[ -d out/kiwi-build/build/image-root/usr ] || { echo "no installed image root in out/kiwi-build: run build/build-iso.sh" >&2; exit 1; }
rm -f out/nisse-live.iso
sudo rm -f out/kiwi-build/*.iso out/kiwi-build/*.packages out/kiwi-build/*.verified 2>/dev/null || true
# In a full build kiwi looks for the custom GRUB template in the description folder; when it only packs, it looks in the root's own image/ folder (left out of the image itself), so
# the nisse overlay is copied there.
sudo mkdir -p out/kiwi-build/build/image-root/image
sudo cp -a out/kiwi-description/nisse out/kiwi-build/build/image-root/image/
# kiwi 11.1.1: `kiwi-ng system create` stops with KeyError 'help' before it does anything (its help check reads an option the new command line parser never sets). The task
# itself works, so it is run with only that check switched off. This description has no images.sh, so running the task again on the finished root changes nothing else.
sudo env TMPDIR=/var/tmp python3 -c "
import sys
from kiwi.tasks.system_create import SystemCreateTask
SystemCreateTask._help = lambda self: False
from kiwi.kiwi import main
sys.argv = ['kiwi-ng', '--profile', 'Nisse-Live', '--type', 'iso', 'system', 'create', '--root', 'out/kiwi-build/build/image-root', '--target-dir', 'out/kiwi-build']
main()
"
iso="$(ls out/kiwi-build/*.iso 2>/dev/null | head -1 || true)"
[ -n "$iso" ] && [ -s "$iso" ] || { echo "kiwi finished but produced no ISO in out/kiwi-build" >&2; exit 1; }
sudo chown "$(id -u):$(id -g)" "$iso"
cp "$iso" out/nisse-live.iso.partial
mv out/nisse-live.iso.partial out/nisse-live.iso
ls -la out/nisse-live.iso
