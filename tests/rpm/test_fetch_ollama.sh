#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-621: the local eye's installer (packaging/rpm/nisse-extras/nisse-fetch-ollama), the Eye choice and its background
# install (nisse-eye-setup, nisse-eye-install.service), with stand-ins for curl, systemctl and the notice programs. The
# downloads are pinned by sha256 and a mismatch must stop it before anything is installed; the system's eye is named only
# once the model is there. Needs bash, tar and zstd.
set -u
cd "$(dirname "$0")/../.."
failures=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; failures=$((failures + 1)); }

script=packaging/rpm/nisse-extras/nisse-fetch-ollama
setup=packaging/rpm/nisse-extras/nisse-eye-setup
pins=packaging/rpm/nisse-extras/extras.d/ollama.pins
for f in "$script" "$setup" "$pins"; do [ -f "$f" ] || { echo "FAIL: $f is missing"; exit 1; }; done
pin() { sed -n "s/^$1=//p" "$pins"; }

for v in OLLAMA_VERSION OLLAMA_URL OLLAMA_SHA256 OLLAMA_ROCM_URL OLLAMA_ROCM_SHA256 OLLAMA_MODEL; do
    [ -n "$(pin $v)" ] || bad "pins: $v is not set"
done
case "$(pin OLLAMA_URL)" in https://github.com/ollama/ollama/releases/download/"$(pin OLLAMA_VERSION)"/*) ok "pins: a fixed release from Ollama's own repository" ;; *) bad "pins url: $(pin OLLAMA_URL)" ;; esac

s="$(mktemp -d)"
trap 'rm -rf "$s"' EXIT
mkdir -p "$s/bin" "$s/fx/main/bin" "$s/fx/main/lib/ollama" "$s/fx/rocm/lib/ollama/rocm"
# the fixture's ollama records what it is asked; like the real one it dies without HOME, which a system service lacks
printf '#!/bin/sh\n[ -n "${HOME:-}" ] || { echo "panic: HOME is not defined" >&2; exit 2; }\necho "ollama $* host=$OLLAMA_HOST" >> "$S/calls"\necho "pulling manifest" >&2\n[ -f "$S/pullfails" ] && { echo "Error: file does not exist" >&2; echo "progress junk" >&2; exit 1; }\nexit 0\n' > "$s/fx/main/bin/ollama"
chmod 755 "$s/fx/main/bin/ollama"
echo cuda > "$s/fx/main/lib/ollama/cuda"
echo rocm > "$s/fx/rocm/lib/ollama/rocm/lib"
tar --zstd -cf "$s/main.tar.zst" -C "$s/fx/main" bin lib
tar --zstd -cf "$s/rocm.tar.zst" -C "$s/fx/rocm" lib
mkdir -p "$s/pins"
sed -e "s/^OLLAMA_SHA256=.*/OLLAMA_SHA256=$(sha256sum "$s/main.tar.zst" | cut -d' ' -f1)/" \
    -e "s/^OLLAMA_ROCM_SHA256=.*/OLLAMA_ROCM_SHA256=$(sha256sum "$s/rocm.tar.zst" | cut -d' ' -f1)/" "$pins" > "$s/pins/ollama.pins"

stub() { printf '#!/bin/sh\n%s\n' "$2" > "$s/bin/$1"; chmod 755 "$s/bin/$1"; }
stub curl 'echo "curl $*" >> "$S/calls"
case "$*" in
  *127.0.0.1*) [ -f "$S/serverdown" ] && exit 7; exit 0 ;;
esac
[ -f "$S/curlfails" ] && exit 6
url=""; out=""
while [ $# -gt 0 ]; do case "$1" in -o) out="$2"; shift ;; https:*) url="$1" ;; esac; shift; done
case "$url" in *rocm*) cp "$S/rocm.tar.zst" "$out" ;; *) cp "$S/main.tar.zst" "$out" ;; esac'
stub systemctl 'echo "systemctl $*" >> "$S/calls"
case "$1" in
  is-active) [ -f "$S/inactive" ] && exit 3 ;;
  show) echo 4242 ;;
esac
exit 0'
# who listens on the model port: its own service, unless a test says another program took it (from the start, or once the
# model has been fetched)
stub ss 'echo "ss $*" >> "$S/calls"
pid=4242
[ -f "$S/squatter" ] && pid=999
[ -f "$S/squatter-late" ] && grep -q "^ollama pull" "$S/calls" && pid=999
echo "LISTEN 0 4096 127.0.0.1:11434 0.0.0.0:* users:((\"ollama\",pid=$pid,fd=3))"'
stub tar 'echo "tar $*" >> "$S/calls"; exec /usr/bin/tar "$@"'
stub sleep 'exit 0'

export S="$s" PATH="$s/bin:$PATH" NISSE_ROOT="$s/root" NISSE_OLLAMA_PINS="$s/pins/ollama.pins"
reset() { rm -rf "$s/root" "$s/pullfails" "$s/curlfails" "$s/serverdown" "$s/inactive" "$s/squatter" "$s/squatter-late"; mkdir -p "$s/root/sys/class/drm"; : > "$s/calls"; }
card() { mkdir -p "$s/root/sys/class/drm/card$1/device"; echo "$2" > "$s/root/sys/class/drm/card$1/device/vendor"; }
run() { "$@" > "$s/out" 2> "$s/err"; echo $? > "$s/rc"; }
rc() { cat "$s/rc"; }
eye="$s/root/etc/nisse/eye.toml"

# a computer with an Intel card
reset; card 0 0x8086
run "$script" install
[ "$(rc)" = 0 ] && [ -x "$s/root/opt/ollama/bin/ollama" ] && ok "install: Ollama ends up in /opt/ollama" || bad "install: rc $(rc) $(cat "$s/err")"
grep -q "curl .*$(pin OLLAMA_URL)" "$s/calls" && ! grep -q rocm "$s/calls" && ok "install: the pinned archive, and no AMD add-on without an AMD card" || bad "downloads: $(grep curl "$s/calls")"
grep -q "systemctl enable --now nisse-ollama.service" "$s/calls" && ok "install: its service is switched on" || bad "service: $(cat "$s/calls")"
grep -q "ollama pull $(pin OLLAMA_MODEL) host=127.0.0.1:11434" "$s/calls" && ok "install: the pinned model is fetched through the local service" || bad "pull: $(grep '^ollama' "$s/calls")"
grep -qx 'kind = "ollama"' "$eye" && grep -qx 'base_url = "http://127.0.0.1:11434"' "$eye" && grep -qx "model = \"$(pin OLLAMA_MODEL)\"" "$eye" && ok "install: the system's eye is the local model" || bad "eye.toml: $(cat "$eye" 2>&1)"
[ "$(stat -c %a "$eye")" = 644 ] && ok "install: everyone can read the eye setting" || bad "eye.toml mode $(stat -c %a "$eye")"
[ -z "$(ls "$s/root/opt" | grep -v '^ollama$\|^ollama-models$')" ] && ok "install: no archive or half-made folder is left behind" || bad "left in /opt: $(ls "$s/root/opt")"

grep -q -- 'curl -fsSL .*github.com' "$s/calls" && [ ! -s "$s/err" ] && ok "install: no progress noise, so a failure's reason is what gets shown" || bad "noise: $(cat "$s/err")"

reset; card 0 0x8086
run env -u HOME "$script" install
[ "$(rc)" = 0 ] && [ -f "$eye" ] && ok "install: works from a system service, which has no HOME" || bad "no HOME: rc $(rc) $(cat "$s/err")"

# the same again: nothing is downloaded twice
: > "$s/calls"; run "$script" install
[ "$(rc)" = 0 ] && ! grep -q 'github.com' "$s/calls" && grep -q '^ollama pull' "$s/calls" && ok "install: a second run keeps the program and checks the model" || bad "rerun: $(cat "$s/calls")"

reset; card 0 0x8086; card 1 0x1002
run "$script" install
[ "$(rc)" = 0 ] && grep -q "curl .*$(pin OLLAMA_ROCM_URL)" "$s/calls" && [ -f "$s/root/opt/ollama/lib/ollama/rocm/lib" ] && [ -f "$s/root/opt/ollama/lib/ollama/cuda" ] && ok "install: with an AMD card the add-on is unpacked over it" || bad "amd: rc $(rc) $(grep curl "$s/calls") $(cat "$s/err")"

reset; sed 's/^OLLAMA_SHA256=.*/OLLAMA_SHA256=0000/' "$s/pins/ollama.pins" > "$s/pins/wrong"
NISSE_OLLAMA_PINS="$s/pins/wrong" run "$script" install
[ "$(rc)" = 1 ] && grep -qi checksum "$s/err" && [ ! -e "$s/root/opt/ollama" ] && [ ! -e "$eye" ] && ! grep -q systemctl "$s/calls" && ok "install: a download that does not match the pin is refused and nothing is installed" || bad "wrong sha: rc $(rc) $(cat "$s/err") $(ls "$s/root/opt" 2>&1)"
[ -z "$(ls "$s/root/opt" 2>/dev/null | grep -v '^ollama-models$')" ] && ok "install: the refused download is removed" || bad "left: $(ls "$s/root/opt")"

reset; touch "$s/curlfails"
run "$script" install
[ "$(rc)" = 1 ] && grep -qi 'could not download' "$s/err" && [ ! -e "$s/root/opt/ollama" ] && ok "install: a failed download is said plainly and leaves nothing" || bad "curl failure: $(cat "$s/err")"

reset; touch "$s/pullfails"
run "$script" install
[ "$(rc)" = 1 ] && grep -qi 'model' "$s/err" && [ ! -e "$eye" ] && ok "install: without its model the eye is not switched to it" || bad "pull failure: rc $(rc) $(cat "$s/err")"
grep -q 'file does not exist' "$s/err" && ! grep -q 'progress junk' "$s/err" && ok "install: Ollama's own reason is passed on, without its progress output" || bad "pull reason: $(cat "$s/err")"

reset; mkdir -p "$s/root/opt/nisse-ollama.Ab12Cd/tree" "$s/root/opt/other" "$s/root/opt/ollama.backup"
run "$script" install
[ "$(rc)" = 0 ] && [ ! -e "$s/root/opt/nisse-ollama.Ab12Cd" ] && [ -d "$s/root/opt/other" ] && ok "install: what a killed earlier try left behind is cleared" || bad "leftovers: $(ls "$s/root/opt")"
[ -d "$s/root/opt/ollama.backup" ] && ok "install: someone's own folder is not taken for a leftover" || bad "backup removed: $(ls "$s/root/opt")"
grep -q '^tar .*--no-same-owner' "$s/calls" && grep -q '^tar .*--no-same-permissions' "$s/calls" && ok "install: the archive does not decide who owns the files or what they may do" || bad "tar: $(grep '^tar' "$s/calls")"

# an Ollama somebody put there themselves
reset; mkdir -p "$s/root/opt/ollama/bin"; echo mine > "$s/root/opt/ollama/bin/ollama"
run "$script" install
[ "$(rc)" = 1 ] && grep -q '/opt/ollama' "$s/err" && [ "$(cat "$s/root/opt/ollama/bin/ollama")" = mine ] && [ ! -e "$eye" ] && ! grep -q 'github.com\|systemctl' "$s/calls" && ok "install: somebody's own Ollama is left alone and said" || bad "foreign program: rc $(rc) $(cat "$s/err")"
reset; mkdir -p "$s/root/opt/ollama-models"; echo mine > "$s/root/opt/ollama-models/model"
run "$script" install
[ "$(rc)" = 1 ] && grep -q '/opt/ollama-models' "$s/err" && [ -f "$s/root/opt/ollama-models/model" ] && ! grep -q 'github.com' "$s/calls" && ok "install: and so are somebody's own models" || bad "foreign models: rc $(rc) $(cat "$s/err")"

# only nisse's own service may answer for the model
reset; touch "$s/squatter"
run "$script" install
[ "$(rc)" = 1 ] && grep -q 'port 11434' "$s/err" && [ ! -e "$eye" ] && ! grep -q '^ollama pull' "$s/calls" && ok "install: another program on the port is not asked for a model or made the eye" || bad "squatter: rc $(rc) $(cat "$s/err")"
reset; touch "$s/squatter-late"
run "$script" install
[ "$(rc)" = 1 ] && grep -q 'port 11434' "$s/err" && [ ! -e "$eye" ] && ok "install: nor one that takes the port while the model is fetched" || bad "late squatter: rc $(rc) $(cat "$s/err")"
reset; touch "$s/inactive"
run "$script" install
[ "$(rc)" = 1 ] && [ ! -e "$eye" ] && ! grep -q '^ollama pull' "$s/calls" && ok "install: an answer with the service not running is not trusted" || bad "inactive: rc $(rc) $(cat "$s/err")"

reset; touch "$s/serverdown"
run "$script" install
[ "$(rc)" = 1 ] && [ ! -e "$eye" ] && ! grep -q '^ollama pull' "$s/calls" && ok "install: a service that never answers is an error, not a wait forever" || bad "server down: rc $(rc) $(cat "$s/calls" | tail -3)"

# the Eye choice and its background install
stub fetch 'echo "fetch $*" >> "$S/calls"; [ -f "$S/fetchfails" ] && { echo "curl: (6) host" >&2; echo "nisse: could not download the archive. Check the network connection and try again." >&2; exit 1; }; exit 0'
stub loginctl 'case "$1" in list-sessions) echo "2 1000 alice seat0 -" ;; show-session) printf "Type=wayland\nActive=yes\n" ;; esac'
stub runuser 'while [ $# -gt 0 ]; do [ "$1" = "--" ] && { shift; break; }; shift; done; exec "$@"'
stub notify-send 'echo "notify-send $*" >> "$S/calls"'
cp "$s/bin/curl" "$s/curl.downloads"
stub curl 'echo "curl $*" >> "$S/calls"; [ -f "$S/offline" ] && exit 6; exit 0'
cp "$s/bin/curl" "$s/curl.reach"
# a real install into the stand-in folders, then back to the curl that only answers
installed() { cp "$s/curl.downloads" "$s/bin/curl"; run "$script" install; cp "$s/curl.reach" "$s/bin/curl"; [ -x "$s/root/opt/ollama/bin/ollama" ] || bad "the stand-in install did not install: $(cat "$s/err")"; }
export NISSE_FETCH="$s/bin/fetch" NISSE_NOTIFY_BIN="$s/bin"
pending="$s/root/var/lib/nisse/eye.pending"
status_is() { run "$setup" status; [ "$(rc)" = 0 ] && [ "$(cat "$s/out")" = "$1" ]; }
fresh() { reset; rm -f "$s/fetchfails" "$s/offline"; }

fresh
status_is claude && ok "choice: Claude is what there is before any answer, so setup has nothing to do for it" || bad "status: $(cat "$s/out")"
run "$setup" local
[ "$(rc)" = 0 ] && [ -f "$pending" ] && grep -qx 'systemctl start --no-block nisse-eye-install.service' "$s/calls" && ! grep -q '^fetch' "$s/calls" && ok "choice: Local Model starts the install in the background and returns" || bad "local: rc $(rc) $(cat "$s/calls")"
# an upgraded system never had the unit preset, so the retry at the next start must not depend on it
grep -qx 'systemctl enable nisse-eye-install.service' "$s/calls" && ok "choice: Local Model switches the retry on itself" || bad "enable: $(cat "$s/calls")"
status_is local && ok "choice: status says local" || bad "status: $(cat "$s/out")"

: > "$s/calls"; run "$setup" install
[ "$(rc)" = 0 ] && grep -qx 'fetch install' "$s/calls" && [ ! -e "$pending" ] && ok "install: the background run installs and is then done" || bad "install: rc $(rc) $(cat "$s/calls") $(cat "$s/err")"
grep -q 'notify-send .*Local Eye Ready' "$s/calls" && ok "install: the person is told when it is ready" || bad "no notice: $(cat "$s/calls")"
: > "$s/calls"; run "$setup" install
[ "$(rc)" = 0 ] && ! grep -q '^fetch\|^notify-send' "$s/calls" && ok "install: nothing pending, nothing done" || bad "idle: $(cat "$s/calls")"

fresh; run "$setup" local; : > "$s/calls"; touch "$s/fetchfails"; run "$setup" install
[ "$(rc)" = 0 ] && [ -f "$pending" ] && ok "install: a failed one stays pending, to be tried at the next start" || bad "failed: rc $(rc)"
grep -q 'notify-send .*Local Eye Not Installed.*could not download the archive.*next start' "$s/calls" && ok "install: and the person is told why" || bad "failure notice: $(grep notify "$s/calls")"

fresh; run "$setup" local; : > "$s/calls"; NISSE_FETCH=/bin/false run "$setup" install
grep -q 'notify-send .*could not be installed: the installer stopped\. nisse will' "$s/calls" && ok "install: a failure that gives no reason still reads as sentences" || bad "no reason: $(grep notify "$s/calls")"

fresh; run "$setup" local; : > "$s/calls"; touch "$s/offline"; run "$setup" install
[ "$(rc)" = 0 ] && [ -f "$pending" ] && ! grep -q '^fetch\|^notify-send' "$s/calls" && grep -qi 'no network' "$s/out" "$s/err" && ok "install: without a network it waits quietly" || bad "offline: $(cat "$s/calls")"

fresh; run "$setup" local; installed; mkdir -p "$s/root/opt/nisse-ollama.Zz99Yy"; : > "$s/calls"
run "$setup" claude
[ "$(rc)" = 0 ] && [ ! -e "$eye" ] && [ ! -e "$pending" ] && [ ! -e "$s/root/opt/nisse-ollama.Zz99Yy" ] && ok "choice: Claude removes the setting and anything half-done" || bad "claude: rc $(rc) $(ls "$s/root/opt") $(cat "$s/err")"
# the download is long: choosing Claude keeps it, and it goes only when asked for (N-306h)
[ -x "$s/root/opt/ollama/bin/ollama" ] && [ -f "$s/root/opt/ollama-models/.nisse" ] && ok "choice: Claude keeps the downloaded model" || bad "kept: $(ls "$s/root/opt")"
stop="$(grep -n 'systemctl stop nisse-eye-install.service' "$s/calls" | cut -d: -f1)"
grep -q 'systemctl disable --now nisse-ollama.service' "$s/calls" && [ -n "$stop" ] && ok "choice: a running install is stopped, and the model service switched off" || bad "services: $(cat "$s/calls")"
status_is claude && ok "choice: status says claude" || bad "status: $(cat "$s/out")"
run "$setup" files; [ "$(cat "$s/out")" = kept ] && ok "files: says the model is still here" || bad "files: $(cat "$s/out")"
: > "$s/calls"; run "$setup" remove
[ "$(rc)" = 0 ] && [ "$(head -1 "$s/out")" = removing ] && [ -z "$(ls "$s/root/opt")" ] && ok "remove: says it has begun, then deletes the program and the model" || bad "remove: rc $(rc) $(cat "$s/out") $(ls "$s/root/opt") $(cat "$s/err")"
grep -q 'systemctl disable --now nisse-ollama.service' "$s/calls" && ok "remove: the model service is off first" || bad "remove services: $(cat "$s/calls")"
run "$setup" files; [ "$(cat "$s/out")" = none ] && ok "files: nothing is left" || bad "files after remove: $(cat "$s/out")"
fresh; run "$setup" local; installed; run "$setup" remove
[ "$(rc)" = 1 ] && [ -x "$s/root/opt/ollama/bin/ollama" ] && grep -q 'choose Claude first' "$s/err" && ok "remove: refused while the local model is the eye" || bad "remove in use: rc $(rc) $(cat "$s/err")"
fresh; mkdir -p "$s/root/opt/ollama/bin" "$s/root/opt/ollama-models"; echo mine > "$s/root/opt/ollama/bin/ollama"; echo mine > "$s/root/opt/ollama-models/model"
run "$setup" claude
[ "$(rc)" = 0 ] && [ -f "$s/root/opt/ollama/bin/ollama" ] && [ -f "$s/root/opt/ollama-models/model" ] && ok "choice: Claude does not delete an Ollama nisse did not install" || bad "claude over foreign: rc $(rc) $(ls "$s/root/opt")"
run "$setup" files; [ "$(cat "$s/out")" = none ] && ok "files: an Ollama nisse did not install is not offered for removal" || bad "files foreign: $(cat "$s/out")"
run "$setup" remove
[ -f "$s/root/opt/ollama/bin/ollama" ] && [ -f "$s/root/opt/ollama-models/model" ] && ok "remove: leaves an Ollama nisse did not install" || bad "remove over foreign: $(ls "$s/root/opt")"
run "$setup" nonsense; [ "$(rc)" = 2 ] && ok "choice: anything else is refused" || bad "nonsense: rc $(rc)"

# what ships with it
unit=packaging/rpm/nisse-extras/nisse-eye-install.service
manifest=packaging/rpm/nisse-extras/choice-eye.toml
grep -qx 'Type=exec' "$unit" 2>/dev/null && ok "service: starting it never makes the boot wait for the download" || bad "service type"
grep -qx 'ConditionPathExists=/var/lib/nisse/eye.pending' "$unit" && grep -q '^After=.*network-online.target' "$unit" && grep -qx 'ExecStart=/usr/libexec/nisse/nisse-eye-setup install' "$unit" && ok "service: runs while an install is pending, after the network" || bad "service: $(cat "$unit")"
grep -q 'enable nisse-eye-install.service' packaging/rpm/nisse-extras/85-nisse-extras.preset && ok "service: enabled, so a failed install is retried" || bad "preset"
python3 - "$manifest" <<'PY' && ok "manifest: Local Model asks for Accept, naming NVIDIA's license; Claude does not" || bad "manifest terms"
import sys, tomllib
m = tomllib.load(open(sys.argv[1], 'rb'))
o = {x['value']: x for x in m['options']}
assert m['default'] == 'claude' and 'terms' not in o['claude']
t = o['local']['terms']
assert 'https://docs.nvidia.com/cuda/eula/' in t and 'MIT' in t and 'Apache-2.0' in t
assert 'Choosing Claude later keeps it; Settings can remove it.' in t and 'removes it all' not in t, t[-200:]
PY

[ "$failures" = 0 ] && echo "PASS: the local eye's installer and choice" || { echo "$failures failed"; exit 1; }
