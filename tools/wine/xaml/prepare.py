#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# prepare.py: get the renamed core of WinUI ready for a compiler on Linux (N-927t, step 2).
#   prepare.py WORK WINE-SOURCE WINE-BUILD LLVM-MINGW
# WORK holds win (rename.py's copy), gen (the toolkit's headers out of widl), compat and wil. This writes WORK/winc (headers), fixes the letter case of the paths in the CMake files, because
# Windows does not care and Linux does, and writes WORK/vfs2.yaml, with which clang does not care either.
import json, os, re, shutil, sys

# headers whose content lies in the toolkit's one big header
TOOLKIT = """windows.ui.xaml.private windows.ui.xaml.phone windows.ui.dispatching windows.ui.composition.experimental windows.ui.xaml.controls.controls windows.ui.xaml.controls.controls2 windows.ui.xaml.coretypes windows.ui.xaml.coretypes2 windows.ui.xaml.controls windows.ui.xaml.controls.primitives
windows.ui.xaml.input windows.ui.xaml.media windows.ui.xaml.data windows.ui.xaml.markup windows.ui.xaml.automation windows.ui.content windows.ui.windowing windows.ui.input.dragdrop
windows.ui.composition.systembackdrops microsoft.windows.applicationmodel.resources windows.ui.text""".split()

# what mingw-w64 lacks and Wine has
FROM_WINE = {"roerrorapi.h", "tom.h", "textserv.h", "restrictederrorinfo.h", "rometadataresolution.h", "ctffunc.h", "xamlom.h", "dispatcherqueue.h", "windowscontracts.h"}


def same_path(base, path):
    """path below base as the disk spells it, or None"""
    at = base
    for part in path.split("/"):
        if part in ("", "."): continue
        if part == "..": at = os.path.dirname(at); continue
        here = os.path.join(at, part)
        if not os.path.exists(here):
            found = [e for e in (os.listdir(at) if os.path.isdir(at) else []) if e.lower() == part.lower()]
            if not found: return None
            here = os.path.join(at, found[0])
        at = here
    return at


def fix_case(root):
    """spell every path in the CMake files as the disk does"""
    count = 0
    for d, _, fs in os.walk(root):
        if "CMakeLists.txt" not in fs: continue
        f = os.path.join(d, "CMakeLists.txt"); text = open(f, encoding="utf-8-sig").read()
        def one(m):
            nonlocal count
            base, path = (root, m[2]) if m[1] else (d, m[2])
            if os.path.exists(os.path.join(base, path)): return m[0]
            real = same_path(base, path)
            if not real: return m[0]
            count += 1; return (m[1] or "") + os.path.relpath(real, base).replace(os.sep, "/")
        new = re.sub(r"(\$\{WINUI_REPOSITORY_ROOT\}/)?((?<![\w${}/.])(?:\.\./)*[A-Za-z_][\w./-]*[\w]|(?<=\}/)[\w./-]+)", one, text)
        new = re.sub(r"(\$\{_xcp\}/)([\w./-]+)", lambda m: m[1] + os.path.relpath(same_path(root + "/dxaml/xcp", m[2]) or root + "/dxaml/xcp/" + m[2], root + "/dxaml/xcp").replace(os.sep, "/"), new)
        if new != text: open(f, "w", encoding="utf-8", newline="\n").write(new)
    return count


def events(manifest):
    """the header of the core's trace events: every event is there and does nothing"""
    text = open(manifest, encoding="utf-8-sig", errors="replace").read(); names = re.findall(r'<event\b[^>]*?\bsymbol="(\w+)"', text, re.S)
    lines = ["// made by prepare.py: the trace events of WinUI's core, all of them off", "#pragma once", "#include <evntprov.h>", "#define EventRegisterMicrosoft_Windows_XAML() 0", "#define EventUnregisterMicrosoft_Windows_XAML() 0"]
    for n in dict.fromkeys(names): lines += [f"#define EventEnabled{n}() FALSE", f"#define Trace{n}(...) 0"]
    return "\n".join(lines) + "\n"


WPP = """// made by prepare.py: this build writes no WPP trace
#pragma once
#define WPP_INIT_TRACING(...) ((void)0)
#define WPP_CLEANUP() ((void)0)
#define WPP_LEVEL_FLAGS_ENABLED(...) (false)
#define WPP_LEVEL_FLAGS_LOGGER(...) (0)
#define DoTraceLevelMessage(...) ((void)0)
"""


def one_reference(text):
    """BYTE and boolean are one type in C++, so there can be only one IReference of both: that of boolean goes"""
    m = text.find(" * IReference<boolean > interface")
    if m < 0: return text
    a = text.rindex("/****", 0, m); b = text.index("/****", text.index(" */", a)); return text[:a] + text[b:]


def once_each(text):
    """Windows.UI.Text and Microsoft.UI.Text were two namespaces and are one now: the second line goes, but keeps its number"""
    seen = {}; out = []
    for line in text.split("\n"):
        m = re.fullmatch(r"(\s+)(Windows_UI_(?:Text|Input|Xaml_Interop))( = \w+)?,(.*)", line.rstrip("\r"))
        if m:
            seen[m[2]] = seen.get(m[2], 0) + 1
            if seen[m[2]] > 1: line = f"{m[1]}{m[2]}_2{m[3] or ''},{m[4]}"
        out.append(line)
    return "\n".join(out)


def sized(text, flags):
    """the core names enums before they are described, which needs their size; Microsoft's headers say it, those of widl do not"""
    def one(m): return f"{m[1]}enum {m[2]} : {'unsigned ' if m[2] in flags else ''}int {{{m[3].replace('= -1', '= 0xffffffff') if m[2] in flags else m[3]}}};" + (f"\n{m[1]}NISSE_FLAGS({m[2]})" if m[2] in flags else "")
    return re.sub(r"(?m)^([ \t]+)enum (\w+) \{([^}]*)\};", one, text)


def screen_reader(text):
    """mingw-w64's uiautomationclient.h: its kinds of notes and styles are macros, which the core's own enums of these names cannot live with, and three enums hide from those who read uiautomationcoreapi.h first"""
    text = re.sub(r"(?m)^#define ((?:AnnotationType|StyleId)_\w+) \((\d+)\)", r"static const long \1 = \2;", text); k = "enum TreeTraversalOptions {"
    a = text.index(k); b = text.index("#endif", a); return text[:a] + "#endif\n" + text[a:b] + text[b + 6:]


def overlay(roots):
    def node(p):
        out = []
        for e in sorted(os.scandir(p), key=lambda e: e.name):
            if e.is_dir():
                c = node(e.path)
                if c: out.append({"type": "directory", "name": e.name, "contents": c})
            elif e.name.lower().rsplit(".", 1)[-1] in ("h", "hpp", "inl", "inc", "g", "ipp", "tmh") or "." not in e.name: out.append({"type": "file", "name": e.name, "external-contents": e.path})
        return out
    return {"version": 0, "case-sensitive": "false", "overlay-relative": "false", "roots": [{"type": "directory", "name": r, "contents": node(r)} for r in roots if node(r)]}


def main(work, wine, build, mingw):
    winc = work + "/winc"; shutil.rmtree(winc, ignore_errors=True); os.makedirs(winc)
    flags = set()
    for f in os.listdir(work + "/win/dxaml/xcp/inc/fwd"): flags |= set(re.findall(r"enum (?:class )?(\w+)\s*:\s*unsigned int;", open(f"{work}/win/dxaml/xcp/inc/fwd/{f}", encoding="utf-8-sig").read()))
    for top, _, files in [*os.walk(work + "/win/dxaml"), *os.walk(wine)]:
        for f in files:
            if f.lower().endswith(".idl"): flags |= set(re.findall(r"(?:\[\s*flags|flags\s*\])[^;{}]*?\benum (\w+)", open(f"{top}/{f}", encoding="utf-8-sig", errors="replace").read()))
    for f in ("windows-more.idl", "seam.idl"): flags |= set(re.findall(r"\[flags\][^;{}]*?\benum (\w+)", open(f"{work}/{f}").read()))
    for folder in (wine + "/include", build + "/include", work + "/gen"):
        for f in os.listdir(folder):
            if f.endswith(".h") and (folder.endswith("/gen") or f.startswith("windows.") or f in FROM_WINE) and f != "windows.h":
                open(f"{winc}/{f}", "w").write(sized(one_reference(open(f"{folder}/{f}", errors="replace").read()), flags))
    open(winc + "/uiautomationclient.h", "w").write(screen_reader(open(mingw + "/x86_64-w64-mingw32/include/uiautomationclient.h").read()))
    for name in TOOLKIT:
        if not os.path.exists(f"{winc}/{name}.h"): open(f"{winc}/{name}.h", "w").write("#include <windows.ui.xaml.h>\n")
    open(winc + "/Microsoft-Windows-XAML-ETWEvents.h", "w").write(events(work + "/win/dxaml/xcp/plat/win/desktop/Microsoft-Windows-XAML-ETW.man"))
    open(winc + "/xcpwin.tmh", "w").write(WPP)
    open(winc + "/windows.foundation.declarations.h", "w").write("#include <windows.ui.xaml.h>\n")
    f = work + "/win/dxaml/xcp/components/metadata/inc/Indexes.g.h"; open(f + ".new", "w").write(once_each(open(f, encoding="utf-8-sig").read())); os.replace(f + ".new", f)
    print("paths spelled anew:", fix_case(work + "/win"))
    json.dump(overlay([f"{work}/{x}" for x in ("win", "compat", "winc", "wil")] + [mingw + "/x86_64-w64-mingw32/include"]), open(work + "/vfs2.yaml", "w"))


if __name__ == "__main__": main(*[os.path.abspath(a) for a in sys.argv[1:5]])
