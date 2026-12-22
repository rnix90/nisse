#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# N-923b: the BUILT nisse-model-qwen3-vl package. Run in the Fedora build VM with nisse-ollama installed, after:
#   tools/rpm/mock-build.sh nisse-model-qwen3-vl
# Asserted: the files, the Apache-2.0 license text, no scriptlet, that every blob matches its own sha256 name, and that the installed copy of Ollama
# lists the model from the unpacked folder with no network (OLLAMA_MODELS pointed at it).
set -euo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }
RPMS=out/rpmbuild/RPMS
rpm_path="$(ls -v "$RPMS"/*/nisse-model-qwen3-vl-[0-9]*.rpm 2>/dev/null | tail -1 || true)"
[ -n "$rpm_path" ] || fail "RPM not found (run tools/rpm/mock-build.sh nisse-model-qwen3-vl)"
files="$(rpm -qlp "$rpm_path")"
m=/usr/share/nisse/models/manifests/registry.ollama.ai/library/qwen3-vl/2b-instruct
printf '%s\n' "$files" | grep -qxF "$m" || fail "no manifest at $m"
[ "$(printf '%s\n' "$files" | grep -c '/usr/share/nisse/models/blobs/sha256-')" -eq 5 ] || fail "not five blobs"
echo "ok   the manifest and five blobs are in the package"
[ "$(rpm -qp --qf '%{LICENSE}' "$rpm_path")" = "Apache-2.0" ] || fail "the license is not Apache-2.0"
printf '%s\n' "$files" | grep -q '^/usr/share/licenses/nisse-model-qwen3-vl/' || fail "no license file"
echo "ok   Apache-2.0, with its text in the package"
[ -z "$(rpm -qp --scripts "$rpm_path" | grep -v '^$' | head -1)" ] || fail "the package has a scriptlet"
echo "ok   no scriptlet"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"; [ -n "${srv:-}" ] && kill "$srv" 2>/dev/null || true' EXIT
rpm2cpio "$rpm_path" | (cd "$scratch" && cpio -idm --quiet 2>/dev/null)
for b in "$scratch"/usr/share/nisse/models/blobs/sha256-*; do
    h="$(basename "$b")"; h="${h#sha256-}"
    [ "$(sha256sum "$b" | cut -d' ' -f1)" = "$h" ] || fail "$(basename "$b") does not match its name"
done
echo "ok   every blob matches its own sha256"
command -v ollama >/dev/null || fail "ollama is not installed (install nisse-ollama first)"
port=$((20000 + RANDOM % 20000))
OLLAMA_HOST="127.0.0.1:$port" OLLAMA_MODELS="$scratch/usr/share/nisse/models" ollama serve > "$scratch/serve.log" 2>&1 &
srv=$!
for _ in $(seq 1 40); do sleep 0.5; curl -s -m 2 "127.0.0.1:$port/api/version" >/dev/null && break; done
tags="$(curl -s -m 10 "127.0.0.1:$port/api/tags")"
printf '%s' "$tags" | grep -q '"name":"qwen3-vl:2b-instruct"' || fail "Ollama does not list qwen3-vl:2b-instruct: $(printf '%s' "$tags" | head -c 300)"
echo "ok   the installed Ollama lists qwen3-vl:2b-instruct from the package's folder"
echo "PASS: nisse-model-qwen3-vl"
