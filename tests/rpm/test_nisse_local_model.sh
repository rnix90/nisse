#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-923c: the local model's service (packaging/rpm/nisse-local-model). Part 1 (static, runs anywhere): the unit files hold the properties that matter.
# Part 2 (live, in the Fedora build VM with sudo, nisse-ollama and nisse-model-qwen3-vl installed and the nisse-local-model RPM built):
#   tools/rpm/build-rpm.sh nisse-local-model && tests/rpm/test_nisse_local_model.sh --live
# proves: nothing runs at rest, the first connection starts Ollama and gets an answer, the model is listed, the server listens on loopback only, and
# Ollama stops again after the idle time (so the model holds no memory when nobody asks).
set -u
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fail=$((fail + 1)); }
d=packaging/rpm/nisse-local-model
for f in nisse-local-model.socket nisse-local-model-proxy.service nisse-local-model.service nisse-local-model-wait nisse-local-model-proxy 85-nisse-local-model.preset backends.toml nisse-local-model.spec; do
    [ -f "$d/$f" ] && ok "$f exists" || bad "$f is missing"
done
[ "$fail" -eq 0 ] || { echo "FAILED: $fail"; exit 1; }
has() { grep -qE "$2" "$d/$1" && ok "$3" || bad "$3"; }
has nisse-local-model.socket '^ListenStream=127\.0\.0\.1:11436$' "the socket listens on loopback only, port 11436"
if grep -qE '^ListenStream=(0\.0\.0\.0|\[::\]|[0-9]+$)' "$d/nisse-local-model.socket"; then bad "the socket listens on every address"; else ok "the socket does not listen on every address"; fi
has nisse-local-model.socket '^Service=nisse-local-model-proxy\.service$' "the socket starts the proxy, not the server directly"
has nisse-local-model-proxy.service '^ExecStart=/usr/libexec/nisse/nisse-local-model-proxy --exit-idle-time=[0-9]+ 127\.0\.0\.1:11435' "the proxy forwards to the private port and exits when idle"
has nisse-local-model-proxy.service '^Requires=nisse-local-model\.service' "the proxy needs the server"
has nisse-local-model.service '^StopWhenUnneeded=yes' "the server stops when nothing needs it"
has nisse-local-model.service '^Environment=OLLAMA_HOST=127\.0\.0\.1:11435' "the server binds the private loopback port"
has nisse-local-model.service '^Environment=OLLAMA_MODELS=/var/lib/nisse-local-model/models$' "the server uses its own writable model folder (Ollama writes a metadata folder into it)"
has nisse-local-model.service '^StateDirectory=nisse-local-model nisse-local-model/models$' "systemd makes that folder for the throwaway user"
has nisse-local-model.service '^ExecStartPre=/usr/bin/ln -sfn /usr/share/nisse/models/blobs /var/lib/nisse-local-model/models/blobs$' "the baked-in blobs are linked in, not copied"
has nisse-local-model.service '^ExecStartPre=/usr/bin/ln -sfn /usr/share/nisse/models/manifests /var/lib/nisse-local-model/models/manifests$' "the baked-in manifest is linked in"
has nisse-local-model.service '^DynamicUser=yes' "the server runs as a throwaway user, not root"
has nisse-local-model.service '^ExecStartPost=/usr/libexec/nisse/nisse-local-model-wait' "the start waits until the server answers"
has nisse-local-model.service '^ProtectSystem=strict' "the system folders are read-only to it"
has nisse-local-model.service '^OOMScoreAdjust=[1-9]' "the kernel drops it first when memory runs out"
has nisse-local-model.service '^MemoryHigh=' "the server has a memory ceiling"
if grep -q '^WantedBy=' "$d/nisse-local-model.service" "$d/nisse-local-model-proxy.service"; then bad "a service is wanted by a target (it would start at boot)"; else ok "neither service starts at boot by itself"; fi
has 85-nisse-local-model.preset '^enable nisse-local-model\.socket$' "the preset enables only the socket"
has backends.toml '^offline = "local"$' "the default config steps down to the local backend when offline"
has nisse-local-model.spec '^%config\(noreplace\) %\{_sysconfdir\}/nisse/backends\.toml$' "the default config is shipped as a config file the person's edits survive"
bash -n "$d/nisse-local-model-wait" && ok "the wait script parses" || bad "the wait script does not parse"
# The build VM is permissive, so it cannot see this: a socket whose service starts systemd-socket-proxyd by name gets that program's SELinux type, which may not open our ports.
named="$(grep -rlE '^ExecStart=[-@+!:]*/usr/lib/systemd/systemd-socket-proxyd' packaging --include='*.service' || true)"
[ -z "$named" ] && ok "no unit names systemd-socket-proxyd itself (SELinux would refuse its socket the port)" || bad "SELinux refuses the socket of: $named"
if command -v systemd-analyze >/dev/null 2>&1; then
    s="$(mktemp -d)"; cp "$d"/nisse-local-model.socket "$d"/nisse-local-model-proxy.service "$d"/nisse-local-model.service "$s"/
    sed -i 's#/usr/bin/ollama#/bin/true#; s#/usr/libexec/nisse/nisse-local-model-wait#/bin/true#; s#/usr/libexec/nisse/nisse-local-model-proxy#/bin/true#' "$s"/nisse-local-model.service
    out="$(systemd-analyze verify "$s"/nisse-local-model.socket "$s"/nisse-local-model-proxy.service "$s"/nisse-local-model.service 2>&1 | grep -viE "not found|No such file" | grep -E "nisse-local-model.*(Unknown|Failed|invalid|not valid)" || true)"
    [ -z "$out" ] && ok "systemd-analyze verify finds no error in the units" || bad "systemd-analyze: $out"
    rm -rf "$s"
fi

if [ "${1:-}" = "--live" ]; then
    rpm -q nisse-ollama nisse-model-qwen3-vl >/dev/null 2>&1 || { bad "install nisse-ollama and nisse-model-qwen3-vl first"; echo "FAILED: $fail"; exit 1; }
    pkg="$(ls -v out/rpmbuild/RPMS/noarch/nisse-local-model-[0-9]*.rpm 2>/dev/null | tail -1)"
    [ -n "$pkg" ] || { bad "build the RPM first (tools/rpm/build-rpm.sh nisse-local-model)"; echo "FAILED: $fail"; exit 1; }
    sudo dnf install -y "$pkg" >/dev/null 2>&1 && ok "the package installs" || bad "the package does not install"
    sudo mkdir -p /run/systemd/system/nisse-local-model-proxy.service.d
    printf '[Service]\nExecStart=\nExecStart=/usr/lib/systemd/systemd-socket-proxyd --exit-idle-time=6 127.0.0.1:11435\n' | sudo tee /run/systemd/system/nisse-local-model-proxy.service.d/test.conf >/dev/null
    sudo systemctl daemon-reload
    trap 'sudo systemctl stop nisse-local-model.socket nisse-local-model-proxy.service nisse-local-model.service 2>/dev/null; sudo rm -rf /run/systemd/system/nisse-local-model-proxy.service.d; sudo systemctl daemon-reload' EXIT
    sudo systemctl start nisse-local-model.socket
    [ "$(systemctl is-active nisse-local-model.service)" != active ] && ok "at rest: the socket is up and the server is NOT running" || bad "the server runs with nobody asking"
    ss -ltn 2>/dev/null | grep -q '127.0.0.1:11436' && ok "port 11436 is open on loopback" || bad "port 11436 is not open on loopback"
    if ss -ltn 2>/dev/null | grep -E ':(11436|11435)\b' | grep -vq '127.0.0.1'; then bad "a port is open beyond loopback"; else ok "no port is open beyond loopback"; fi
    v="$(curl -s -m 40 127.0.0.1:11436/api/version)"
    echo "$v" | grep -q '"version"' && ok "the first connection started the server and got an answer: $v" || bad "no answer on the first connection: $v"
    [ "$(systemctl is-active nisse-local-model.service)" = active ] && ok "the server is running while it is used" || bad "the server is not running after a request"
    curl -s -m 10 127.0.0.1:11436/api/tags | grep -q '"name":"qwen3-vl:2b-instruct"' && ok "the baked-in model is listed through the socket" || bad "the model is not listed"
    for _ in $(seq 1 30); do sleep 1; [ "$(systemctl is-active nisse-local-model.service)" != active ] && break; done
    [ "$(systemctl is-active nisse-local-model.service)" != active ] && ok "the server stopped by itself after the idle time" || bad "the server is still running after the idle time"
    v2="$(curl -s -m 40 127.0.0.1:11436/api/version)"
    echo "$v2" | grep -q '"version"' && ok "a later connection starts it again" || bad "no answer after the stop: $v2"
fi
[ "$fail" -eq 0 ] && { echo "PASS: nisse-local-model"; exit 0; } || { echo "FAILED: $fail"; exit 1; }
