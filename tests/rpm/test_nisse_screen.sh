#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Checks the built nisse-screen RPM (screen control, ledger N-621). Run in the Fedora build VM after:
#   tools/rpm/build-rpm.sh nisse-screen
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }

rpmf="$(ls -v out/rpmbuild/RPMS/x86_64/nisse-screen-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpmf" ] || fail "nisse-screen RPM not found (run tools/rpm/build-rpm.sh nisse-screen)"
member() { local t; t="$(mktemp)"; rpm2cpio "$rpmf" | cpio -i --to-stdout --quiet "./$1" > "$t"; cat "$t"; rm -f "$t"; }   # through a file: "member | grep -q" would cut cpio off (SIGPIPE)

files="$(rpm -qlp "$rpmf")"
for f in /usr/lib/systemd/system/nisse-screen.socket /usr/lib/systemd/system/nisse-screen.service \
         /usr/lib/systemd/system-preset/84-nisse-screen.preset; do
    grep -qxF "$f" <<< "$files" || fail "RPM lacks $f"
done
grep -qxE '/usr/(s)?bin/nisse-screen' <<< "$files" || fail "RPM lacks the nisse-screen command"
echo "ok   the command, the units and the preset are in the package"

# Remote Screen Control: the choice, its script, and nothing switched on by installing.
grep -qxF /usr/share/nisse/choices.d/61-screen-remote.toml <<< "$files" || fail "RPM lacks the Remote Screen Control choice"
grep -qxF /usr/libexec/nisse/nisse-screen-remote <<< "$files" || fail "RPM lacks nisse-screen-remote"
grep -qxF /etc/nisse-screen/remote <<< "$files" && fail "the package ships the flag: remote use would be on from the start"
choice_dir="$(mktemp -d)"
rpm2cpio "$rpmf" | (cd "$choice_dir" && cpio -idm --quiet 2>/dev/null)
[ -x "$choice_dir/usr/libexec/nisse/nisse-screen-remote" ] || fail "nisse-screen-remote is not executable"
# rpm rewrites the first line (the interpreter's path).
cmp -s <(tail -n +2 "$choice_dir/usr/libexec/nisse/nisse-screen-remote") <(tail -n +2 packaging/rpm/nisse-screen/nisse-screen-remote) || fail "the script differs from its source"
engine="$(ls services/target/debug/nisse-choices services/target/release/nisse-choices 2>/dev/null | head -1 || true)"
if [ -n "$engine" ]; then
    "$engine" validate "$choice_dir/usr/share/nisse/choices.d" >/dev/null || fail "nisse-choices validate rejects the shipped manifest"
fi
rm -rf "$choice_dir"
echo "ok   Remote Screen Control is offered and off"

# The AI's tools: the program Claude Code starts, run as shipped.
grep -qxF /usr/bin/nisse-screen-mcp <<< "$files" || fail "RPM lacks /usr/bin/nisse-screen-mcp"
tools_dir="$(mktemp -d)"
member usr/bin/nisse-screen-mcp > "$tools_dir/mcp" && chmod +x "$tools_dir/mcp"
said="$(printf '%s
' '{"jsonrpc":"2.0","id":1,"method":"tools/list"}' | timeout 10 "$tools_dir/mcp" || true)"
rm -rf "$tools_dir"
python3 -c 'import json,sys; assert [t["name"] for t in json.loads(sys.argv[1])["result"]["tools"]] == ["observe","look","act"]' "$said"     || fail "the shipped nisse-screen-mcp does not offer observe, look and act: $said"
echo "ok   the AI's tools answer"

socket="$(member usr/lib/systemd/system/nisse-screen.socket)"
for want in 'ListenStream=/run/nisse-screen/sock' 'SocketMode=0666' 'WantedBy=sockets.target'; do
    grep -qx "$want" <<< "$socket" || fail "nisse-screen.socket lacks: $want"
done
# Nothing but the local socket: no port, no datagram, no network address (design section 8).
grep -E '^Listen' <<< "$socket" | grep -vqx 'ListenStream=/run/nisse-screen/sock' && fail "nisse-screen.socket listens on something besides its local socket"
echo "ok   one local socket and nothing else"

service="$(member usr/lib/systemd/system/nisse-screen.service)"
for want in 'ExecStart=/usr/bin/nisse-screen serve' 'LimitCORE=0' 'ProtectKernelModules=yes' 'ProtectControlGroups=yes' 'RestrictAddressFamilies=AF_UNIX AF_NETLINK'; do
    grep -qx "$want" <<< "$service" || fail "nisse-screen.service lacks: $want"
done
# A runtime directory would be removed with the service, and the socket in it too.
grep -q '^RuntimeDirectory=' <<< "$service" && fail "nisse-screen.service must not own /run/nisse-screen"
grep -qx 'enable nisse-screen.socket' <<< "$(member usr/lib/systemd/system-preset/84-nisse-screen.preset)" || fail "preset must enable the socket"
echo "ok   the service and the preset"

if command -v systemd-analyze >/dev/null 2>&1; then
    scratch="$(mktemp -d)"
    trap 'rm -rf "$scratch"' EXIT
    rpm2cpio "$rpmf" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
    units="$scratch/usr/lib/systemd/system"
    # The command is not installed in the build VM, so "is not executable" is expected.
    out="$(systemd-analyze verify "$units/nisse-screen.socket" "$units/nisse-screen.service" 2>&1 | grep -v -E 'is not executable|Failed to prepare filename|^$' || true)"
    [ -z "$out" ] || fail "systemd-analyze verify: $out"
    echo "ok   systemd-analyze verify"
fi

req="$(rpm -qp --requires "$rpmf")"
for dep in spectacle libdrm xkeyboard-config curl libxkbcommon-utils; do
    grep -qxE "$dep( .*)?" <<< "$req" || fail "nisse-screen must require $dep"
done
out="$(rpmlint -r tests/rpm/nisse-screen.rpmlintrc "$rpmf" 2>&1 || true)"
errors="$(printf '%s\n' "$out" | grep -c ': E: ' || true)"
[ "$errors" = 0 ] || { printf '%s\n' "$out" | grep ': E: '; fail "rpmlint: $errors error(s)"; }
echo "ok   requirements, rpmlint: 0 errors"

# The built command refuses to serve without its socket, and its usage names every command.
bin="$(ls services/target/release/nisse-screen services/target/debug/nisse-screen 2>/dev/null | head -1 || true)"
if [ -n "$bin" ]; then
    "$bin" serve 2>/dev/null && fail "serve ran without a socket from systemd"
    usage="$("$bin" 2>&1 || true)"
    for word in observe read 'act KIND' 'stop on|off' ping; do
        grep -qF "$word" <<< "$usage" || fail "the usage lacks: $word"
    done
    echo "ok   the command's usage"
fi
echo "PASS: nisse-screen"
