#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-927m: tools/wine/same.py says whether a probe answered on nisse's Wine as it did on Windows, and never passes on nothing
set -euo pipefail
cd "$(dirname "$0")/../.."
python="$(command -v python3 || command -v python)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
fail=0
expect() {   # expect EXIT WORDS WHAT : the folder's probe.windows against out.txt
    set +e; said="$("$python" tools/wine/same.py probe "$work/out.txt" "$work" 2>&1)"; got=$?; set -e
    if [ "$got" = "$1" ] && grep -q -- "$2" <<< "$said"; then echo "ok   $3"; else echo "FAIL $3: exit $got, $said"; fail=1; fi
}
printf 'one 0\ntwo 1\n' > "$work/probe.windows"
printf 'one 0\r\ntwo 1\r\n' > "$work/out.txt"; expect 0 "same as Windows (2 lines)" "the same answers, whatever the line ends"
printf 'wine: said something\none 0\ntwo 1\n' > "$work/out.txt"; expect 0 "same as Windows" "what Wine says in between does not count"
printf 'one 0\ntwo 2\n' > "$work/out.txt"; expect 1 "two 1" "another answer is shown"
printf 'two 1\none 0\n' > "$work/out.txt"; expect 1 "differs" "another order is a difference"
: > "$work/out.txt"; expect 1 "differs" "a probe that said nothing"
: > "$work/probe.windows"; expect 1 "nothing to compare with" "a record that is empty"
printf '|?##?|\n|    |\n' > "$work/probe.windows"
printf '|####|\n|    |\n' > "$work/out.txt"; expect 0 "same as Windows" "an edge of a picture may be in or out"
printf '|## #|\n|    |\n' > "$work/out.txt"; expect 1 "differs" "a hole in a picture is a difference"
printf 'one 0\ntwo 1\n' > "$work/probe.windows"
printf '# two is counted another way\nprobe\ttwo 7\nother\tone 5\n' > "$work/known-differences.txt"
printf 'one 0\ntwo 7\n' > "$work/out.txt"; expect 0 "1 known difference" "an answer that is known to differ"
printf 'one 0\ntwo 8\n' > "$work/out.txt"; expect 1 "two 8" "a new difference in the same place"
printf 'one 5\ntwo 1\n' > "$work/out.txt"; expect 1 "one 5" "what is known of another probe does not count"
printf 'one 0\ntwo 1\n' > "$work/out.txt"; expect 1 "no longer differs" "a known difference that is gone has to leave the list"
for f in packaging/rpm/nisse-wine-engine/probes/*.windows; do
    [ -s "$f" ] && { [ -f "${f%.windows}.c" ] || [ -f "${f%.windows}.cpp" ]; } || { echo "FAIL $f is empty or has no program"; fail=1; }
done
[ "$fail" = 0 ] && echo "PASS: tools/wine/same.py" || exit 1
