#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# forward.py: gives the toolkit's classes the interfaces that only Windows has (N-927t, step 3).
#   forward.py LIB PLAN     LIB is win/dxaml/xcp/dxaml/lib, PLAN what midl3.py --plan wrote
#   forward.py --test
# WinUI gathered the later versions of an interface (IThing2, IThing3) into one. Where it has such versions of its own, its generator writes an "interface_forwarder": a small object in the
# class that passes each call on. This writes the same for Windows' versions, and where midl3.py cut an interface that programs make, the class gets all pieces and asks the right one.
import json, os, re, sys

G = "winrtgeneratedclasses/"


HAS_ANOTHER_NAME = {"Application": "FrameworkApplication"}


def abi(name): return "ABI::" + name.replace(".", "::")


def read(f): return open(f, encoding="utf-8-sig", newline="").read().replace("\r\n", "\n")


def parameters(text, method):
    """how the class declares the method: the text between its brackets, or None"""
    m = re.search(r"(?:IFACEMETHOD\(" + method + r"\)|IFACEMETHODIMP " + method + r"|STDMETHODCALLTYPE " + method + r"|STDMETHOD\(" + method + r"\)|HRESULT " + method + r")\(((?:[^()]|\([^()]*\))*)\)", text)
    return m and re.sub(r"\s+", " ", m[1]).strip()


def plain_parameters(line):
    """the same for a method that the toolkit does not have, out of its description"""
    out = []
    for p in re.split(r", (?=\[)", line[line.index("(", line.index("HRESULT")) + 1:-2]):
        if p: ty, n = re.match(r"\[.*?\] (.*?) ?(\w+)$", p).groups(); out.append((abi(ty) if "." in ty else ty) + " " + n)
    return ", ".join(out)


def names(params):
    out = []; depth = 0; part = ""
    for c in params + ",":
        depth += c in "<("; depth -= c in ">)"
        if c == "," and depth == 0:
            if part.strip() and part.strip() != "void": out.append(re.search(r"(\w+)\s*(?:\[\])?$", part.strip())[1])
            part = ""
        else: part += c
    return out


def add_interface(h, cpp, cls, interface, forwarded):
    """the class says that it has the interface, and answers when asked for it"""
    m = re.search(r"class (?:__declspec\((?:[^()]|\([^()]*\))*\) )*" + cls + r"\s*:\s*\n((?:.*\n)*?) *\{\n", h)
    if not m: raise LookupError("no class " + cls)
    line = f"        , public ctl::forwarder_holder< {abi(interface)}, {cls} >\n" if forwarded else f"        , public {abi(interface)}\n"
    h = h[:m.end(1)] + line + h[m.end(1):]
    e = re.search(r"( *)END_INTERFACE_MAP\(" + cls + ",", h)
    if e: h = h[:e.start()] + f"{e[1]}    INTERFACE_ENTRY({cls}, {abi(interface)})\n" + h[e.start():]
    q = re.search(r"HRESULT (?:DirectUI::)?" + cls + r"::QueryInterfaceImpl\(.*\n *\{\n((?:.*\n)*?) *else *\n *\{\n", cpp)
    if not q: raise LookupError("nobody asks " + cls)
    iid = "riid" if "REFIID riid" in q[0] else "iid"
    got = f"ctl::interface_cast<{abi(interface)}>(this)" if forwarded else f"static_cast<{abi(interface)}*>(this)"
    return h, cpp[:q.end(1)] + f"    else if (InlineIsEqualGUID({iid}, __uuidof({abi(interface)})))\n    {{\n        *ppObject = {got};\n    }}\n" + cpp[q.end(1):]


def forwarder(one, declared):
    """the small object; declared(class, method) gives the parameters"""
    out = ["    template<typename impl_type>", f"    class interface_forwarder< {abi(one['name'])}, impl_type> final", f"        : public ctl::iinspectable_forwarder_base< {abi(one['name'])}, impl_type>", "    {", "        impl_type* This() { return this->template This_helper<impl_type>(); }"]
    for method, owner, line in one["methods"]:
        short = owner and owner.rsplit(".", 1)[1]; short = HAS_ANOTHER_NAME.get(short, short); given = declared(short, method) if owner else plain_parameters(line)
        if given is None: raise LookupError(f"{short} does not declare {method}")
        if not owner: does = "return E_NOTIMPL;"
        elif one["static"] and owner != one["class"]:
            if not method.endswith("Property"): raise LookupError(f"a static of a base: {method}")
            does = f"return DirectUI::MetadataAPI::GetIDependencyProperty(KnownPropertyIndex::{short}_{method[4:-8]}, {names(given)[0]});"
        else: does = f"return This()->{method}({', '.join(names(given))});"
        out.append(f"        IFACEMETHOD({method})({given}) override {{ {does} }}")
    return "\n".join(out + ["    };"]) + "\n"


def given_to_class(h, cls, methods, declared, name=""):
    """what Windows has in the interface an object is known by, and the toolkit in a base of it or nowhere: the class answers itself"""
    m = re.search(r"^( *)class (?:__declspec\((?:[^()]|\([^()]*\))*\) )*" + cls + r"\s*:\s*\n", h, re.M)
    if not m: raise LookupError("no class " + cls)
    end = h.index("\n" + m[1] + "};", m.end()); out = ["", m[1] + "public:"]
    passes = re.search(r"^( *)class interface_forwarder< " + re.escape(abi(name)) + r", impl_type> final\n", h, re.M) if name else None
    if passes: m = passes; end = h.index("\n" + m[1] + "};", m.end()); out = [""]    # WinUI passes this one on itself
    for method, owner, line in methods:
        short = owner and owner.rsplit(".", 1)[1]; given = declared(short, method) if owner else plain_parameters(line)
        if given is None: raise LookupError(f"{short} does not declare {method}")
        does = f"return {'This()->' if passes else f'DirectUI::{short}::'}{method}({', '.join(names(given))});" if owner else "return E_NOTIMPL;"
        out.append(f"{m[1]}    IFACEMETHOD({method})({given}) override {{ {does} }}")
    return h[:end] + "\n".join(out) + h[end:]


def put_forwarder(h, text):
    if "#pragma region forwarders\nnamespace ctl\n{\n" in h: return h.replace("#pragma region forwarders\nnamespace ctl\n{\n", "#pragma region forwarders\nnamespace ctl\n{\n" + text, 1)
    i = re.search(r"\nnamespace DirectUI\s*\{", h).start(); return h[:i] + "\n#pragma region forwarders\nnamespace ctl\n{\n" + text + "}\n#pragma endregion\n" + h[i:]


def ask_the_right_one(cpp, whole, cut):
    """OnThing is called on the piece that has it"""
    where = {m: piece for piece, ms in cut.items() for m in ms}
    def one(m):
        text = m[0]
        for call in re.finditer(r"pVirtuals->(\w+)\(", text):
            if call[1] in where: return re.sub(re.escape(abi(whole)) + r"\* pVirtuals", abi(where[call[1]]) + "* pVirtuals", text)
        return text
    return re.sub(r"^[^\n{}]*::\w+\([^\n]*\n\{\n.*?^\}\n", one, cpp, flags=re.M | re.S)


def main(lib, plan):
    plan = json.load(open(plan)); files = {}; could_not = []
    def get(f):
        if f not in files: files[f] = read(os.path.join(lib, f)) if os.path.exists(os.path.join(lib, f)) else None
        return files[f]
    before = {}
    def declared(short, method):
        for f in (G + short + ".g.h", short + "_Partial.h", short + ".h"):
            t = before.get(f) or before.setdefault(f, get(f) or ""); p = parameters(t, method)
            if p is not None: return p
    for whole, cut in plan["cut"].items():
        for f in sorted(os.listdir(os.path.join(lib, G))):
            if not f.endswith(".g.h") or f", public {abi(whole)}\n" not in get(G + f): continue
            h, c = get(G + f), get(G + f[:-1] + "cpp")
            for cls in re.findall(r"class (?:__declspec\((?:[^()]|\([^()]*\))*\) )*(\w+)\s*:\s*\n(?:        ?.*\n)*?        , public " + re.escape(abi(whole)) + "\n", h):
                for piece in cut:
                    if piece != whole: h, c = add_interface(h, c, cls, piece, False)
            files[G + f], files[G + f[:-1] + "cpp"] = h, ask_the_right_one(c, whole, cut)
    made = 0
    for one in plan.get("main", []):
        short = one["class"].rsplit(".", 1)[1]; short = HAS_ANOTHER_NAME.get(short, short); f = G + short + ".g.h"
        if not one["methods"]: continue
        if not os.path.exists(os.path.join(lib, f)): f = short + ".h" if get(short + ".h") else short + "_Partial.h"    # written by hand
        try: h = get(f); cls = short + "Generated" if f"class __declspec(novtable) {short}Generated" in h else short; files[f] = given_to_class(h, cls, one["methods"], declared, one["name"])
        except LookupError as e: could_not.append(f"{one['name']}: {e}")
    for one in plan["later"]:
        short = HAS_ANOTHER_NAME.get(one["class"].rsplit(".", 1)[1], one["class"].rsplit(".", 1)[1]); f = G + short + ".g"
        if not os.path.exists(os.path.join(lib, f + ".h")): f = short    # written by hand
        try:
            h, c = get(f + ".h"), get(f + ".cpp")
            if h and f"interface_forwarder< {abi(one['name'])}," in h: raise SystemExit("these classes have been through this already: " + f)
            if h is None or c is None: raise LookupError("no such file")
            cls = short if f == short else short + "Factory" if one["static"] else short + "Generated" if f"class __declspec(novtable) {short}Generated" in h else short
            text = forwarder(one, declared); h, c = add_interface(h, c, cls, one["name"], True); files[f + ".h"], files[f + ".cpp"] = put_forwarder(h, text), c; made += 1
        except LookupError as e: could_not.append(f"{one['name']}: {e}")
    for f, t in files.items():
        if t is not None and t != read(os.path.join(lib, f)): open(os.path.join(lib, f), "w", encoding="utf-8", newline="\n").write(t)
    print(f"{made} interfaces of Windows passed on, {len(plan['cut'])} cut"); print("\n".join(could_not))


def test():
    h = '''#pragma once
namespace DirectUI
{
    class __declspec(novtable) ThingGenerated:
        public DirectUI::Base
        , public ABI::A::IThing
    {
        BEGIN_INTERFACE_MAP(ThingGenerated, DirectUI::Base)
            INTERFACE_ENTRY(ThingGenerated, ABI::A::IThing)
        END_INTERFACE_MAP(ThingGenerated, DirectUI::Base)
        IFACEMETHOD(get_Later)(_Out_ INT* pValue) override;
        IFACEMETHOD(Put)(_In_ ABI::W::IMap<HSTRING, IInspectable*>* pMap, _In_reads_(n) INT* pAll) override;
    };
}
'''
    c = '''HRESULT DirectUI::ThingGenerated::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    if (InlineIsEqualGUID(iid, __uuidof(ABI::A::IThing)))
    {
        *ppObject = static_cast<ABI::A::IThing*>(this);
    }
    else
    {
        RRETURN(DirectUI::Base::QueryInterfaceImpl(iid, ppObject));
    }
}
_Check_return_ HRESULT DirectUI::ThingGenerated::OnBProtected(_In_ INT* p)
{
    ABI::A::IThingOverrides* pVirtuals = NULL;
    IFC(pVirtuals->OnB(p));
}
'''
    one = {"name": "A.IThing2", "class": "A.Thing", "static": False, "methods": [["get_Later", "A.Thing", ""], ["Put", "A.Thing", ""], ["get_Never", None, "[propget] HRESULT Never([out, retval] IInspectable** value);"]]}
    text = forwarder(one, lambda s, m: parameters(h, m))
    assert "IFACEMETHOD(get_Later)(_Out_ INT* pValue) override { return This()->get_Later(pValue); }" in text and "return This()->Put(pMap, pAll); }" in text and "IFACEMETHOD(get_Never)(IInspectable** value) override { return E_NOTIMPL; }" in text, text
    h3 = given_to_class(h, "ThingGenerated", [["get_Under", "A.Base", ""], ["put_GoneAsWindows", None, "[propput] HRESULT GoneAsWindows([in] INT32 value);"]], lambda s, m: "_Out_ INT* pValue")
    assert "        IFACEMETHOD(get_Under)(_Out_ INT* pValue) override { return DirectUI::Base::get_Under(pValue); }\n        IFACEMETHOD(put_GoneAsWindows)(INT32 value) override { return E_NOTIMPL; }\n    };" in h3, h3
    h4 = given_to_class(put_forwarder(h, text), "ThingGenerated", [["get_Under", "A.Base", ""]], lambda s, m: "_Out_ INT* pValue", "A.IThing2")
    assert h4.index("return This()->get_Under(pValue); }\n    };") < h4.index("namespace DirectUI\n"), h4
    h2, c2 = add_interface(h, c, "ThingGenerated", "A.IThing2", True); h2 = put_forwarder(h2, text)
    assert h2.count("ABI::A::IThing2") == 4 and h2.index("interface_forwarder<") < h2.index("namespace DirectUI") and "IThing\n        , public ctl::forwarder_holder< ABI::A::IThing2, ThingGenerated >\n    {" in h2, h2
    assert c2.index("IThing2") < c2.index("    else\n") and "*ppObject = ctl::interface_cast<ABI::A::IThing2>(this);" in c2, c2
    one = dict(one, static=True, methods=[["get_IsTabStopProperty", "A.Under", ""]]); assert "GetIDependencyProperty(KnownPropertyIndex::Under_IsTabStop, pp)" in forwarder(one, lambda s, m: "_Out_ X** pp")
    assert "ABI::A::IThingOverrides2* pVirtuals" in ask_the_right_one(c, "A.IThingOverrides", {"A.IThingOverrides": ["OnA"], "A.IThingOverrides2": ["OnB"]}); print("PASS")


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]: test()
    else: main(*sys.argv[1:])
