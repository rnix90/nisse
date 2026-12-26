#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build on the second computer instead of the build VM (docs/build-host.md, "The second computer").
#   runner.sh run [--out GLOB]... -- CMD...   send this checkout (what is tracked or staged) and run CMD there on Fedora; the packages it
#                                             made come back to $NISSE_RUNNER_DIR/nisse/out/new, and what --out names besides them
#   runner.sh hand-over                       give those packages to the build VM, which signs and publishes. One that is published
#                                             already stays as it is there: a rebuilt copy differs, and publish.py refuses it
set -euo pipefail
cd "$(dirname "$0")/../.."
runner="${NISSE_RUNNER:-htpc-build}"
vm="${NISSE_VM:-tools/build/vm.sh}"
here="${NISSE_RUNNER_DIR:-/d/nisse-build-vm/runner}/nisse"   # the second computer names its workspace after the folder

case "${1:-}" in
    run)
        shift
        outs=()
        while [ "${1:-}" = --out ]; do outs+=(--out "${2:?--out needs a name}"); shift 2; done
        [ "${1:-}" = -- ] && [ $# -gt 1 ] || { echo "usage: runner.sh run [--out GLOB]... -- CMD..." >&2; exit 64; }
        shift
        rm -rf "$here"
        mkdir -p "$here"
        tree="$(git stash create)"   # a commit of the changes that are not committed; it touches neither the files nor the stash list
        git archive "${tree:-HEAD}" | tar -C "$here" -xf -
        exec "$runner" "$here" --env fedora44 --out 'out/new/**' "${outs[@]}" -- bash tools/build/collect-built.sh "$@"
        ;;
    hand-over)
        [ -d "$here/out/new/rpmbuild" ] || { echo "runner.sh: there are no packages from the second computer in $here/out/new" >&2; exit 1; }
        published="$("$vm" ssh 'cd ~/nisse/out && for d in published publish/daily/assets publish/stable/assets; do [ ! -d "$d" ] || ls "$d"; done' < /dev/null | tr -d '\r')"
        send=() kept=0
        while IFS= read -r f; do
            # the names on GitHub, as publish.py's safe_name writes them
            if grep -qxF -- "$(basename "$f" | sed 's/[^A-Za-z0-9._-]/./g')" <<< "$published"; then kept=$((kept + 1)); else send+=("$f"); fi
        done < <(cd "$here/out/new" && find rpmbuild -name '*.rpm' | sort)
        if [ ${#send[@]} -gt 0 ]; then
            tar -C "$here/out/new" --transform 's|^rpmbuild/mock/[^/]*/|rpmbuild/SRPMS/|' -cf - "${send[@]}" | "$vm" ssh 'mkdir -p ~/nisse/out && tar -C ~/nisse/out -xf -'
            printf '%s\n' "${send[@]##*/}"
        fi
        echo "handed over: ${#send[@]}, published already and left as they are: $kept"
        ;;
    *)
        sed -n '3,8p' "$0"
        exit 64
        ;;
esac
