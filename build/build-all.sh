#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build every nisse RPM, index them into out/repo, then build out/nisse-live.iso. Run in the Fedora build VM:
#   setsid nohup bash build/build-all.sh > out/build-all.log 2>&1 < /dev/null &      (about 25-35 minutes)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
mkdir -p out
rm -f out/nisse-live.iso   # a failed RPM build must not leave an old ISO that looks current

for pkg in nisse-release nisse-branding nisse-fonts-nunito nisse-theme nisse-wallpaper nisse-cursors nisse-icons nisse-sounds nisse-lookandfeel nisse-defaults nisse-hw nisse-installer nisse-snapshots nisse-boot nisse-update nisse-sudo nisse-choices nisse-streaming nisse-extras nisse-ssh nisse-screen nisse-devtools nisse-setup nisse-avatars nisse-firstboot nisse-daemon nisse-panel nisse-welcome nisse-plymouth nisse-grub-theme nisse-experience nisse-drives nisse-pathview nisse-programs nisse-installed-programs nisse-swap nisse-shell nisse-winrun nisse-local-model nisse-wine; do
    echo "== building $pkg"
    tools/rpm/build-rpm.sh "$pkg" > "out/build-$pkg.log" 2>&1 < /dev/null || {
        echo "build of $pkg failed; see out/build-$pkg.log" >&2
        exit 1
    }
done
# nisse's patched rebuild of Fedora's plasma-keyboard (N-621). It is built every time: Fedora has one of its own, so a
# missing or old build would not fail the image, it would silently take theirs.
echo "== building plasma-keyboard"
tools/rpm/mock-build.sh plasma-keyboard > out/build-plasma-keyboard.log 2>&1 < /dev/null || {
    echo "build of plasma-keyboard failed; see out/build-plasma-keyboard.log" >&2
    exit 1
}
echo "== checking no scriptlet carries an unexpanded macro (it would fail the image install)"
bash tests/rpm/test_no_unexpanded_macros.sh
echo "== indexing the local repo"
tools/rpm/make-repo.sh
echo "== checking every package installs from the image repositories (release only, plus out/repo)"
bash tools/rpm/check-installable.sh
echo "== building the ISO"
bash build/build-iso.sh
echo "== done"
