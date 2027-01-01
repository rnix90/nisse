#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# register.py FACTORIES.g.cpp CLASSES.g.h PATH > FILE.reg: tells Wine which classes are in the toolkit's library (N-927t). PATH is where the library is for Windows programs.
import re, sys


def entries(text): return sorted(set(re.findall(r'^\s*ACTIVATION_FACTORY_ENTRY\(XSTRING_PTR_STORAGE\(L"([\w.]+)"\)', text, re.M)))


def controls(text): return re.findall(r'^CLASS\(L"([\w.]+)"', text, re.M)     # controls/make.py writes classes.g.h


OTHERS = ["Windows.UI.ColorHelper", "Windows.UI.Colors", "Windows.UI.Text.FontWeights"]    # compat/content/colors.cpp


def reg(classes, path):
    path = path.replace("\\", "\\\\"); out = ["Windows Registry Editor Version 5.00", ""]
    for c in classes: out += [f"[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\WindowsRuntime\\ActivatableClassId\\{c}]", f'"DllPath"="{path}"', ""]
    return "\r\n".join(out)


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]:
        t = '    ACTIVATION_FACTORY_ENTRY(XSTRING_PTR_STORAGE(L"W.B"), &D::B)\n ACTIVATION_FACTORY_ENTRY(XSTRING_PTR_STORAGE(L"W.A"), &D::A)\n'
        assert entries(t) == ["W.A", "W.B"] and '\\W.A]\r\n"DllPath"="C:\\\\x.dll"\r\n' in reg(entries(t), "C:\\x.dll") and controls('// x\nCLASS(L"W.C", make)\n') == ["W.C"]; print("PASS")
    else: sys.stdout.buffer.write(reg(sorted(entries(open(sys.argv[1], encoding="utf-8-sig").read()) + OTHERS + controls(open(sys.argv[2]).read())), sys.argv[3]).encode("ascii"))
