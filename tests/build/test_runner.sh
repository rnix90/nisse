#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/build/runner.sh: a build on the second computer brings back what that build made and nothing older, and a package that is published
# is never replaced in the build VM. The runner and the VM are stand-ins here.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

# a small repository with the two scripts under test
mkdir -p "$tmp/repo/tools/build" "$tmp/bin" "$tmp/work" "$tmp/vm/nisse/out/published" "$tmp/vm/nisse/out/publish/daily/assets" "$tmp/vm/nisse/out/rpmbuild/RPMS/noarch" "$tmp/vm/nisse/out/rpmbuild/SRPMS"
cp "$root/tools/build/runner.sh" "$root/tools/build/collect-built.sh" "$tmp/repo/tools/build/"
cat > "$tmp/repo/build.sh" <<'S'
set -e
[ "$(cat edited)" = new ] || { echo "the change that is not committed did not come along"; exit 3; }
mkdir -p out/rpmbuild/RPMS/noarch out/rpmbuild/SRPMS out/rpmbuild/mock/kb
for f in RPMS/noarch/changed-1-2.noarch.rpm RPMS/noarch/again-1-1.noarch.rpm RPMS/noarch/odd-1^git-1.noarch.rpm RPMS/noarch/changed-debuginfo-1-2.noarch.rpm SRPMS/changed-1-2.src.rpm SRPMS/again-1-1.src.rpm mock/kb/kb-1-1.src.rpm mock/kb/kb-1-1.noarch.rpm; do echo built-there > "out/rpmbuild/$f"; done
S
echo old > "$tmp/repo/edited"
git -C "$tmp/repo" init -q; git -C "$tmp/repo" config core.autocrlf false; git -C "$tmp/repo" add -A
git -C "$tmp/repo" -c user.name=t -c user.email=t@example.invalid commit -qm one
echo new > "$tmp/repo/edited"; git -C "$tmp/repo" add -A

# the second computer: keeps out/ between jobs, runs the command, gives back what --out names
cat > "$tmp/bin/runner" <<S
#!/usr/bin/env bash
set -e
dir="\$1"; shift; outs=()
while [ "\$1" != -- ]; do case "\$1" in --env) echo "\$2" > "$tmp/env"; shift 2 ;; --out) outs+=("\$2"); shift 2 ;; esac; done; shift
basename "\$dir" > "$tmp/name"
cp -r "\$dir/." "$tmp/work/"; cd "$tmp/work"; rc=0; "\$@" || rc=\$?
for o in "\${outs[@]}"; do o="\${o%/\*\*}"; [ -e "\$o" ] && { mkdir -p "\$dir/\$(dirname "\$o")"; cp -r "\$o" "\$dir/\$(dirname "\$o")/"; }; done
exit \$rc
S
cat > "$tmp/bin/vm" <<S
#!/usr/bin/env bash
[ "\$1" = ssh ] || exit 64
cd "$tmp/vm" && HOME="$tmp/vm" bash -c "\$2"
S
chmod +x "$tmp/bin/"*
export NISSE_RUNNER="$tmp/bin/runner" NISSE_VM="$tmp/bin/vm" NISSE_RUNNER_DIR="$tmp/export" GIT_CONFIG_GLOBAL=/dev/null
run() { bash "$tmp/repo/tools/build/runner.sh" "$@"; }

# left by an earlier job on the second computer
mkdir -p "$tmp/work/out/rpmbuild/RPMS/noarch" "$tmp/work/out/new/rpmbuild/RPMS/noarch"
echo x > "$tmp/work/out/rpmbuild/RPMS/noarch/earlier-1-1.noarch.rpm"; touch -d '1 hour ago' "$tmp/work/out/rpmbuild/RPMS/noarch/earlier-1-1.noarch.rpm"
echo x > "$tmp/work/out/new/rpmbuild/RPMS/noarch/earlier-1-1.noarch.rpm"

run run -- bash build.sh || fail "the build did not run"
[ "$(cat "$tmp/env")" = fedora44 ] || fail "not built on Fedora"
[ "$(cat "$tmp/name")" = nisse ] || fail "the workspace is named after the folder, and has to be nisse"
new="$tmp/export/nisse/out/new/rpmbuild"
[ -f "$new/RPMS/noarch/changed-1-2.noarch.rpm" ] || fail "a new package did not come back"
[ -f "$new/mock/kb/kb-1-1.src.rpm" ] || fail "the source package of a mock build did not come back"
[ ! -e "$new/mock/kb/kb-1-1.noarch.rpm" ] || fail "mock's own copy of a package came back"
[ ! -e "$new/RPMS/noarch/earlier-1-1.noarch.rpm" ] || fail "a package of an earlier job came back"
[ ! -e "$new/RPMS/noarch/changed-debuginfo-1-2.noarch.rpm" ] || fail "debug packages came back"
[ -z "$(git -C "$tmp/repo" stash list)" ] || fail "a stash was left behind"
[ "$(cat "$tmp/repo/edited")" = new ] || fail "the working copy was changed"

# in the VM: "again" and "odd" are published (signed copies, and a source package), "changed" was built there and never published
vm="$tmp/vm/nisse/out"
for f in changed-1-2 again-1-1; do echo built-here > "$vm/rpmbuild/RPMS/noarch/$f.noarch.rpm"; done
echo built-here > "$vm/rpmbuild/SRPMS/again-1-1.src.rpm"
touch "$vm/published/again-1-1.noarch.rpm" "$vm/published/odd-1.git-1.noarch.rpm" "$vm/publish/daily/assets/again-1-1.src.rpm"
run hand-over > "$tmp/said" || fail "hand-over"
[ "$(cat "$vm/rpmbuild/RPMS/noarch/changed-1-2.noarch.rpm")" = built-there ] || fail "the newer build of a package that is not published did not reach the VM"
[ "$(cat "$vm/rpmbuild/RPMS/noarch/again-1-1.noarch.rpm")" = built-here ] || fail "a published package was replaced"
[ "$(cat "$vm/rpmbuild/SRPMS/again-1-1.src.rpm")" = built-here ] || fail "a published source package was replaced"
[ ! -e "$vm/rpmbuild/RPMS/noarch/odd-1^git-1.noarch.rpm" ] || fail "a published package with a renamed file was handed over"
[ -f "$vm/rpmbuild/SRPMS/kb-1-1.src.rpm" ] && [ ! -e "$vm/rpmbuild/mock" ] || fail "the mock source package has to land in SRPMS: mock's own folder is root's there"
grep -q 'handed over: 3' "$tmp/said" || fail "it does not say how many: $(cat "$tmp/said")"

# a failed build says so, and leaves nothing that could be handed over
echo 'exit 7' > "$tmp/repo/build.sh"; rc=0; run run -- bash build.sh > /dev/null 2>&1 || rc=$?
[ "$rc" = 7 ] || fail "the exit code of a failed build is lost ($rc)"
rc=0; run hand-over > /dev/null 2>&1 || rc=$?
[ "$rc" != 0 ] || fail "hand-over after a failed build"
echo "PASS: the second computer's build reaches the VM without touching what is published"
