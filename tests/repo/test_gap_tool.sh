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
# a mark in front of its case may go too; the case itself has to stay as it was
assert gap.rewritten(D + "-    todo_wine ok(x == 1);\n+    ok(x == 1);\n") == [] and gap.rewritten(D + "-    todo_wine_if(a(b)) ok(x == 1);\n+    ok(x == 1);\n") == []
assert gap.rewritten(D + "-    todo_wine ok(x == 1);\n+    ok(x == 2);\n") == ["dlls/x/tests/y.c"] and gap.rewritten(D + "-    ok(a);\n-    ok(a);\n+    ok(a);\n")
# the rows that are still open get names as short as can be, and never a name that hides a row that is right
W = ["A: x 1: 5", "A: x 2: 6", "B: 1", "B: 2", "C 1", "same", "D: a: 1", "D: ab: 1"]; G = ["A: x 1: 5", "A: x 2: 7", "B: 3", "C 1", "same", "D: a: 1", "D: ab: 2"]
N = gap.openrows(W, G); assert N == ["A: x 2", "B", "D: ab"], N
assert gap.without(W, N) == gap.without(G, N) == ["A: x 1: 5", "C 1", "same", "D: a: 1"] and gap.openrows(W, W) == []
# work on Wine's own marks: a mark may go or get a narrower condition, and nothing else in a test may change
A = "void f(void)\n{\n    todo_wine\n    ok(x == 1, \"got %d\\n\", x);\n    todo_wine_if(a(b) || c) {\n    ok(y, \"no\\n\");\n    }\n}\n"
assert gap.unmarked(A) == gap.unmarked(A.replace("    todo_wine\n", "")) == gap.unmarked(A.replace("todo_wine_if(a(b) || c) {\n", "").replace("    }\n", ""))
assert gap.unmarked(A) == gap.unmarked(A.replace("a(b) || c", "c"))
for b in (A.replace("x == 1", "x == 2"), A.replace("ok(y,", "if (0) ok(y,"), A.replace("    ok(y, \"no\\n\");\n", ""), A.replace("ok(y,", "ok(y || broken(1),")): assert gap.unmarked(A) != gap.unmarked(b), b
old = {"x.c: Test marked todo: a": 2, "x.c: Test marked todo: b": 1}
assert gap.fewer({"x.c: Test marked todo: a": 1, "x.c: Test marked todo: b": 1}, old) == []
assert gap.fewer({"x.c: Test marked todo: got other text": 2}, old) == []  # a case may fail with other words while work goes on
# a marked case can also go away because the test stopped before it: the number of cases that ran must not drop
assert gap.ran("0020:x: 120 tests executed (3 marked as todo, 0 as flaky, 0 failures), 0 skipped.\n0024:x: 4 tests executed (0 marked as todo, 0 as flaky, 0 failures), 0 skipped.") == 124
assert gap.shorter(124, 124) == [] == gap.shorter(122, 124) == gap.shorter(500, 124) and gap.shorter(100, 124) and gap.shorter(0, 124)
assert gap.fewer(old, old) and gap.fewer({"x.c: Test marked todo: c": 4}, old) and gap.fewer(None, old)
c = oracle.config("X")
for w in ("<Networking>Disable<", "<ClipboardRedirection>Disable<", "<AudioInput>Disable<", "<VideoInput>Disable<"): assert w in c, w
assert c.count("<HostFolder>") == 1
# A Sandbox that went away is started again, and the jobs it had are asked once more; one that is only busy is left alone.
import tempfile, threading, time
oracle.SHARE = tempfile.mkdtemp(dir=os.path.dirname(os.path.abspath(__file__))); oracle.QUIET = 1
there = lambda *n: os.path.join(oracle.SHARE, *n)
started, stop = [], threading.Event()
def inside():
    k = 0
    while not stop.is_set():
        k += 1; open(there("beat.txt"), "w").write(str(k))
        for f in os.listdir(oracle.SHARE):
            if f.endswith(".go"):
                os.remove(there(f)); open(there(f[:-3] + ".out"), "wb").write(b"hello\r\n"); open(there(f[:-3] + ".done"), "w").write("0")
        time.sleep(0.1)
def start(wait=180): started.append(1); threading.Thread(target=inside, daemon=True).start(); return True
oracle.start, oracle.gone = start, lambda: True
def taken():  # the old Sandbox takes the job and dies with it
    while not any(f.endswith(".go") for f in os.listdir(oracle.SHARE)): time.sleep(0.05)
    for f in os.listdir(oracle.SHARE):
        if f.endswith(".go"): os.remove(there(f))
threading.Thread(target=taken, daemon=True).start()
assert oracle.run({"a": b"x"}, 15) == {"a": ("0", b"hello\n")} and started == [1]
assert oracle.run({"b": b"x"}, 15) == {"b": ("0", b"hello\n")} and started == [1]
stop.set(); time.sleep(0.3); oracle.gone = lambda: False
assert oracle.run({"c": b"x"}, 3) == {} and started == [1]
stop.clear(); open(there("start.lock"), "w").close()  # another worker is starting it
threading.Thread(target=taken, daemon=True).start(); threading.Timer(3, start).start()
assert oracle.run({"d": b"x"}, 15) == {"d": ("0", b"hello\n")}; stop.set(); os.remove(there("start.lock"))
assert not [f for f in os.listdir(oracle.SHARE) if f.endswith((".go", ".exe", ".lock"))]
PY
"$PY" "$T/t.py"
echo "PASS: gap tool"
