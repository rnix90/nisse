#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# numbers.py TABLE > LIST: for tests/numbers.cpp, out of describe.exe --ids: each class of Windows.UI.Xaml with the interfaces that are its own. "CLASS s|i INTERFACE NUMBER"; s: asked of the
# class itself (its statics and makers), i: asked of an object of it.
import re, sys

rows = [l.split(" ", 2)[:2] for l in open(sys.argv[1], encoding="utf-8") if l.startswith("Windows.UI.Xaml.")]
all_ = {n for n, _ in rows}
for n, number in rows:
    ns, short = n.rsplit(".", 1); m = re.fullmatch(r"I(\w+?)(Statics|Factory|Overrides|Protected)?(\d*)(WithFlyout)?", short)
    if not short.startswith("I") or not short[1].isupper() or not m: continue
    name = m[1] + m[3] if not m[2] and f"{ns}.I{m[1]}" not in all_ else m[1]; print(f"{ns}.{name}", "s" if m[2] in ("Statics", "Factory") else "i", short, number)
