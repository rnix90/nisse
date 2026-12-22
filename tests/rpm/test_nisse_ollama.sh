#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-923a: the BUILT nisse-ollama package. Run in the Fedora build VM after:
#   tools/rpm/mock-build.sh nisse-ollama
# Asserted: the files, the CPU variants from the oldest x86-64 up, no GPU runtime in the files or the requirements, the Provides and Conflicts that
# replace Fedora's ollama, no scriptlet that starts a service, and that the unpacked program starts, reports its version and answers the Anthropic
# Messages route (Fedora's 0.12.11 answers 404 there; nisse's Claude Code path needs it). No model is loaded: an unknown model gets a JSON error
# from the route, which is all this test needs.
set -euo pipefail
cd "$(dirname "$0")/../.."

fail() { echo "FAIL: $*" >&2; exit 1; }
RPMS=out/rpmbuild/RPMS/x86_64
rpm_path="$(ls -v "$RPMS"/nisse-ollama-[0-9]*.rpm 2>/dev/null | grep -v debug | tail -1 || true)"
[ -n "$rpm_path" ] || fail "nisse-ollama RPM not found (run tools/rpm/mock-build.sh nisse-ollama)"

files="$(rpm -qlp "$rpm_path")"
for f in /usr/bin/ollama /usr/lib/ollama/llama-server /usr/lib/ollama/libggml-cpu-sse42.so /usr/lib/ollama/libggml-cpu-x64.so \
         /usr/lib/ollama/libggml-cpu-haswell.so; do
    printf '%s\n' "$files" | grep -qxF "$f" || fail "the package lacks $f"
done
echo "ok   the program, the server and the CPU variants (from the oldest x86-64 up) are in the package"

if printf '%s\n' "$files" | grep -qiE 'cuda|hip|rocm|vulkan|ggml-(cuda|hip|vulkan|sycl|opencl)'; then fail "a GPU runtime is in the package"; fi
if rpm -qp --requires "$rpm_path" | grep -qiE 'rocm|hip|cuda|vulkan'; then fail "the package requires a GPU runtime"; fi
echo "ok   no GPU runtime in the files or the requirements"

rpm -qp --provides "$rpm_path" | grep -qx "ollama = $(rpm -qp --qf '%{VERSION}' "$rpm_path")" || fail "does not provide ollama"
rpm -qp --conflicts "$rpm_path" | grep -qx "ollama" || fail "does not conflict with Fedora's ollama"
echo "ok   it provides ollama and conflicts with Fedora's ollama"
if rpm -qp --provides "$rpm_path" | grep -qE 'libggml|libllama|libmtmd'; then fail "the private libraries are offered to the system"; fi
echo "ok   the private libraries are not offered to the system"

scripts="$(rpm -qp --scripts "$rpm_path")"
if printf '%s\n' "$scripts" | grep -qE 'systemctl[^|;]*(enable|start|preset)'; then fail "a scriptlet enables or starts a service"; fi
if printf '%s\n' "$files" | grep -qE '/(system|user)-preset/'; then fail "the package ships a preset"; fi
echo "ok   nothing enables or starts a service"

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"; [ -n "${srv:-}" ] && kill "$srv" 2>/dev/null || true' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
want="$(rpm -qp --qf '%{VERSION}' "$rpm_path")"
port=$((20000 + RANDOM % 20000))
OLLAMA_HOST="127.0.0.1:$port" OLLAMA_MODELS="$scratch/models" "$scratch/usr/bin/ollama" serve > "$scratch/serve.log" 2>&1 &
srv=$!
up=""
for _ in $(seq 1 40); do
    sleep 0.5
    up="$(curl -s -m 2 "127.0.0.1:$port/api/version" || true)"
    [ -n "$up" ] && break
done
[ -n "$up" ] || { tail -5 "$scratch/serve.log" >&2; fail "the program did not start"; }
printf '%s' "$up" | grep -q "\"version\":\"$want\"" || fail "the program reports $up, not $want"
echo "ok   the unpacked program starts and reports version $want"
code="$(curl -s -m 20 -o "$scratch/msg.json" -w '%{http_code}' "127.0.0.1:$port/v1/messages" -H 'content-type: application/json' \
    -H 'anthropic-version: 2023-06-01' -d '{"model":"no-such-model","max_tokens":5,"messages":[{"role":"user","content":"hi"}]}')"
# an unknown model gets an Anthropic-shaped 404 ({"type":"error","error":{"type":"not_found_error"...}}); a MISSING route gets the plain text "404 page not found"
grep -q '"type":"error"' "$scratch/msg.json" || fail "/v1/messages did not answer in the Anthropic error shape (code $code): $(head -c 200 "$scratch/msg.json")"
grep -q "model 'no-such-model' not found" "$scratch/msg.json" || fail "the route did not name the unknown model: $(head -c 200 "$scratch/msg.json")"
echo "ok   /v1/messages exists (an unknown model gets the Anthropic error shape, code $code)"
echo "PASS: nisse-ollama"
