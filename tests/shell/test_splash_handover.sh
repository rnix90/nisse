#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-502e: nisse-splash-handover ends the boot splash once a picture made by a program other than Plymouth is on the screen (the
# login manager's compositor drew its first frame), or when the time limit runs out; it does nothing when Plymouth is not running.
# The login manager's nisse drop-in deactivates Plymouth instead of quitting it and starts this. A fake plymouth and a fake debugfs
# folder stand in for the real ones; no root. Runs in the build VM or in Git Bash.
set -u
cd "$(dirname "$0")/../.."
dir="$PWD/packaging/rpm/nisse-plymouth"
script="$dir/nisse-splash-handover"
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

# the state file of a DRM device, as the kernel writes it (seen in the guest, 2026-12-06): a plane, its picture (fb) and the program
# that made it; a plane with no picture has fb=0 and no maker
plane() { printf 'plane[%d]: plane-%d\n\tcrtc=crtc-0\n\tfb=%d\n\t\tallocated by = %s\n\t\trefcount=2\n' "$1" "$1" "$2" "$3"; }
off() { printf 'plane[%d]: plane-%d\n\tcrtc=(null)\n\tfb=0\n' "$1" "$1"; }

# a fresh sandbox: a fake plymouth that records its calls (--ping answers with the code in $work/ping, quit with $work/quit) and
# a debugfs folder with a card, its render node and a client folder (which has no state file)
fresh() {
    work="$(mktemp -d)"
    mkdir -p "$work/dri/1" "$work/dri/128" "$work/dri/client-3"
    cat > "$work/plymouth" <<EOF
#!/bin/sh
echo "\$*" >> "$work/calls"
case "\$1" in
    --ping) exit "\$(cat "$work/ping")" ;;
    quit) exit "\$(cat "$work/quit")" ;;
esac
exit 0
EOF
    chmod +x "$work/plymouth"
    echo 0 > "$work/ping"; echo 0 > "$work/quit"; : > "$work/calls"
    export NISSE_PLYMOUTH="$work/plymouth" NISSE_DRM_DEBUG="$work/dri" NISSE_SPLASH_WAIT=3
}
run() {   # run the script; its output in $work/out, its exit code in $rc, how long it took (whole seconds) in $took
    local start=$SECONDS
    sh "$script" > "$work/out" 2>&1
    rc=$?
    took=$((SECONDS - start))
}
calls() { tr '\n' ' ' < "$work/calls"; }

[ -f "$script" ] || { echo "FAIL no script at $script"; exit 1; }

fresh; echo 1 > "$work/ping"; run
if [ "$rc" = 0 ] && ! grep -q '^quit' "$work/calls" && [ "$took" -le 1 ]; then ok "Plymouth not running: nothing to end, at once"; else bad "Plymouth not running: rc $rc, calls $(calls), $took s"; fi

fresh; { plane 33 43 kwin_wayland; off 34; } > "$work/dri/1/state"; plane 33 46 kwin_wayland > "$work/dri/128/state"; run
if [ "$rc" = 0 ] && grep -qx 'quit --retain-splash' "$work/calls" && [ "$took" -le 1 ]; then ok "the compositor's picture is on the screen: Plymouth ends at once, keeping its picture"; else bad "compositor picture: rc $rc, calls $(calls), $took s"; fi
grep -qi 'no boot splash picture' "$work/out" && ok "it says no splash picture was left to keep" || bad "no word of why: $(cat "$work/out")"

# what the screen held on the installed disk when the compositor had opened the screen but drawn nothing yet (systemd-logind is the
# master for it then): still Plymouth's picture, so it waits
fresh; { plane 33 41 plymouthd; off 34; } > "$work/dri/1/state"; run
if [ "$rc" = 0 ] && grep -qx 'quit --retain-splash' "$work/calls" && [ "$took" -ge 3 ] && [ "$took" -le 5 ]; then ok "only Plymouth's picture is on the screen: it waits the limit, then ends Plymouth"; else bad "only plymouth picture: rc $rc, calls $(calls), $took s"; fi
grep -qi 'waited' "$work/out" && ok "it says it waited the limit" || bad "no word of the limit: $(cat "$work/out")"

fresh; { plane 33 41 plymouthd; off 34; } > "$work/dri/1/state"
( sleep 1; { plane 33 43 kwin_wayland; off 34; } > "$work/dri/1/state.new"; mv "$work/dri/1/state.new" "$work/dri/1/state" ) &
run; wait
if grep -qx 'quit --retain-splash' "$work/calls" && [ "$took" -ge 1 ] && [ "$took" -le 2 ]; then ok "the compositor draws a moment later: Plymouth ends then, not at the limit"; else bad "late compositor: calls $(calls), $took s"; fi
grep -qi 'has the screen' "$work/out" && ok "it says the login screen or the desktop took over" || bad "no word of the takeover: $(cat "$work/out")"

# a boot with no picture of Plymouth's on the screen (no rhgb, or a serial console forcing its text mode; seen on the harness's
# installed disk, where waiting for the desktop held the text logins back 6 to 10 s): nothing to keep, so it ends Plymouth at once
fresh; { off 33; off 34; } > "$work/dri/1/state"; run
if [ "$rc" = 0 ] && grep -qx 'quit --retain-splash' "$work/calls" && [ "$took" -le 1 ]; then ok "no splash picture on the screen: Plymouth ends at once"; else bad "no splash picture: rc $rc, calls $(calls), $took s"; fi

# no debugfs to read (it could be locked down): it cannot tell, so it ends Plymouth at once, as Fedora does, rather than hold the boot
fresh; export NISSE_DRM_DEBUG="$work/no-debugfs"; run
if [ "$rc" = 0 ] && grep -qx 'quit --retain-splash' "$work/calls" && [ "$took" -le 1 ]; then ok "no debugfs to read: Plymouth ends at once"; else bad "no debugfs: rc $rc, calls $(calls), $took s"; fi

fresh; plane 33 43 kwin_wayland > "$work/dri/1/state"; echo 1 > "$work/quit"; run
[ "$rc" = 0 ] && ok "a failing quit is not a failed service" || bad "a failing quit made it exit $rc"

# the units: the login manager deactivates Plymouth (keeps its picture, gives up the screen) instead of waiting for its quit, and
# starts the handover; the handover runs after the login manager and holds nothing up
drop="$dir/50-nisse-splash-handover.conf"
unit="$dir/nisse-splash-handover.service"
for line in 'Conflicts=plymouth-quit.service' 'OnFailure=plymouth-quit.service' 'Wants=nisse-splash-handover.service' \
            'ExecStartPre=-/usr/bin/plymouth deactivate'; do
    grep -qxF "$line" "$drop" 2>/dev/null && ok "drop-in: $line" || bad "the login manager's drop-in lacks $line"
done
for line in 'After=plasmalogin.service' 'Type=exec' 'ExecStart=/usr/libexec/nisse/nisse-splash-handover'; do
    grep -qxF "$line" "$unit" 2>/dev/null && ok "service: $line" || bad "nisse-splash-handover.service lacks $line"
done
grep -q 'sleep' "$drop" 2>/dev/null && bad "the drop-in must not wait: the login manager would stay starting" || ok "the drop-in waits for nothing"

[ "$failures" -eq 0 ] && { echo "PASS: splash handover"; exit 0; }
echo "FAIL: $failures failure(s)"; exit 1
