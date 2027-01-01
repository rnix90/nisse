# SPDX-License-Identifier: GPL-2.0-or-later
"""make.py SOURCES CPPWINRT WINMD NONE OUT: make the source of Windows.UI.Xaml.Controls.dll, the controls of Windows' toolkit that Microsoft moved out of its core (N-927t, step 5).

SOURCES is `dev` of microsoft-ui-xaml, branch winui2/main (MIT): written against Windows.UI.Xaml, only under Microsoft's own names. They get Windows' names back.
CPPWINRT is Microsoft's tool (MIT), WINMD Windows' description from windows-rs (MIT or Apache; the one under crates/tools/package/compat, the other lacks names), NONE none.idl as a description.
So every interface has Windows' members and number. CONTROLS below says which controls are taken; what the toolkit has to know of their types is written from their .idl."""
import re, shutil, subprocess, sys
from pathlib import Path

WUX = "Windows.UI.Xaml"
CONTROLS = {"ProgressBar": ["ProgressBar", "ProgressBarTemplateSettings", "ProgressBarAutomationPeer"]}
# where the looks of each are: the file that has the look Windows itself has
LOOKS = {"ProgressBar": "ProgressBar/ProgressBar_themeresources_v1.xaml"}
SHARED = ["dll/pch.h", "dll/targetver.h", "dll/XamlType.cpp", "dll/XamlType.h", "dll/XamlMember.cpp", "dll/XamlMember.h", "dll/SharedHelpers.cpp", "dll/DoubleUtil.cpp", "dll/FloatUtil.cpp", "dll/CommandingHelpers.cpp",
          "ResourceHelper/ResourceAccessor.h", "ResourceHelper/Utils.cpp", "ResourceHelper/Utils.h"]
SPACES = {"MU_XC_NAMESPACE": WUX + ".Controls", "MU_XCP_NAMESPACE": WUX + ".Controls.Primitives", "MU_XAP_NAMESPACE": WUX + ".Automation.Peers", "MU_XM_NAMESPACE": WUX + ".Media"}
# the .idl puts a class where the WinUI library has it; Windows has some of them in another namespace
MOVED = {"ProgressBarTemplateSettings": WUX + ".Controls.Primitives"}
# what Windows answers, where the library answers something else (tests/controls.windows)
ANSWERS = {
    "ProgressBarAutomationPeer.cpp": [("return winrt::hstring_name_of<winrt::ProgressBar>();", 'return L"ProgressBar";'), ("winrt::hstring name = __super::GetNameCore();", "winrt::hstring name = __super::GetNameCore();\n    return name; // no words for busy, paused or error")],
}


def names(text):
    """Microsoft's own names become Windows' names; includes get the slash that every system reads."""
    text = text.replace("Microsoft.UI.Xaml", WUX).replace("Microsoft::UI::Xaml", "Windows::UI::Xaml")
    for old, new in FITS: text = text.replace(old, new)
    return re.sub(r'(#\s*include\s*[<"])([^>"]*)', lambda m: m[1] + m[2].replace("\\", "/"), text)


FITS = [("std::experimental::coroutine_handle", "std::coroutine_handle"), ("[[gsl::suppress(", "//[[gsl::suppress("), ("SetDefaultStyleKeyWorker(*pThis, ", "SetDefaultStyleKeyWorker(winrt::IInspectable(*pThis).as<winrt::IControlProtected>(), "), ("(LPTSTR)", "(LPWSTR)"), ("FormatMessage(", "FormatMessageW("), ("#define WINRT_LEAN_AND_MEAN", "// WINRT_LEAN_AND_MEAN leaves out what a library needs that has Windows' own classes")]    # for a compiler that is not Microsoft's


def read(path): return path.read_bytes().decode("utf-8-sig").replace("\r\n", "\n")


def write(path, text):
    """Only what has changed is written, so that the build does not do everything again."""
    path.parent.mkdir(parents=True, exist_ok=True); data = text.encode("utf-8")
    if not path.exists() or path.read_bytes() != data: path.write_bytes(data)


def classes(idl):
    """(namespace, class, base, [(type, property, the class has the property's number)]) of every class in an .idl"""
    out = []; idl = re.sub(r"//[^\n]*", "", idl)
    parts = re.split(r"\bnamespace (\w+)\s*\{", idl)
    for space, body in zip(parts[1::2], parts[2::2]):
        for marks, name, base, members in re.findall(r"((?:\[[^\]]*\]\s*)*)(?:unsealed )?runtimeclass (\w+)(?: : ([\w., ]+))?\s*\{(.*?)\n\}", body, re.S):
            whole = "MUX_PROPERTY_NEEDS_DP_FIELD" in marks; static = set(re.findall(r"static [\w.]+DependencyProperty (\w+)Property\b", members)); found = []
            for mark, kind, prop in re.findall(r"((?:\[[^\]]*\]\s*)*)([\w.<>]+) (\w+)\s*\{\s*get;[^}]*\}", members):
                if not prop.endswith("Property"): found.append((kind, prop, whole or prop in static or "NEEDS_DP_FIELD" in mark))
            out.append((MOVED.get(name) or SPACES[space], name, (base or "").split(",")[0].strip(), found, bool(re.search(r"\b" + name + r"\(\);", members))))
    return out


def registration(found):
    known = {f"{space}.{name}" for space, name, *_ in found}; plain = set(); out = []
    where = {name: space for space, name, *_ in found}
    def full(kind):
        kind = names(SPACES.get(kind.split(".")[0], kind.split(".")[0]) + "." + kind.split(".", 1)[1] if "." in kind else kind)
        kind = f"{where[kind.split('.')[-1]]}.{kind.split('.')[-1]}" if kind.split(".")[-1] in where else kind
        if kind not in known: plain.add(kind)
        return kind
    for space, name, base, properties, made in found:
        lines = [f'        type.AddDPMember(L"{p}", L"{full(k)}", ::{name}Properties::s_{p}Property, false);' for k, p, number in properties if number]
        make = f"[]() {{ return winrt::Windows::Foundation::IInspectable(winrt::{space.replace('.', '::')}::{name}()); }}" if made else "nullptr"
        fill = "(std::function<void(XamlTypeBase &)>)[](XamlTypeBase &type)\n    {\n" + (f"        ::{name}Properties::EnsureProperties();\n" if lines else "") + "\n".join(lines) + "\n    }"
        out.append(f'    XamlMetadataProvider::RegisterXamlType(L"{space}.{name}", []() {{ return winrt::make<XamlType>((PCWSTR)L"{space}.{name}", (PCWSTR)L"{full(base) if base else ""}", (std::function<winrt::IInspectable()>){make}, {fill}); }});')
    out += [f'    XamlMetadataProvider::RegisterXamlType(L"{k}", []() {{ return winrt::make<PrimitiveXamlType>((PCWSTR)L"{k}"); }});' for k in sorted(plain)]
    return "\n".join(out)


def strings(folders):
    table = {}
    for f in folders:
        for name, value in re.findall(r'<data name="(\w+)" xml:space="preserve">\s*<value>(.*?)</value>', read(f), re.S): table[name] = value
    table = {n: v.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&amp;", "&") for n, v in table.items()}
    quote = lambda v: "".join(c if 32 <= ord(c) < 127 and c not in '"\\' else f"\\x{ord(c):x}\" L\"" for c in v)
    return "".join(f'    {{ L"{n}", L"{quote(v)}" }},\n' for n, v in sorted(table.items()))


def main(src, cppwinrt, winmd, none, out):
    here = Path(__file__).parent; files = {}; found = []; units = []
    for f in SHARED + [str(p.relative_to(src).as_posix()) for p in sorted((src / "inc").glob("*.h"))]: files[Path(f).name] = names(read(src / f))
    shutil.copytree(src / "inc/gsl", out / "gsl", dirs_exist_ok=True)
    files["pch.h"] = files["pch.h"][:files["pch.h"].index("// This function is a compile time optimization.")]    # only makes Microsoft's compiler faster, and names every control
    for control, own in CONTROLS.items():
        for f in sorted((src / control).glob("*")):
            if f.suffix in (".cpp", ".h"): files[f.name] = names(read(f))
        for f in own:
            for p in (src / "Generated").glob(f + ".properties.*"): files[p.name] = names(read(p))
        for f in (src / control).glob("*.idl"): found += classes(read(f))
    for name, changes in ANSWERS.items():
        for old, new in changes: assert files[name].count(old) == 1, (name, old); files[name] = files[name].replace(old, new)
    subprocess.run([cppwinrt, "-in", winmd, "-ref", none, "-component", out / "any", "-out", out / "classes", "-prefix", "-overwrite", "-include"] + [f"{s}.{n}" for s, n, *_ in found], check=True)
    for space, name, *_ in found:
        inside = f"namespace winrt::{space.replace('.', '::')}::"; maker = f"winrt_make_{space.replace('.', '_')}_{name}"
        text = next(read(p) for p in (out / "classes").glob(f"*.{name}.g.h") if inside + "implementation" in read(p)); files[f"{name}.g.h"] = text
        files[f"{name}.g.cpp"] = f"void *{maker}()\n{{\n    return winrt::detach_abi(winrt::make<winrt::{space.replace('.', '::')}::factory_implementation::{name}>());\n}}\n" if inside + "factory_implementation" in text else "// nobody can ask for this class\n"
        if f"{name}.properties.cpp" in files: files[f"{name}.properties.cpp"] = re.sub(r"(namespace winrt::)Windows::UI::Xaml::[\w:]+(?=\s*\{)", lambda m: m[1] + space.replace(".", "::"), files[f"{name}.properties.cpp"])
    resw = [f for c in CONTROLS for f in (src / c / "Strings/en-us").glob("*.resw")]
    files["types.g.h"] = "// made by make.py\nstatic void RegisterTypes()\n{\n" + registration(found) + "\n}\n"
    files["strings.g.h"] = "// made by make.py: the English words of the controls, by name\n" + strings(resw)
    files["classes.g.h"] = "// made by make.py: CLASS(name in Windows, maker)\n" + "".join(f'CLASS(L"{s}.{n}", winrt_make_{s.replace(".", "_")}_{n})\n' for s, n, _, _, made in found if f"{n}.g.cpp" in files and "winrt_make_" in files[f"{n}.g.cpp"])
    files["headers.g.h"] = "// made by make.py\n" + "".join(f'#include "{n}.h"\n' for _, n, *_ in found)
    for f in here.glob("*.h"): files[f.name] = read(f)
    for f in here.glob("*.cpp"): files[f.name] = read(f)
    for name, text in files.items(): write(out / name, text)
    write(out / "units.txt", "\n".join(sorted(n for n in files if n.endswith(".cpp") and not n.endswith(".g.cpp") and not (n.endswith(".properties.cpp") and any(f'"{n}"' in t for t in files.values())))) + "\n")
    write(out / "looks.txt", "".join(f"{LOOKS[c]}\n" for c in CONTROLS))     # a control without its look cannot be made: then this ends with a KeyError
    print(len(files), "files,", len(found), "classes")


if __name__ == "__main__": main(*map(Path, sys.argv[1:6]))
