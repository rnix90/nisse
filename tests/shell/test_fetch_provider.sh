#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-921i: packaging/rpm/nisse-firstboot/nisse-fetch-provider with a fake installer. No network needed.
set -u
cd "$(dirname "$0")/../.."
script="$PWD/packaging/rpm/nisse-firstboot/nisse-fetch-provider"
fail=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=$((fail + 1)); }

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
export HOME="$work/home"; mkdir -p "$HOME"
export XDG_STATE_HOME="$work/state"
export PATH="$work/nobin:/usr/bin:/bin"; mkdir -p "$work/nobin"
status() { cat "$XDG_STATE_HOME/nisse/$1-fetch.status" 2>/dev/null || echo none; }
reset() { rm -rf "$HOME/.local" "$HOME/.grok" "$XDG_STATE_HOME" "$work/seen.env"; }
# an installer that records what it was given and leaves a binary where the vendor's does
fake_ok() { printf '#!/bin/sh\nenv > "%s/seen.env"\nmkdir -p "$HOME/.local/bin"; printf "#!/bin/sh\\n" > "$HOME/.local/bin/codex"; chmod +x "$HOME/.local/bin/codex"\n' "$work" > "$work/ok.sh"; chmod +x "$work/ok.sh"; }
fake_ok
printf '#!/bin/sh\nexit 1\n' > "$work/fail.sh"; chmod +x "$work/fail.sh"
printf '#!/bin/sh\nexit 0\n' > "$work/liar.sh"; chmod +x "$work/liar.sh"
run() { # provider; extra env in $@ after
    local p="$1"; shift
    env NISSE_CMDLINE="quiet" NISSE_PROBE_URL="http://127.0.0.1:9/" "$@" sh "$script" "$p" > "$work/out.txt" 2>&1
}

# the kinds it knows, and nothing else
reset; run nonsense; rc=$?
[ "$rc" = 2 ] && ok "an unknown provider is refused (exit 2)" || bad "unknown provider exit $rc"
[ "$(status nonsense)" = none ] && ok "and leaves no status" || bad "status written for an unknown provider"
run '../etc' ; rc=$?
[ "$rc" = 2 ] && ok "a name that is a path is refused" || bad "path-like name exit $rc"

# already there
reset; mkdir -p "$HOME/.local/bin"; printf '#!/bin/sh\n' > "$HOME/.local/bin/codex"; chmod +x "$HOME/.local/bin/codex"
run codex NISSE_CODEX_INSTALLER="$work/fail.sh"; rc=$?
{ [ "$rc" = 0 ] && [ "$(status codex)" = installed ]; } && ok "already installed: exit 0, nothing run" || bad "already installed gave exit $rc status $(status codex)"
reset; mkdir -p "$HOME/.grok/bin"; printf '#!/bin/sh\n' > "$HOME/.grok/bin/grok"; chmod +x "$HOME/.grok/bin/grok"
run grok NISSE_GROK_INSTALLER="$work/fail.sh"; rc=$?
{ [ "$rc" = 0 ] && [ "$(status grok)" = installed ]; } && ok "Grok is found where its own installer puts it" || bad "grok not found: exit $rc"

# no network
reset
run codex NISSE_CODEX_INSTALLER="$work/ok.sh"; rc=$?
{ [ "$rc" = 75 ] && [ "$(status codex)" = waiting-for-network ]; } && ok "no network: exit 75 and waiting-for-network" || bad "no network gave exit $rc status $(status codex)"
[ ! -e "$HOME/.local/bin/codex" ] && ok "and nothing was installed" || bad "installed without a network"

# a local server answers: online
python3 -u -m http.server 0 --bind 127.0.0.1 --directory "$work" > "$work/http.log" 2>&1 &
srv=$!
for i in 1 2 3 4 5 6 7 8 9 10; do port="$(grep -o 'port [0-9]*' "$work/http.log" | head -1 | grep -o '[0-9]*')"; [ -n "$port" ] && break; sleep 0.3; done
online="http://127.0.0.1:$port/"
reset
run codex NISSE_PROBE_URL="$online" NISSE_CODEX_INSTALLER="$work/ok.sh"; rc=$?
{ [ "$rc" = 0 ] && [ "$(status codex)" = installed ] && [ -x "$HOME/.local/bin/codex" ]; } && ok "online: the installer ran and Codex is there (exit 0)" || bad "install gave exit $rc status $(status codex): $(cat "$work/out.txt")"
grep -q '^CODEX_NON_INTERACTIVE=1$' "$work/seen.env" 2>/dev/null && ok "Codex's installer is told not to ask questions" || bad "CODEX_NON_INTERACTIVE not set"
reset
run codex NISSE_PROBE_URL="$online" NISSE_CODEX_INSTALLER="$work/fail.sh"; rc=$?
{ [ "$rc" = 1 ] && [ "$(status codex)" = failed ]; } && ok "a failed installer: exit 1 and failed" || bad "failed installer gave exit $rc status $(status codex)"
reset
run codex NISSE_PROBE_URL="$online" NISSE_CODEX_INSTALLER="$work/liar.sh"; rc=$?
{ [ "$rc" = 1 ] && [ "$(status codex)" = failed ]; } && ok "an installer that succeeds without a binary still counts as failed" || bad "liar installer gave exit $rc"
# no room
reset
run codex NISSE_PROBE_URL="$online" NISSE_CODEX_INSTALLER="$work/ok.sh" NISSE_FETCH_NEED_KB=999999999999; rc=$?
{ [ "$rc" = 73 ] && [ "$(status codex)" = no-room ]; } && ok "not enough room: exit 73 before anything is downloaded" || bad "no room gave exit $rc status $(status codex)"
tail -1 "$work/out.txt" | grep -q 'free space' && ok "and says so in a sentence as the last line" || bad "no sentence: $(tail -1 "$work/out.txt")"
[ ! -e "$HOME/.local/bin/codex" ] && ok "nothing installed when there is no room" || bad "installed without room"
# the live image keeps the home folder in memory: nothing is fetched there
reset
run codex NISSE_PROBE_URL="$online" NISSE_CMDLINE="quiet rd.live.image" NISSE_CODEX_INSTALLER="$work/ok.sh"; rc=$?
{ [ "$rc" = 75 ] && [ ! -e "$HOME/.local/bin/codex" ]; } && ok "on the live image: nothing downloaded (exit 75)" || bad "live image gave exit $rc"
kill $srv 2>/dev/null

# the defaults are the vendors' own installers, and are checked, not fetched blind
grep -q 'https://chatgpt.com/codex/install.sh' "$script" && ok "Codex comes from OpenAI's own installer" || bad "no Codex installer URL"
grep -q 'https://x.ai/cli/install.sh' "$script" && ok "Grok comes from xAI's own installer" || bad "no Grok installer URL"
bash -n "$script" 2>/dev/null; sh -n "$script" && ok "the script parses" || bad "the script does not parse"
[ "$fail" -eq 0 ] && { echo "PASS: fetch provider"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
