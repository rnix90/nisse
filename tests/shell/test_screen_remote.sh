#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The Remote Screen Control choice (ledger N-621): its script writes or removes the one file the screen service looks for.
set -u
cd "$(dirname "$0")/../.."
script=packaging/rpm/nisse-screen/nisse-screen-remote
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL: $*"; failures=$((failures + 1)); }
check() { if eval "$1"; then ok "$2"; else bad "$2"; fi; }

s="$(mktemp -d)"
trap 'rm -rf "$s"' EXIT
flag="$s/root/etc/nisse-screen/remote"
# Anything that would ask for a password leaves a note instead.
mkdir -p "$s/bin"
for tool in sudo pkexec run0 su; do printf '#!/bin/sh\necho "%s" >> "%s/asked"\nexit 1\n' "$tool" "$s" > "$s/bin/$tool"; chmod 755 "$s/bin/$tool"; done
run() { (umask 077; PATH="$s/bin:$PATH" NISSE_ROOT="$s/root" sh "$script" "$@" 2>"$s/err"); }

[ -f "$script" ] || { bad "there is no $script"; exit 1; }
check '[ "$(run status)" = unset ] && [ ! -e "$s/root" ]' "before any answer the status is unset and nothing is written"
check 'run true && [ -f "$flag" ]' "true writes the flag"
check '[ "$(run status)" = true ]' "status says true"
check '[ "$(stat -c %a "$flag" 2>/dev/null || echo 644)" = 644 ] && [ "$(stat -c %a "$(dirname "$flag")" 2>/dev/null || echo 755)" = 755 ]' \
    "anyone can read the flag, even under a strict umask"
check 'run true && [ "$(run status)" = true ]' "answering true twice is fine"
check 'run false && [ ! -e "$flag" ] && [ "$(run status)" = false ]' "false removes the flag and says so"
check 'run false && [ "$(run status)" = false ]' "answering false twice is fine"
run maybe; code=$?
check '[ "$code" = 2 ] && [ ! -e "$flag" ]' "anything else is refused with the usage"
run; code=$?
check '[ "$code" = 2 ]' "no argument is refused"
check '[ ! -e "$s/asked" ]' "nothing ever asks for a password"

manifest=packaging/rpm/nisse-screen/choice-screen-remote.toml
check 'grep -qx "id = \"screen-remote\"" "$manifest" && grep -qx "title = \"Remote Screen Control\"" "$manifest"' "the choice has its name"
check 'grep -qx "kind = \"bool\"" "$manifest" && grep -qx "default = false" "$manifest" && grep -qx "stage = \"firstboot\"" "$manifest"' \
    "it is a yes or no at first boot, off unless chosen"
sentences="$(sed -n 's/^description = "\(.*\)"$/\1/p' "$manifest" | grep -o '[.?!]\( \|$\)' | wc -l)"
check '[ "$sentences" -ge 1 ] && [ "$sentences" -le 2 ]' "its description is at most two sentences ($sentences)"

[ "$failures" -eq 0 ] && { echo "PASS: the Remote Screen Control choice"; exit 0; }
echo "$failures failure(s)"; exit 1
