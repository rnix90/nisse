#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# compare.py WINDOWS OURS [NOT-THERE]: what numbers.exe says about nisse's toolkit beside what it says about Windows' own; the last list is filled with the classes we lack altogether.
import sys, collections


def read(path):
    out = {}
    for l in open(path, encoding="utf-8", errors="replace"):
        f = l.split()
        if len(f) == 3 and f[2] in ("yes", "no", "nobody"): out[f[0], f[1]] = f[2]
    return out


def compare(win, our):
    classes = {c for c, _ in win}; here = {c for (c, _), v in our.items() if v == "yes"}; same = 0; no = []; not_made = collections.OrderedDict(); gone = collections.OrderedDict(); more = []
    for k, w in win.items():
        o = our.get(k, "nobody"); c = k[0]
        if w == o or w != "yes" and o != "yes": same += 1
        elif w == "yes" and o == "no": no.append(k)
        elif w == "yes": (not_made if c in here else gone).setdefault(c, []).append(k[1])
        else: more.append(k)
    return same, no, not_made, gone, more


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]:
        w = {("A", "IA"): "yes", ("A", "IB"): "yes", ("B", "IB"): "yes", ("B", "IS"): "yes", ("C", "IC"): "yes", ("D", "ID"): "nobody"}
        assert compare(w, {("A", "IA"): "yes", ("A", "IB"): "no", ("B", "IB"): "nobody", ("B", "IS"): "yes", ("D", "ID"): "yes"}) == (2, [("A", "IB")], {"B": ["IB"]}, {"C": ["IC"]}, [("D", "ID")]); print("PASS"); sys.exit()
    same, no, not_made, gone, more = compare(read(sys.argv[1]), read(sys.argv[2]))
    print(f"same {same}, interface missing {len(no)}, not made {len(not_made)} classes, class not there {len(gone)}, more than Windows {len(more)}")
    print("interface missing:", " ".join(f"{c}:{i}" for c, i in no)); print("not made:", " ".join(not_made)); print("more:", " ".join(f"{c}:{i}" for c, i in more))
    if len(sys.argv) > 3: open(sys.argv[3], "w", newline="").write("\n".join(gone) + "\n")
