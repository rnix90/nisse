#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The gates of the bulk gap fill (N-927u), as far as they can be tried without the build VM and without Windows.
set -euo pipefail
cd "$(dirname "$0")/../.."
PY=$(command -v python3 || command -v python)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cat > "$T/t.py" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(os.getcwd(), "tools/wine/gaps"))
import gap, oracle
for p in ("dlls/ntdll/heap.c", "server/window.c", "dlls/rpcrt4/ndr_stubless.c", "dlls/slc/slc.c", "tools/winegcc/utils.c", "include/wine/server.h"):
    assert gap.KEPT.match(p), p
for p in ("dlls/iphlpapi/iphlpapi_main.c", "dlls/ntdsapi/ntdsapi.c", "include/iphlpapi.h"):
    assert not gap.KEPT.match(p), p
for p in ("/etc/passwd", "../x", "dlls/../../x", "~/x", "a b", "a;b"):
    try: gap.path(p)
    except SystemExit: continue
    raise AssertionError(p)
old = {"units": ["a", "b"], "fails": {gap.plain("a.c:12: Test failed: got 0x1f"): 1}}
assert gap.worse((["a", "b"], ["a.c:99: Test failed: got 0x2f"]), old) == []
assert gap.worse((["a", "b"], ["a.c:99: Test failed: got 0x2f"] * 2), old)
assert gap.worse((["a"], []), old) == ["b: did not run"]
assert gap.worse(None, old)
c = oracle.config("X")
for w in ("<Networking>Disable<", "<ClipboardRedirection>Disable<", "<AudioInput>Disable<", "<VideoInput>Disable<"): assert w in c, w
assert c.count("<HostFolder>") == 1
PY
"$PY" "$T/t.py"
echo "PASS: gap tool"
