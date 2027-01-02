# SPDX-License-Identifier: GPL-2.0-or-later
"""The tool of a gap worker (N-927u). N is the number of your lane, T the name of your task.

  gap.py sh N 'CMD'            run CMD in your lane; it starts in Wine's source folder. Only the lane can be written, there is no network
  gap.py get N PATH [A B]      print a source file, or its lines A to B
  gap.py put N PATH < FILE     write a whole new source file
  gap.py swap N PATH OLD NEW   in PATH replace the text in the file OLD, which must occur exactly once, with the text in the file NEW
  gap.py ask T [-lLIB ...]     build work/T/T.c for 64 and 32 bits and show what real Windows answers (in the Sandbox)
  gap.py freeze N T [-lLIB...] the test is ready: ask Windows twice, see that today's Wine answers otherwise, and fix the test for good
                               (T_b is the second test of a task, made after the patch: it has to show a fault that is still there)
  gap.py try N T [NAME...]     run the fixed test on your lane's Wine and compare it with Windows, without the lines of functions NAME
  gap.py rest N T              the names of the rows that still differ, for try and check, and how many rows are left to compare
  gap.py build N DLL...        build these DLLs for 64 and 32 bits (names as the folders in dlls/), and those made from the same sources
  gap.py check N T SEAL [NAME...]  everything a patch must pass; NAME: functions of the group that are left out on purpose
  gap.py todo N DLL UNIT       the cases that Wine's own test UNIT of a DLL marks as known faults (todo_wine), as your lane's Wine answers now
  gap.py todocheck N DLL UNIT [T SEAL [NAME...]]  everything a patch for such marks must pass, with the fixed table T; NAME: rows of it that stay wrong
"""
import base64, difflib, hashlib, json, os, re, subprocess, sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import oracle
WORK = os.environ.get("GAP_WORK", r"D:\nisse-build-vm\gap\work")
FROZEN = os.path.join(os.path.dirname(WORK), "frozen"); BASE = os.path.join(os.path.dirname(WORK), "baseline")
KEPT = re.compile(r"^(dlls/(ntdll|win32u|rpcrt4|crypt32|cryptui|cryptnet|wintrust|bcrypt|bcryptprimitives|ncrypt|secur32|sspicli|msv1_0|kerberos|credui|cryptdll|dpapi|slc|slwga|sppc|lsasrv|rsaenh|dssenh|netlogon)(/|$)|server/|tools/|configure|include/wine/|loader/|libs/)")
SSH = ["ssh", "-i", os.path.join(os.path.expanduser("~"), ".ssh", "nisse_build"), "-p", "2222", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=accept-new", "-o", "LogLevel=ERROR",
       "-o", "UserKnownHostsFile=" + os.path.join(os.path.expanduser("~"), ".ssh", "known_hosts_nisse"), "builder@127.0.0.1"]
BITS = {"64": "x86_64-w64-mingw32", "32": "i686-w64-mingw32"}


def ssh(cmd, data=b"", limit=600):
    p = subprocess.run([*SSH, f"timeout {limit} bash -c {quote(cmd)}"], input=data, capture_output=True, timeout=limit + 30)
    return p.returncode, p.stdout, p.stderr.decode("utf-8", "replace")


def quote(s): return "'" + s.replace("'", "'\\''") + "'"
def text(b): return b.decode("utf-8", "replace").replace("\r", "")
def digest(b): return hashlib.sha256(b).hexdigest()
def read(p):
    with open(p, "rb") as f: return f.read()
def write(p, b):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f: f.write(b)
def name(t): return t if re.fullmatch(r"[a-z0-9_]+", t) else sys.exit("a task name has only a-z, 0-9 and _")
def lane(n, cmd, limit=600, data=b""):
    rc, out, err = ssh(f"bash ~/gaps/lanes.sh in {int(n)} {quote(cmd)}", data, limit); return rc, text(out) + err


def path(p):
    if p.startswith(("/", "~")) or ".." in p or not re.fullmatch(r"[\w./+-]+", p): sys.exit("a path inside Wine's source folder, please")
    return p


def fetch(n, p):
    rc, out, err = ssh(f"cat ~/gaps/lane{int(n)}/tree/wine/{path(p)}")
    return out if rc == 0 else sys.exit(err)


def store(n, p, b):
    if KEPT.match(path(p)): sys.exit(f"{p} is kept from bulk work")
    bad = foreign(b, ssh(f"cat ~/gaps/lane{int(n)}/tree/wine/{p} 2>/dev/null")[1])
    if bad: sys.exit("ASCII only: " + repr(bad[0][:80]))
    f = f"~/gaps/lane{int(n)}/tree/wine/{p}"; rc, _, err = ssh(f"mkdir -p $(dirname {f}) && cat > {f}", b.replace(b"\r\n", b"\n")); print(err or "written"); return rc


def foreign(new, old):
    """Lines that are not ASCII and were not in the file before; names of authors stay as they are."""
    had = set(old.replace(b"\r\n", b"\n").split(b"\n")); return [l for l in new.replace(b"\r\n", b"\n").split(b"\n") if not l.isascii() and l not in had]


def without(lines, left):
    """Lines of an answer without those of functions that were left out on purpose; a line starts with the name of its function."""
    return [l for l in lines if not any(re.match(re.escape(f) + r"(?![A-Za-z0-9_])", l.strip()) for f in left)]


def openrows(want, got):
    """Names for the lines that differ, each as short as it can be without also hiding a line that is right."""
    want, got = ([l.strip() for l in x] for x in (want, got)); same, other = [], []
    for op, i, j, k, m in difflib.SequenceMatcher(None, want, got, False).get_opcodes(): (same if op == "equal" else other).extend(want[i:j] + ([] if op == "equal" else got[k:m]))
    names = []
    for l in other:
        if not without([l], names): continue
        cuts = [l[:m.start()] for m in re.finditer(r"(?<=[A-Za-z0-9_])(?![A-Za-z0-9_])", l)] + [l]
        names.append(next((c for c in cuts if len(without(same, [c])) == len(same)), l))
    return names


def rest(n, t):
    d = os.path.join(FROZEN, t); got = wine(n, t, {b: base64.b64decode(read(os.path.join(d, b + ".exe.b64"))) for b in BITS}); names = []
    for b in BITS:
        want = text(read(os.path.join(d, b + ".win"))).splitlines(); mine = got[b][1].splitlines()
        if got[b][0] != "0": print(f"[{b} bits] ended with {got[b][0]}"); return 1
        names += openrows(without(want, names), without(mine, names))
    for b in BITS:
        want = text(read(os.path.join(d, b + ".win"))).splitlines(); keep = without(want, names)
        print(f"# {b} bits: {len(keep)} of {len(want)} rows are compared" + ("" if keep == without(got[b][1].splitlines(), names) else "; STILL DIFFERENT"))
    print("\n".join(names)); return 0


def skips(left):
    """The functions left out, for the test itself: a stub that was left alone ends the whole program, so a test does not call them."""
    return "GAP_LEFT=" + quote("," + ",".join(left) + ",")


def swap(n, p, old, new):
    a, b, c = fetch(n, p), read(old).replace(b"\r\n", b"\n"), read(new).replace(b"\r\n", b"\n")
    if a.count(b) != 1 and a.count(b.rstrip(b"\n")) == 1: b, c = b.rstrip(b"\n"), c.rstrip(b"\n")
    if not b.strip() or a.count(b) != 1: print(f"OLD occurs {a.count(b) if b else 0} times in {p}, it has to be once"); return 1
    return store(n, p, a.replace(b, c))


def programs(t, src, libs):
    """Build the test in the VM, never here: a test program must not run on this computer."""
    bad = [l for l in libs if not re.fullmatch(r"-l[\w.+-]+", l)]
    if bad: sys.exit(f"only -lLIB here, not {bad}")
    out = {}
    for bits, tool in BITS.items():
        d = f"~/gaps/exe/{t}"
        rc, _, err = ssh(f"mkdir -p {d} && cat > {d}/{t}.c && {tool}-gcc -O1 -static -Wall -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -o {d}/{bits}.exe {d}/{t}.c {' '.join(libs)}", src)
        if err.strip(): print(f"[{bits} bits] {err[-2500:]}")
        if rc: return None
        out[bits] = ssh(f"cat {d}/{bits}.exe")[1]
    return out


def windows(t, exes):
    got = oracle.run({f"{t}_{b}": e for b, e in exes.items()}); ans = {}
    for b in exes:
        if f"{t}_{b}" not in got: print(f"Windows gave no answer for {b} bits"); return None
        code, out = got[f"{t}_{b}"]
        if code != "0" or not out.strip(): print(text(out)[:3000]); print(f"[{b} bits] ended with {code} on Windows; a test ends with 0 and prints something"); return None
        ans[b] = text(out)
    return ans


def show(ans):
    print(ans["64"][:9000]); d = list(difflib.unified_diff(ans["64"].splitlines(), ans["32"].splitlines(), "64 bits", "32 bits", lineterm="", n=0))
    print("\n".join(d)[:3000] if d else "(32 bits: the same)")


def ask(t, libs):
    if os.path.exists(os.path.join(FROZEN, t)): print("this test is fixed for good; it can no longer change"); return 1
    exes = programs(t, read(os.path.join(WORK, t, t + ".c")).replace(b"\r\n", b"\n"), libs); ans = exes and windows(t, exes)
    if ans: show(ans)
    return 0 if ans else 1


def wine(n, t, exes, left=()):
    """What the Wine of a lane answers, for both sizes: bits -> (exit code, output)."""
    out = {}
    for b, e in exes.items():
        rc, o, err = ssh(f"cat > ~/gaps/lane{int(n)}/{t}_{b}.exe", e)
        o = lane(n, f"mkdir -p ../../run && cd ../../run && {skips(left)} timeout 60 $WINE ../{t}_{b}.exe 2>/dev/null; echo \"exit=$?\"", 150)[1]
        o, _, code = o.rpartition("exit="); out[b] = (code.strip(), o)
    return out


def compare(n, t, left=()):
    d = os.path.join(FROZEN, t); exes = {b: read(os.path.join(d, b + ".exe.b64")) for b in BITS}
    got = wine(n, t, {b: base64.b64decode(e) for b, e in exes.items()}, left); bad = 0
    for b in BITS:
        code, out = got[b]; diff = list(difflib.unified_diff(without(text(read(os.path.join(d, b + ".win"))).splitlines(), left), without(out.splitlines(), left), "Windows", "Wine", lineterm="", n=1))
        if code != "0" or diff:
            bad = 1; print(f"[{b} bits] ended with {code}"); print("\n".join(diff)[:5000])
    if not bad: print("SAME AS WINDOWS, 64 and 32 bits" + (", without " + ", ".join(left) if left else ""))
    return bad


def freeze(n, t, libs):
    d = os.path.join(FROZEN, t)
    if os.path.exists(d): print("this test is fixed already"); return 1
    if changed(n)[0] and not t.endswith("_b"): print("the lane has changes; a test is fixed before the work starts"); return 1
    src = read(os.path.join(WORK, t, t + ".c")).replace(b"\r\n", b"\n")
    if not src.isascii() or b"SPDX-License-Identifier: LGPL-2.1-or-later" not in src: print("the test needs the line /* SPDX-License-Identifier: LGPL-2.1-or-later */ and only ASCII"); return 1
    exes = programs(t, src, libs); one = exes and windows(t, exes); two = one and windows(t, exes)
    if not two: return 1
    if one != two: print("two runs on Windows differ; print only what is always the same:"); print("\n".join(difflib.unified_diff((one["64"] + one["32"]).splitlines(), (two["64"] + two["32"]).splitlines(), lineterm="", n=0))[:3000]); return 1
    if all(wine(n, t, exes)[b] == ("0", one[b]) for b in BITS): print("this lane's Wine gives the same answers as Windows already; a test that is fixed has to show something that is missing or wrong"); return 1
    write(os.path.join(d, t + ".c"), src); write(os.path.join(d, "libs"), " ".join(libs).encode())
    for b in BITS: write(os.path.join(d, b + ".win"), one[b].encode()); write(os.path.join(d, b + ".exe.b64"), base64.b64encode(exes[b]))
    print(f"fixed; seal {seal(t)}"); return 0


def seal(t):
    d = os.path.join(FROZEN, t); return digest(b"".join(digest(read(os.path.join(d, f))).encode() for f in sorted(os.listdir(d))))[:16]


def changed(n):
    rc, diff = lane(n, "git add -AN . && git diff start")
    if rc: sys.exit(f"git did not answer, is another command at work in this lane?\n{diff[-400:]}")
    return sorted(set(re.findall(r"^(?:\+\+\+ b|--- a)/(.*)$", diff, re.M))), diff


def build(n, dlls):
    t = " ".join(f"dlls/{d}/all" for d in dlls if re.fullmatch(r"[\w.-]+", d))
    if t:  # a library made from the sources of another one (comctl32_v6, ucrtbase) has to follow it
        for l in lane(n, "grep '^PARENTSRC' dlls/*/Makefile.in")[1].splitlines():
            m = re.match(r"dlls/([^/]+)/Makefile.in:PARENTSRC\s*=\s*\.\./(\S+)$", l)
            if m and m[2] in dlls and m[1] not in dlls: t += f" dlls/{m[1]}/all"
    rc, out = lane(n, f"cd ../../tree-build && make -s -j3 {t} 2>&1 | grep -vE '^config.status|^$|^checking' | tail -40; exit ${{PIPESTATUS[0]}}", 900)
    print(out.strip() or "built"); return rc


def tests(n, dll):
    """Wine's own tests of a DLL in a lane: (units that ran, lines of failures). None when they cannot be built or the run was cut off."""
    s = f"""[ -d dlls/{dll}/tests ] || {{ echo ALL-DONE; exit 0; }}; cd ../../tests-build && make -s -j3 dlls/{dll}/tests/all >/tmp/m.log 2>&1 || {{ grep -E 'error|\\*\\*\\*' /tmp/m.log | head -5; exit 1; }}
cd dlls/{dll}/tests; e=$(ls x86_64-windows/*_test.exe | head -1)
for t in $($WINE $e --list 2>/dev/null </dev/null | tr -d '\\r' | sed 1d); do timeout -k 5 60 $WINE $e $t </dev/null >/tmp/o 2>&1; r=$?; tr -d '\\r' </tmp/o | grep -aE 'Test failed|Test succeeded inside|unhandled exception' | sed 's/^[0-9a-f]*://'; [ $r = 124 ] && echo "$t: no end in 60 s"; c=; [ $r = 124 ] || grep -aq 'tests executed' /tmp/o || c=" crashed"; echo "UNIT $t $r$c"; done; echo ALL-DONE"""
    out = [l for l in lane(n, s, 1700)[1].splitlines() if l.strip()]
    got = sorted_out(out)
    if got is None: print("\n".join(out[-6:]))
    return got


def sorted_out(out):
    """(units that ran, lines of failures) of a run; a unit that did not print how many cases it ran has crashed, whatever else it printed."""
    if not out or out[-1] != "ALL-DONE": return None
    units, fails = [], []
    for l in out[:-1]:
        if not l.startswith("UNIT "): fails.append(l); continue
        name, code, *crash = l[5:].split(); units.append(name)
        if crash: fails.append(f"{name}: ended with {code} before its end")
    return units, fails


def plain(l): return re.sub(r":\d+:", ":", re.sub(r"0x[0-9a-fA-F]+|\b[0-9a-fA-F]{6,}\b|\d+", "#", l))


def worse(now, old):
    """What a run has that the runs before the change did not have."""
    if now is None: return ["its tests do not build or did not end"]
    return [f"{u}: did not run" for u in old["units"] if u not in now[0]] + list(Counter(map(plain, now[1])) - Counter(old["fails"]))


def rewritten(diff):
    """Files of Wine's own tests that lose lines. Taking away a todo_wine is fine: the case works now, and a failure would show."""
    side = lambda body, c: Counter(x for l in body.splitlines() if l.startswith(c) and (x := unmarked(l[1:])))
    return [f for f, body in re.findall(r"^\+\+\+ b/(\S*/tests/\S*)\n(.*?)(?=^diff --git|\Z)", diff, re.M | re.S) if side(body, "-") - side(body, "+")]


def unmarked(src):
    """A test without its marks of known faults (todo_wine), braces and spaces: what has to stay the same when marks are taken away."""
    out, i = "", 0
    for m in re.finditer(r"\btodo_wine(_if\s*\()?", src):
        if m.start() < i: continue
        out += src[i:m.start()]; i = m.end(); deep = 1 if m.group(1) else 0
        while deep and i < len(src): deep += {"(": 1, ")": -1}.get(src[i], 0); i += 1
    return re.sub(r"[\s{}]+", "", out + src[i:])


def altered(old, new):
    """What a test says otherwise when its marks are left out: (what may not change, flags of a table that were switched off: a person reads those)."""
    a, b = (re.findall(r"\w+|\S", re.sub(r"\btodo_wine(_if\s*\((?:[^()]|\([^()]*\))*\))?", "", x)) for x in (old, new)); bad, flags = [], []
    if unmarked(old) == unmarked(new): return [], []
    for op, i, j, k, m in difflib.SequenceMatcher(None, a, b, False).get_opcodes():
        if op == "equal": continue
        x, y = a[i:j], b[k:m]; off = {"TRUE": "FALSE", "1": "0"}
        begin = max((q + 1 for q in range(i) if a[q] == ";"), default=0); check = "ok(" in "".join(a[begin:j])
        fine = (len(x) == len(y) and not check and all(off.get(v) == w for v, w in zip(x, y))) or (not y and any("TODO" in v.upper() for v in x) and all("TODO" in v.upper() or v == "|" for v in x))
        if len(x) == len(y) == 1 and i > 1 and a[i - 1] == "(" and a[i - 2].endswith("_todo") and re.fullmatch("0x[0-9a-f]+ 0x[0-9a-f]+", x[0] + " " + y[0]):
            fine = int(y[0], 16) & ~int(x[0], 16) == 0   # a mask of known faults that loses bits
        if not fine and set(x + y) <= {"{", "}"}: continue
        (flags if fine else bad).append(" ".join(x) + " -> " + " ".join(y))
    return bad, flags


def todos(n, dll, unit):
    """The marked cases that still fail, as they are printed, and how many cases ran. None when the test is not built or has no end."""
    if not re.fullmatch(r"[\w.-]+ [\w-]+", f"{dll} {unit}"): sys.exit("DLL and UNIT are names")
    out = lane(n, f"""cd ../../tests-build && make -s -j3 dlls/{dll}/tests/all >/tmp/m.log 2>&1 || {{ grep -E 'error|\\*\\*\\*' /tmp/m.log | head -5; exit 1; }}
cd dlls/{dll}/tests; e=$(ls x86_64-windows/*_test.exe | head -1); timeout -k 5 90 $WINE $e {unit} </dev/null >/tmp/o 2>&1; r=$?; tr -d '\\r' </tmp/o | grep -aE 'Test marked todo|tests executed' | sed 's/^[0-9a-f]*://'; [ $r = 124 ] || echo ALL-DONE""", 900)[1].splitlines()
    if not out or out[-1] != "ALL-DONE": print("\n".join(out[-6:])); return None, 0
    count = ran("\n".join(":" + l for l in out))
    if not count: print(f"{unit} crashed or has no cases"); return None, 0
    return [l for l in out[:-1] if "Test marked todo" in l], count


def ran(out): return sum(int(x) for x in re.findall(r": (\d+) tests executed", out))


def shorter(now, old):
    """A marked case must not go away because the test stops before it. Loops that wait give a few cases more or less."""
    return [f"only {now} cases of the test ran, {old} at the start"] if now < old * 0.98 else []


def fewer(now, old):
    """Why the marked cases that are left do not show progress; empty when they do."""
    if now is None: return ["the test does not build or did not end"]
    return [] if sum(now.values()) < sum(old.values()) else ["not one marked case fewer than at the start"]


def todocheck(n, dll, unit, t=None, want=None, *left):
    bad = []; flags = []; files, diff = changed(n); key = os.path.join(BASE, f"{dll}.{unit}.todo.json")
    if not os.path.exists(key): sys.exit("no starting measurement of these marks")
    bad += [f"{f} is kept from bulk work" for f in files if KEPT.match(f)]
    bad += [f"not ASCII: {l[:80]}" for l in diff.splitlines() if l.startswith("+") and not l.isascii()][:5]
    for f in (f for f in files if "/tests/" in f):
        rc, old = lane(n, f"git show start:{path(f)}"); now = text(fetch(n, f))
        no, off = altered(old, now); flags += off
        if rc or no: bad.append(f"{f}: in a test only marks (todo_wine) may go, not: " + "; ".join(no[:4]))
    dlls = sorted({m.group(1) for f in files if (m := re.match(r"dlls/([^/]+)/(?!tests/)", f))})
    if not dlls: bad.append("no library was changed")
    elif build(n, dlls): bad.append("it does not build")
    else:
        marks, count = todos(n, dll, unit); bad += fewer(None if marks is None else Counter(map(plain, marks)), json.loads(read(key)))
        if marks is not None and os.path.exists(key[:-9] + "ran"): bad += shorter(count, int(read(key[:-9] + "ran")))
        for d in sorted({*dlls, dll}):
            k = os.path.join(BASE, d + ".json")
            if not os.path.exists(k): bad.append(f"no starting measurement for {d}; say so in your report"); continue
            w = worse(tests(n, d), json.loads(read(k)))
            if w: bad.append(f"new failures in the tests of {d} (a case that works now has to lose its mark): " + "; ".join(w[:6]))
        if marks is not None: print(f"{len(marks)} marked cases are left, {sum(json.loads(read(key)).values())} at the start")
        if t and seal(t) != want: bad.append("the fixed table is not the one that was sealed")
        elif t and compare(n, t, left): bad.append("the table: answers differ from Windows in rows that are not named as left")
    if flags: print("flags switched off in tables of the test, each needs a case that works now: " + "; ".join(flags[:20]))
    print("\n".join("NOT YET: " + b for b in bad) if bad else "PASSED"); return 1 if bad else 0


def todobase(n, dll, units):
    if changed(n)[0]: sys.exit("a starting measurement needs a clean lane")
    for u in units:
        (a, i), (b, j) = todos(n, dll, u), todos(n, dll, u)
        if a is None or b is None: print(dll, u, "NO MEASUREMENT", flush=True); continue
        x, y = Counter(map(plain, a)), Counter(map(plain, b)); write(os.path.join(BASE, f"{dll}.{u}.todo.json"), json.dumps(x | y).encode()); write(os.path.join(BASE, f"{dll}.{u}.ran"), str(min(i, j)).encode())
        print(dll, u, sum(x.values()), "marked cases" + ("" if x == y else ", not the same in two runs"), flush=True)


def check(n, t, want=None, *left):
    bad = []; files, diff = changed(n)
    if want and seal(t) != want: bad.append("the fixed test is not the one that was sealed")
    if not files: bad.append("nothing was changed")
    bad += [f"{f} is kept from bulk work" for f in files if KEPT.match(f)]
    bad += [f"not ASCII: {l[:80]}" for l in diff.splitlines() if l.startswith("+") and not l.isascii()][:5]
    bad += [f"{f}: a change in Wine's own tests is allowed only as an addition" for f in rewritten(diff)]
    dlls = sorted({m.group(1) for f in files if (m := re.match(r"dlls/([^/]+)/", f))})
    if files and not dlls: bad.append("no library was changed, only " + ", ".join(files[:4]))
    elif dlls and build(n, dlls): bad.append("it does not build")
    elif dlls:
        if compare(n, t, left): bad.append("answers differ from Windows")
        for d in dlls:
            key = os.path.join(BASE, d + ".json")
            if not os.path.exists(key): bad.append(f"no starting measurement for {d}; say so in your report"); continue
            w = worse(tests(n, d), json.loads(read(key)))
            if w: bad.append(f"new failures in the tests of {d}: " + "; ".join(w[:6]))
    print("\n".join("NOT YET: " + b for b in bad) if bad else "PASSED"); return 1 if bad else 0


def baseline(n, dlls):
    if changed(n)[0]: sys.exit("a starting measurement needs a clean lane")
    for d in dlls:
        a, b = tests(n, d), tests(n, d)  # twice: what fails only sometimes belongs to it too
        if a is None or b is None: print(d, "NO MEASUREMENT", flush=True); continue
        x, y = Counter(map(plain, a[1])), Counter(map(plain, b[1])); m = x | y
        write(os.path.join(BASE, d + ".json"), json.dumps({"units": [u for u in a[0] if u in b[0]], "fails": m}).encode()); print(d, len(a[0]), "units,", sum(m.values()), "failing", flush=True)


def main(a):
    if len(a) < 2: sys.exit(__doc__)
    c, a = a[0], a[1:]
    if c == "sh": rc, out = lane(a[0], a[1]); print(out if len(out) < 28000 else out[:28000] + "\n[cut: ask for less]"); return rc
    if c == "get": l = text(fetch(a[0], a[1])).split("\n"); i, j = (int(a[2]), int(a[3])) if a[3:] else (1, len(l)); print("\n".join(l[i - 1:j])); return 0
    if c == "put": return store(a[0], a[1], sys.stdin.buffer.read())
    if c == "swap": return swap(*a[:4])
    if c == "ask": return ask(name(a[0]), a[1:])
    if c == "freeze": return freeze(a[0], name(a[1]), a[2:])
    if c == "try": return compare(a[0], name(a[1]), a[2:])
    if c == "rest": return rest(a[0], name(a[1]))
    if c == "build": return build(a[0], a[1:])
    if c == "check": return check(a[0], name(a[1]), *a[2:])
    if c == "todo": l = todos(a[0], a[1], a[2])[0]; print("no measurement" if l is None else "\n".join(l)[:28000] or "none"); return l is None
    if c == "todocheck": return todocheck(a[0], a[1], a[2], *a[3:])
    if c == "todobase": todobase(a[0], a[1], a[2:]); return 0
    if c == "baseline": baseline(a[0], a[1:]); return 0
    sys.exit(__doc__)


if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
