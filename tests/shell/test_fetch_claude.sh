#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Tests packaging/rpm/nisse-firstboot/nisse-fetch-claude with a fake installer. No network needed.
set -u
cd "$(dirname "$0")/../.."
script="$PWD/packaging/rpm/nisse-firstboot/nisse-fetch-claude"
unit="$PWD/packaging/rpm/nisse-firstboot/nisse-fetch-claude.service"
failures=0

check() { # name expected-exit expected-status
    local name="$1" want_rc="$2" want_status="$3" got_rc got_status
    got_rc="$rc"
    got_status="$(cat "$HOME/.local/state/nisse/claude-fetch.status" 2>/dev/null || echo none)"
    if [ "$got_rc" = "$want_rc" ] && [ "$got_status" = "$want_status" ]; then
        echo "ok   $name (exit $got_rc, status $got_status)"
    else
        echo "FAIL $name: wanted exit $want_rc / status $want_status, got exit $got_rc / status $got_status"
        failures=$((failures + 1))
    fi
}

ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; failures=$((failures + 1)); }

# Anthropic's release manifest, in the shape the real one has (pretty-printed; a musl entry beside each platform), saying
# the binary is $1 bytes. The installer reads the size from it too (N-515d).
manifest() {
    mkdir -p "$work/dl/9.9.9"
    printf '9.9.9\n' > "$work/dl/latest"
    cat > "$work/dl/9.9.9/manifest.json" <<EOF
{
  "version": "9.9.9",
  "platforms": {
    "darwin-arm64": { "binary": "claude", "checksum": "aa", "size": 5 },
    "linux-arm64": { "binary": "claude", "checksum": "bb", "size": $1 },
    "linux-x64": { "binary": "claude", "checksum": "cc", "size": $1 },
    "linux-x64-musl": { "binary": "claude", "checksum": "dd", "size": 7 }
  }
}
EOF
    export NISSE_CLAUDE_DOWNLOADS="file://$work/dl"
}

# Each case gets its own empty HOME and a PATH without the real claude. The fake installer notes the cache folder it was
# given (XDG_CACHE_HOME, which the real installer honors: measured in the build VM, N-515d) and whether it still exists.
fresh() {
    work="$(env -u TMPDIR mktemp -d)"
    export HOME="$work/home"
    export TMPDIR="$work/tmp"
    mkdir -p "$HOME/.local/bin" "$work/bin" "$TMPDIR"
    export PATH="$work/bin:/usr/bin:/bin"
    : > "$work/reachable"
    export NISSE_PROBE_URL="file://$work/reachable"
    export NISSE_CMDLINE="BOOT_IMAGE=/vmlinuz root=UUID=1 ro quiet"
    unset XDG_CACHE_HOME
    manifest 1000
    export NISSE_CLAUDE_INSTALLER="touch $work/installer-ran; printf '%s' \"\${XDG_CACHE_HOME:-unset}\" > $work/cache-seen; printf '#!/bin/sh\n' > $HOME/.local/bin/claude; chmod +x $HOME/.local/bin/claude"
}

fresh
printf '#!/bin/sh\n' > "$work/bin/claude"; chmod +x "$work/bin/claude"
sh "$script" >/dev/null 2>&1; rc=$?
check "claude already on PATH" 0 installed
[ ! -e "$work/installer-ran" ] && echo "ok   installer not called when claude exists" || { echo "FAIL installer ran although claude exists"; failures=$((failures + 1)); }

fresh
sh "$script" >/dev/null 2>&1; rc=$?
check "installer succeeds" 0 installed
[ -x "$HOME/.local/bin/claude" ] && echo "ok   claude was installed" || { echo "FAIL claude missing after install"; failures=$((failures + 1)); }

fresh
export NISSE_PROBE_URL="http://127.0.0.1:9/unreachable"
sh "$script" >/dev/null 2>&1; rc=$?
check "no network" 75 waiting-for-network
[ ! -e "$work/installer-ran" ] && echo "ok   installer not called without network" || { echo "FAIL installer ran without network"; failures=$((failures + 1)); }

fresh
export NISSE_CLAUDE_INSTALLER="exit 7"
sh "$script" >/dev/null 2>&1; rc=$?
check "installer fails with network up" 1 failed

fresh
export NISSE_CLAUDE_INSTALLER="true"
sh "$script" >/dev/null 2>&1; rc=$?
check "installer exits 0 but installs nothing" 1 failed

# N-515d: an installed system leaves the installer's cache where it is.
fresh
sh "$script" >/dev/null 2>&1; rc=$?
check "installed system installs" 0 installed
[ "$(cat "$work/cache-seen" 2>/dev/null)" = "unset" ] && ok "installed system: the cache is left alone" \
    || bad "installed system: the installer was given the cache folder '$(cat "$work/cache-seen" 2>/dev/null)'"

# A live session keeps the home folder on a small memory disk: the installer's cache goes to TMPDIR and is removed after.
fresh
export NISSE_CMDLINE="BOOT_IMAGE=/images/pxeboot/vmlinuz root=live:CDLABEL=nisse rd.live.image quiet"
sh "$script" >/dev/null 2>&1; rc=$?
check "live session installs" 0 installed
seen="$(cat "$work/cache-seen" 2>/dev/null)"
case "$seen" in
    "$TMPDIR"/?*)
        ok "live session: the installer's cache is in TMPDIR ($seen)"
        [ ! -e "$seen" ] && ok "live session: the cache folder is removed afterwards" || bad "live session: the cache folder $seen is left behind"
        ;;
    *) bad "live session: the installer's cache is '$seen', not in $TMPDIR" ;;
esac

# Too little room: said in plain words, before anything is downloaded, with its own exit code and status.
fresh
manifest 1000000000000000
sh "$script" > "$work/out" 2>&1; rc=$?
check "not enough room" 73 no-room
[ ! -e "$work/installer-ran" ] && ok "installer not called without room" || bad "installer ran without room"
last="$(grep -v '^ *$' "$work/out" | tail -1)"
if printf '%s' "$last" | grep -Eq '^Claude Code needs about [0-9]+ MB of free space, and only [0-9]+ MB is free\.$'; then
    ok "says the room it needs: $last"
else
    bad "the last line does not say the room it needs: '$last'"
fi

# The manifest cannot be read (an old or changed release service): the check uses the measured size and goes on.
fresh
rm -rf "$work/dl"
sh "$script" >/dev/null 2>&1; rc=$?
check "unreadable manifest still installs" 0 installed

# A manifest without this platform is the same as no manifest.
fresh
printf '{ "platforms": { "darwin-arm64": { "size": 5 } } }\n' > "$work/dl/9.9.9/manifest.json"
sh "$script" >/dev/null 2>&1; rc=$?
check "manifest without this platform still installs" 0 installed

# A server that answers every request with HTTP 403, like claude.ai does for bare HEAD requests, is still "online".
py="$(command -v python3 || command -v python || true)"
if [ -n "$py" ]; then
    fresh
    "$py" -c '
import http.server
class H(http.server.BaseHTTPRequestHandler):
    def do_HEAD(self):
        self.send_response(403)
        self.end_headers()
    do_GET = do_HEAD
    def log_message(self, *args):
        pass
s = http.server.HTTPServer(("127.0.0.1", 0), H)
print(s.server_address[1], flush=True)
s.serve_forever()' > "$work/port" &
    server_pid=$!
    for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s "$work/port" ] && break; sleep 0.3; done
    export NISSE_PROBE_URL="http://127.0.0.1:$(cat "$work/port")/"
    sh "$script" >/dev/null 2>&1; rc=$?
    kill "$server_pid" 2>/dev/null
    check "online even when the probe URL answers 403" 0 installed
else
    echo "skip online-despite-403 (no python on PATH)"
fi

for line in "ConditionPathExists=!%h/.local/bin/claude" "Type=oneshot" "ExecStart=/usr/bin/nisse-fetch-claude" \
            "Restart=on-failure" "RestartForceExitStatus=75" "RestartSec=120" "RestartPreventExitStatus=1 73" \
            "WantedBy=default.target"; do
    if grep -qxF "$line" "$unit" 2>/dev/null; then echo "ok   unit has $line"; else echo "FAIL unit lacks $line"; failures=$((failures + 1)); fi
done

# StartLimitIntervalSec is a [Unit] key; systemd ignores it in [Service]
if awk '/^\[Unit\]/{f=1;next} /^\[/{f=0} f' "$unit" | grep -qxF "StartLimitIntervalSec=0"; then
    echo "ok   unit has StartLimitIntervalSec=0 in [Unit]"
else
    echo "FAIL StartLimitIntervalSec=0 must be in the [Unit] section"; failures=$((failures + 1))
fi

if [ "$failures" -eq 0 ]; then echo "PASS: fetch-claude"; else echo "$failures failure(s)"; exit 1; fi
