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
assert gap.foreign(b"a\nJos\xc3\xa9\nb", b"Jos\xc3\xa9\r\n") == [] and gap.foreign(b"caf\xc3\xa9", b"x")
assert gap.skips(["Foo", "a b"]) == "GAP_LEFT=',Foo,a b,'" and gap.skips(()) == "GAP_LEFT=',,'"
assert gap.without(["Foo: 1", "  Foo(2): 1", "Foo2: 1", "Bar: Foo"], ["Foo"]) == ["Foo2: 1", "Bar: Foo"]
D = "diff --git a/dlls/x/tests/y.c b/dlls/x/tests/y.c\n--- a/dlls/x/tests/y.c\n+++ b/dlls/x/tests/y.c\n@@ -1,3 +1,3 @@\n"
assert gap.rewritten(D + "-    todo_wine\n+    ok(1);\n") == [] and gap.rewritten(D + "-    todo_wine_if(a)\n") == []
assert gap.rewritten(D + "-    ok(x);\n+    ok(1);\n") == ["dlls/x/tests/y.c"]
assert gap.rewritten(D + "+    ok(1);\ndiff --git a/dlls/x/x.c b/dlls/x/x.c\n--- a/dlls/x/x.c\n+++ b/dlls/x/x.c\n@@ -1 +0 @@\n-old\n") == []
c = oracle.config("X")
for w in ("<Networking>Disable<", "<ClipboardRedirection>Disable<", "<AudioInput>Disable<", "<VideoInput>Disable<"): assert w in c, w
assert c.count("<HostFolder>") == 1
PY
"$PY" "$T/t.py"
echo "PASS: gap tool"
