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
FROM_WINE = {"roerrorapi.h", "tom.h", "textserv.h", "restrictederrorinfo.h", "rometadataresolution.h", "ctffunc.h", "xamlom.h", "dispatcherqueue.h", "windowscontracts.h", "msctf.h"}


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


WORDS = {"HSTRING": "String", "IInspectable": "Object", "boolean": "Boolean", "BYTE": "UInt8", "INT16": "Int16", "UINT16": "UInt16", "INT32": "Int32", "UINT32": "UInt32", "INT64": "Int64", "UINT64": "UInt64",
         "FLOAT": "Single", "DOUBLE": "Double", "GUID": "Guid", "WCHAR": "Char16"}
def spoken(c):
    """the name that Windows gives a type: IVector<ABI::Windows::UI::Xaml::UIElement* > is Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.UIElement>"""
    c = c.strip().rstrip("* "); m = re.match(r"([\w:]+)\s*<(.*)>$", c)
    if not m: return WORDS.get(c) or c.replace("ABI::", "").replace("::", ".")
    args = [""]; deep = 0
    for x in m[2]:
        deep += (x == "<") - (x == ">")
        if x == "," and not deep: args.append("")
        else: args[-1] += x
    return f"{m[1].replace('ABI::', '').replace('::', '.')}`{len(args)}<{', '.join(spoken(a) for a in args)}>"


def named(text):
    """Microsoft's headers tell the name of every generic type made of something; the core hands it out as the name of its own classes"""
    def one(m):
        space = ".".join(re.findall(r"namespace (\w+) \{", m[1])); return f'{m[1]}{m[2]} : {m[3]}{{\n                static const wchar_t *z_get_rc_name_impl() {{ return L"{space}.{spoken(m[2])}"; }}\n'
    return re.sub(r'((?:\bnamespace \w+ \{\s*)+template<>\s*MIDL_INTERFACE\("[^"]*"\)\s*)(I?\w+<[^\n]*?>) : (\w+_impl<[^\n]*>\s*)\{\n', one, text).replace('L"ABI.', 'L"')


def collections(text):
    """Microsoft's headers bring these three ready made: who writes a list gets them for nothing"""
    many = "virtual HRESULT STDMETHODCALLTYPE GetMany(UINT32 items_size,T_abi *items,UINT32 *value) = 0;"; some = "virtual HRESULT STDMETHODCALLTYPE GetMany(UINT32 start_index,UINT32 items_size,T_abi *items,UINT32 *value) = 0;"
    every = "virtual HRESULT STDMETHODCALLTYPE ReplaceAll(UINT32 count,T_abi *items) = 0;"; assert (text.count(many), text.count(some), text.count(every)) == (1, 2, 1), "the collections look different"
    text = text.replace(many, many[:-5] + "{ UINT32 n = 0; boolean more = 0; HRESULT hr = this->get_HasCurrent(&more); while (SUCCEEDED(hr) && more && n < items_size) { hr = this->get_Current(items + n); if (SUCCEEDED(hr)) { ++n; hr = this->MoveNext(&more); } } *value = n; return hr; }")
    text = text.replace(some, some[:-5] + "{ UINT32 n = 0, size = 0; *value = 0; HRESULT hr = this->get_Size(&size); if (SUCCEEDED(hr) && start_index > size) return E_BOUNDS; while (SUCCEEDED(hr) && n < items_size && n < size - start_index) { hr = this->GetAt(start_index + n, items + n); if (SUCCEEDED(hr)) ++n; } *value = n; return hr; }")
    return text.replace(every, every[:-5] + "{ HRESULT hr = this->Clear(); for (UINT32 n = 0; SUCCEEDED(hr) && n < count; ++n) hr = this->Append(items[n]); return hr; }")


def string_reference(text):
    """a HStringReference goes wherever a HString is only read: both are one pointer to the same thing"""
    a = text.index("class HStringReference {"); b = text.index("public:", a) + 7; return text[:b] + "\n                operator const HString &() const throw() { return reinterpret_cast<const HString &>(hstr_); }" + text[b:]


def weak_pointer(text):
    """Microsoft's ComPtr makes a weak reference of what it holds"""
    k = "            HRESULT AsIID(REFIID riid, ComPtr<IUnknown> *p) const throw() {"; assert text.count(k) == 1, "ComPtr looks different"
    return "#include <weakreference.h>\n" + text.replace(k, """            template <typename W> HRESULT AsWeak(W *weak) const throw() {
                ::IWeakReferenceSource *source = nullptr; HRESULT hr = ptr_->QueryInterface(__uuidof(::IWeakReferenceSource), reinterpret_cast<void **>(&source));
                if (SUCCEEDED(hr)) { hr = source->GetWeakReference(weak->ReleaseAndGetAddressOf()); source->Release(); }
                return hr;
            }
""" + k)


def weak_reference(text):
    """and an IWeakReference can be asked by the kind of a pointer"""
    return re.sub(r'(MIDL_INTERFACE\("00000037[^\n]*\nIWeakReference : public IUnknown\n\{.*?= 0;\n)(.*?\n\};)', r"""extern "C++" {\n\1    template <typename T> HRESULT Resolve(T **to) { return Resolve(__uuidof(T), reinterpret_cast<IInspectable **>(to)); }\n\2\n}""", text, count=1, flags=re.S)


def overloads(text, known):
    """Microsoft's DirectWrite headers keep the older form of a method in sight where an interface brings a newer one of the same name. known: interface -> (its base, its methods); filled as we go"""
    def one(m):
        names = set(re.findall(r"(?:STDMETHODCALLTYPE|STDMETHOD\(|STDMETHOD_\([^,()]+,)\s*(\w+)", m[3])); hidden = []; at = m[2]
        while at in known:
            base, had = known[at]; hidden += [n for n in sorted(names & had) if n not in hidden]; at = base
        known[m[1]] = (m[2], names); return m[0][:-len(m[3]) - 2] + "".join(f"    using {m[2]}::{n};\n" for n in hidden) + m[3] + "\n}"
    return re.sub(r"(?m)^(?:interface )?(IDWrite\w+) : public (\w+)\s*\{\n(.*?)\n\}", one, text, flags=re.S)


def pointer_kind(text):
    """WinUI asks a point for the kind of its pointer, Windows.UI.Input.IPointerPoint for its device: a plain function beside the table of the interface"""
    return re.sub(r"(\n( +)IPointerPoint : public IInspectable\s*\{\n)", r"\1\2    inline HRESULT get_PointerDeviceType(ABI::Windows::Devices::Input::PointerDeviceType *type);\n\2    inline HRESULT GetTransformedPoint(IPointerPointTransform *transform, IPointerPoint **point);\n", text.replace("get_pointer_id", "get_PointerId"))


def screen_reader(text):
    """mingw-w64's uiautomationclient.h: its kinds of notes and styles are macros, which the core's own enums of these names cannot live with, and three enums hide from those who read uiautomationcoreapi.h first"""
    text = re.sub(r"(?m)^#define ((?:AnnotationType|StyleId)_\w+) \((\d+)\)", r"static const long \1 = \2;", text); k = "enum TreeTraversalOptions {"
    text = re.sub(r"(?m)^(\s+)enum (\w+ \*?\w+(?:,|\) = 0;))$", r"\1enum ::\2", text)
    a = text.index(k); b = text.index("#endif", a); text += "#ifndef NISSE_HEADING_LEVELS\n#define NISSE_HEADING_LEVELS\n" + "\n".join(f"static const long HeadingLevel{n or '_None'} = {80050 + n};" for n in range(10)) + "\n#endif\n"    # from the public reference;
    return text[:a] + "#endif\n" + text[a:b] + text[b + 6:]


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
                open(f"{winc}/{f}", "w").write(named(pointer_kind(sized(one_reference(open(f"{folder}/{f}", errors="replace").read()), flags))))
    f = winc + "/windows.foundation.collections.h"; t = collections(open(f).read()); open(f, "w").write(t)
    os.makedirs(winc + "/wrl/wrappers"); open(winc + "/wrl/wrappers/corewrappers.h", "w").write(string_reference(open(mingw + "/x86_64-w64-mingw32/include/wrl/wrappers/corewrappers.h").read()))
    open(winc + "/uiautomationclient.h", "w").write(screen_reader(open(mingw + "/x86_64-w64-mingw32/include/uiautomationclient.h").read()))
    here = mingw + "/x86_64-w64-mingw32/include/"; open(winc + "/wrl/client.h", "w").write(weak_pointer(open(here + "wrl/client.h").read())); open(winc + "/weakreference.h", "w").write(weak_reference(open(here + "weakreference.h").read()))
    known = {}
    for f in ("dwrite.h", "dwrite_1.h", "dwrite_2.h", "dwrite_3.h"): open(f"{winc}/{f}", "w").write(overloads(open(here + f).read(), known))
    for name in TOOLKIT:
        if not os.path.exists(f"{winc}/{name}.h"): open(f"{winc}/{name}.h", "w").write("#include <windows.ui.xaml.h>\n")
    open(winc + "/Microsoft-Windows-XAML-ETWEvents.h", "w").write(events(work + "/win/dxaml/xcp/plat/win/desktop/Microsoft-Windows-XAML-ETW.man"))
    open(winc + "/xcpwin.tmh", "w").write(WPP)
    open(winc + "/windows.foundation.declarations.h", "w").write("#include <windows.ui.xaml.h>\n")
    f = work + "/win/dxaml/xcp/components/metadata/inc/Indexes.g.h"; open(f + ".new", "w").write(once_each(open(f, encoding="utf-8-sig").read())); os.replace(f + ".new", f)
    print("paths spelled anew:", fix_case(work + "/win"))
    json.dump(overlay([f"{work}/{x}" for x in ("win", "compat", "winc", "wil")] + [mingw + "/x86_64-w64-mingw32/include"]), open(work + "/vfs2.yaml", "w"))


def test():
    assert spoken("IMap<HSTRING,ABI::Windows::Foundation::Collections::IVector<ABI::A::B* >* >") == "IMap`2<String, Windows.Foundation.Collections.IVector`1<A.B>>"
    got = named('namespace ABI {\n namespace Windows {\n  namespace Foundation {\n   template<>\n   MIDL_INTERFACE("1")\n   IReference<boolean > : IReference_impl<boolean >\n   {\n   };')
    assert 'return L"Windows.Foundation.IReference`1<Boolean>"; }' in got, got
    got = screen_reader("#ifndef A\n#define StyleId_X (7)\nenum TreeTraversalOptions {\n};\n#endif\nz\n"); assert got == "#ifndef A\nstatic const long StyleId_X = 7;\n#endif\nenum TreeTraversalOptions {\n};\n\nz\n#ifndef NISSE_HEADING_LEVELS\n#define NISSE_HEADING_LEVELS\nstatic const long HeadingLevel_None = 80050;\nstatic const long HeadingLevel1 = 80051;\n" + got[got.index("static const long HeadingLevel2"):], repr(got)
    got = string_reference("class HStringReference {\n public:\n a;"); assert "public:\n                operator const HString &()" in got and got.endswith(" a;"), got
    got = pointer_kind("get_pointer_id(1)"); assert got == "get_PointerId(1)", got
    got = screen_reader("x(\n    enum DockPosition dockPos) = 0;\n    enum A *b,\n#if\nenum TreeTraversalOptions {\n};\n#endif\n"); assert "    enum ::DockPosition dockPos) = 0;\n    enum ::A *b,\n" in got, got
    known = {}; got = overloads("IDWriteA : public IUnknown\n{\n    virtual void STDMETHODCALLTYPE Get(\n        int a) = 0;\n\n}\ninterface IDWriteB : public IDWriteA\n{\n    virtual void STDMETHODCALLTYPE New() = 0;\n}\nIDWriteC : public IDWriteB\n{\n    virtual void STDMETHODCALLTYPE Get(\n        float a) = 0;\n\n}", known)
    assert got.count("using") == 1 and "IDWriteC : public IDWriteB\n{\n    using IDWriteB::Get;\n    virtual" in got, got
    got = weak_reference('MIDL_INTERFACE("00000037-0000-0000-c000-000000000046")\nIWeakReference : public IUnknown\n{\n    virtual HRESULT Resolve(\n        IInspectable **ref) = 0;\n\n};\nz'); assert 'extern "C++" {\nMIDL' in got and "HRESULT Resolve(T **to)" in got and got.endswith("\n};\n}\nz"), got
    print("PASS")


if __name__ == "__main__" and sys.argv[1:] == ["--test"]: test()
elif __name__ == "__main__": main(*[os.path.abspath(a) for a in sys.argv[1:5]])
