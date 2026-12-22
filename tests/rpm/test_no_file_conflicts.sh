#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Found by hand on 2026-12-22 (N-923c): the baked-in local model shipped /usr/lib/systemd/system/nisse-ollama.service, the same file as nisse-extras's optional
# GPU Local Model, so the two could not be installed together. This checks every built RPM of nisse's own: no file path is shipped by two different
# packages, and no two socket units listen on the same address. Run in the build VM after building the packages:
#   tests/rpm/test_no_file_conflicts.sh [RPM_DIR]    (default out/rpmbuild/RPMS)
set -u
cd "$(dirname "$0")/../.."
dir="${1:-out/rpmbuild/RPMS}"
fail=0
list="$(mktemp)"; newest="$(mktemp)"; trap 'rm -f "$list" "$newest"' EXIT
# the newest build of each package: a folder of builds keeps the old ones
for r in $(find "$dir" -name '*.rpm' ! -name '*.src.rpm' ! -name '*debuginfo*' ! -name '*debugsource*' | sort -V); do
    echo "$(rpm -qp --qf '%{NAME}' "$r" 2>/dev/null) $r"
done | awk '{latest[$1]=$2} END {for (n in latest) print latest[n]}' | sort > "$newest"
while read -r r; do
    name="$(rpm -qp --qf '%{NAME}' "$r" 2>/dev/null)"
    # a regular file or a link only: directories are shared on purpose (rpm lists them without a trailing slash)
    rpm -qp --qf '[%{FILEMODES} %{FILENAMES}\n]' "$r" 2>/dev/null | while read -r mode f; do
        [ -n "$f" ] || continue
        [ $((mode & 61440)) -ne 16384 ] && printf '%s\t%s\n' "$f" "$name"
    done
done < "$newest" | sort -u > "$list"
dups="$(awk -F'\t' '{print $1}' "$list" | sort | uniq -d)"
n="$(wc -l < "$list")"
if [ -n "$dups" ]; then
    while IFS= read -r f; do echo "FAIL $f is shipped by: $(awk -F'\t' -v p="$f" '$1 == p {print $2}' "$list" | tr '\n' ' ')"; fail=$((fail + 1)); done <<< "$dups"
else
    echo "ok   no file path is shipped by two packages ($n files in $(awk -F'\t' '{print $2}' "$list" | sort -u | wc -l) packages)"
fi
# two sockets on one address would make one of them fail to start at boot
socks="$(while read -r r; do
    rpm2cpio "$r" 2>/dev/null | cpio -i --to-stdout '*.socket' 2>/dev/null | grep -E '^ListenStream=' ; done < "$newest" | sort)"
dupsock="$(printf '%s\n' "$socks" | sort | uniq -d)"
if [ -n "$dupsock" ]; then echo "FAIL two sockets listen on the same address: $dupsock"; fail=$((fail + 1)); else echo "ok   no two socket units share an address"; fi
[ "$fail" -eq 0 ] && { echo "PASS: no file conflicts"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
