#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# A macro that does not exist is left in a scriptlet as plain text. The shell reads "%name" as a job reference, prints "fg: no job control" and exits 1, and RPM 6 then fails the
# whole image install ("Rpm transaction failed"). Found 2026-12-22: nisse-extras 0.1-12 had `%tmpfiles_create_post` (no such macro) in %post. Run in the build VM after the RPMs are built.
set -u
cd "$(dirname "$0")/../.."
fail=0
n=0
latest() { ls -v out/rpmbuild/RPMS/*/"$1"-[0-9]*.rpm 2>/dev/null | tail -1; }
for dir in packaging/rpm/*/; do
    name="$(basename "$dir")"
    rpmf="$(latest "$name")"
    [ -n "$rpmf" ] || continue
    n=$((n + 1))
    # the scriptlet text, minus comments; a line that starts with % is an unexpanded macro
    bad="$(rpm -qp --scripts "$rpmf" 2>/dev/null | grep -nE '^[[:space:]]*%[A-Za-z_]' || true)"
    if [ -n "$bad" ]; then echo "FAIL $name: an unexpanded macro in a scriptlet: $bad"; fail=$((fail + 1)); fi
done
[ "$n" -gt 5 ] || { echo "FAIL: only $n packages were checked: build the RPMs first"; exit 1; }
[ "$fail" -eq 0 ] && { echo "PASS: no unexpanded macros in $n packages"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
