#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Runs in the build VM: the work lanes of N-927u.
#   lanes.sh base          the tree of today becomes the fixed starting point, ~/gaps/main
#   lanes.sh make N        make or renew lane N out of ~/gaps/main (throws away what was in it)
#   lanes.sh in N 'CMD'    run CMD inside lane N: it can write only there and has no network
#   lanes.sh join N 'TEXT' T  commit what lane N has to ~/gaps/main, and keep it as ~/gaps/patches/T.diff
set -euo pipefail
G=~/gaps; W=~/wine-dev; mkdir -p $G
inside() {
    local n=$1 L=$G/lane$1; shift
    [ -e /tmp/.X11-unix/X$((80+n)) ] || { setsid nohup Xvfb :$((80+n)) -screen 0 1280x800x24 >/dev/null 2>&1 </dev/null & sleep 1; }
    mkdir -p ~/.cache/ccache
    bwrap --die-with-parent --unshare-net --unshare-pid --ro-bind / / --bind "$L" "$L" --bind ~/.cache/ccache ~/.cache/ccache --dev /dev --proc /proc --tmpfs /tmp --ro-bind /tmp/.X11-unix /tmp/.X11-unix \
        --setenv DISPLAY :$((80+n)) --setenv WINEPREFIX "$L/prefix" --setenv WINE "$L/tree-build/wine" --setenv WINEDEBUG "${WINEDEBUG:--all}" --setenv WINEDLLOVERRIDES "mshtml=;mscoree=d;winemenubuilder.exe=d" \
        --chdir "$L/tree/wine" bash -c "$*"
}
case "$1" in
base)
    cd $W/tree/wine; git add -A; git -c user.name=nisse -c user.email=nisse@localhost commit -qm "nisse: the work of N-927t, starting point of N-927u"; git tag -f gaps-base
    mkdir $G/main; cp -a --reflink=always $W/tree $W/tree-build $W/tests-build $G/main/;;
make)
    L=$G/lane$2; rm -rf "${L:?}"; mkdir "$L"; cp -a --reflink=always $G/main/. "$L/"; cd "$L/tree/wine"; git update-index -q --refresh; git tag -f start >/dev/null;;
in) n=$2; shift 2; inside $n "$@";;
join)
    L=$G/lane$2; cd "$L/tree/wine"; git add -A; mkdir -p $G/patches; p=$G/patches/$4.diff; git diff --cached --binary start > "$p"; [ -s "$p" ] || { echo "nothing to join"; exit 1; }
    cd $G/main/tree/wine; git apply --index --3way "$p"; git -c user.name=nisse -c user.email=nisse@localhost commit -qm "$3"; git log --oneline -1;;
*) sed -n 3,8p "$0"; exit 2;;
esac
