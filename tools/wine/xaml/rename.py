# SPDX-License-Identifier: GPL-2.0-or-later
# rename.py FROM TO: a copy of the open core of WinUI in which the toolkit has the names it has inside Windows (N-927t, steps 2 and 3).
#   rename.py --test     try the rules on a few lines
# WinUI is the toolkit of Windows under other names: Microsoft.UI.Xaml was Windows.UI.Xaml, and what it stands on (composition, input) was moved in the same way. Here the names go back,
# so that the parts that nisse's Wine has already are used as they are, with their own numbers. What Windows has nothing like (content islands, the sources of input, AppWindow) gets
# headers of nisse's own, under Windows.UI as well.
import os, re, sys

import fixes

# the queue of a thread is Windows.System.DispatcherQueue; that is one level less, so its braces are handled by themselves
QUEUE = re.compile(r"namespace(\s+)Microsoft(\s*)\{(\s*)namespace(\s+)UI\s*\{(\s*)namespace(\s+)Dispatching(\s*)\{([^{}]*)\}\s*\}\s*\}")
NEST = re.compile(r"namespace(\s+)Microsoft(\s*\{(?:\s|//[^\n]*\n)*namespace\s+(?:UI|Graphics)\b)")
RULES = [
    (re.compile(r"\bMicrosoft::UI::Dispatching\b"), "Windows::System"),
    (re.compile(r"\bMicrosoft\.UI\.Dispatching\b(?!\.(?:idl|h)\b)"), "Windows.System"),
    (re.compile(r"\bMicrosoft::(UI|Graphics)\b"), r"Windows::\1"),
    (re.compile(r"\bMicrosoft\.(UI|Graphics)\b"), r"Windows.\1"),
    (re.compile(r"\bWindows(::|\.)UI\1Input\1PointerDeviceType\b"), r"Windows\1Devices\1Input\1PointerDeviceType"),
    # the names C uses for the same things: __x_ABI_CMicrosoft_CUI_CXaml_..., RuntimeClass_Microsoft_UI_Xaml_...
    (re.compile(r"CMicrosoft_C(UI|Graphics)_C"), r"CWindows_C\1_C"),
    (re.compile(r"(?<![A-Za-z0-9])Microsoft_UI_Dispatching_"), "Windows_System_"),
    (re.compile(r"(?<=_)Microsoft_(UI|Graphics)_"), r"Windows_\1_"),
    (re.compile(r"\bMicrosoft_(UI|Graphics)_"), r"Windows_\1_"),
]
INCLUDE = re.compile(r"(?i)^(\s*#?\s*(?:include|import)\s*[<\"](?:[^>\"\n]*[/\\])?)microsoft\.(ui|graphics|directmanipulation)([^>\"\n]*[>\"])", re.M)
TEXT = {"h", "hpp", "cpp", "c", "inl", "g", "idl", "inc", "ipp", "def", "rc", "xaml", "tt", "cs", "txt"}


def renamed(text):
    text = INCLUDE.sub(lambda m: m[1] + ("directmanipulation" if m[2].lower() == "directmanipulation" else "windows." + m[2].lower()) + m[3].lower(), text)
    text = QUEUE.sub(lambda m: f"namespace{m[1]}Windows{m[2]}{{{m[3]}namespace{m[4]}System{m[7]}{{{m[8]}}} }}", text)
    text = NEST.sub(r"namespace\1Windows\2", text)
    for rule, to in RULES:
        text = rule.sub(to, text)
    return text


def file_name(name):
    return re.sub(r"(?i)^microsoft\.(ui|graphics)\.", lambda m: "windows." + m[1].lower() + ".", name)


def test():
    for before, after in [
        ('#include <Microsoft.UI.Input.h>', '#include <windows.ui.input.h>'),
        ('#include "fwd/Microsoft.UI.Xaml.h"', '#include "fwd/windows.ui.xaml.h"'),
        ('#include <microsoft.directmanipulation.h>', '#include <directmanipulation.h>'),
        ('import "microsoft.UI.Dispatching.idl";', 'import "windows.ui.dispatching.idl";'),
        ('namespace Microsoft { namespace UI { namespace Dispatching {} } }', 'namespace Windows { namespace System {} }'),
        ('namespace Microsoft {\n namespace UI {\n  namespace Composition {', 'namespace Windows {\n namespace UI {\n  namespace Composition {'),
        ('namespace Microsoft { // one\n namespace UI {', 'namespace Windows { // one\n namespace UI {'),
        ('namespace Microsoft { namespace WRL { } }', 'namespace Microsoft { namespace WRL { } }'),
        ('::Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::IUIElement> a;', '::Microsoft::WRL::ComPtr<ABI::Windows::UI::Xaml::IUIElement> a;'),
        ('ABI::Microsoft::UI::Dispatching::IDispatcherQueue', 'ABI::Windows::System::IDispatcherQueue'),
        ('L"Microsoft.UI.Xaml.Controls.Button"', 'L"Windows.UI.Xaml.Controls.Button"'),
        ('Microsoft.UI.Dispatching.DispatcherQueue', 'Windows.System.DispatcherQueue'),
        ('Microsoft.UI.Input.PointerDeviceType a; ABI::Microsoft::UI::Input::PointerDeviceType b;', 'Windows.Devices.Input.PointerDeviceType a; ABI::Windows::Devices::Input::PointerDeviceType b;'),
        ('__x_ABI_CMicrosoft_CUI_CXaml_CIUIElement', '__x_ABI_CWindows_CUI_CXaml_CIUIElement'),
        ('RuntimeClass_Microsoft_UI_Xaml_Window', 'RuntimeClass_Windows_UI_Xaml_Window'),
        ('RuntimeClass_Microsoft_UI_Dispatching_DispatcherQueue', 'RuntimeClass_Windows_System_DispatcherQueue'),
        ('IID_Microsoft_UIx', 'IID_Microsoft_UIx'),
        ('Microsoft::Internal::FrameworkUdk', 'Microsoft::Internal::FrameworkUdk'),
    ]:
        got = renamed(before)
        assert got == after, f"{before!r}\n gave   {got!r}\n wanted {after!r}"
    assert file_name("Microsoft.UI.Xaml.idl") == "windows.ui.xaml.idl".replace("xaml", "Xaml") and file_name("XamlOM.WinUI.idl") == "XamlOM.WinUI.idl"
    fixes.test()
    print("PASS")


def main(source, target):
    files = changed = 0; met = set()
    for folder, _, names in os.walk(source):
        to = os.path.join(target, os.path.relpath(folder, source))
        os.makedirs(to, exist_ok=True)
        for name in names:
            data = open(os.path.join(folder, name), "rb").read()
            files += 1
            if name.lower().rsplit(".", 1)[-1] in TEXT and not data.startswith((b"\xff\xfe", b"\xfe\xff")):
                text = renamed(data.decode("latin-1"))
                for known in dict.fromkeys((name, file_name(name))):    # a fix may know the file by its new name
                    path = os.path.relpath(os.path.join(folder, known), source).replace("\\", "/"); text = fixes.fixed(path, text); met.add(path)
                new = text.encode("latin-1")
                changed += new != data
                data = new
            path = os.path.join(to, file_name(name))
            if not os.path.exists(path) or open(path, "rb").read() != data:
                open(path, "wb").write(data)
    gone = [f for f, *_ in fixes.FIXES if f != "*" and f not in met]
    assert not gone, gone
    print(files, "files,", changed, "with other names")


if __name__ == "__main__":
    test() if sys.argv[1:] == ["--test"] else main(*sys.argv[1:])
