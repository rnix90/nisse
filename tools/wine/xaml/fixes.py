# SPDX-License-Identifier: GPL-2.0-or-later
# fixes.py: the few places in the open core of WinUI that only Microsoft's compiler takes, or that need what Windows.UI has under another shape (N-927t). rename.py applies them to its copy.
# Each entry: the file (or "*" for all), what is there, what comes in its place, how many times it must be found (None: any number). A count that is off stops the run: the source has changed.
import re

P = "dxaml/xcp/"
def friend(name, file, count=1): return (P + "dxaml/lib/" + file, "namespace DirectUI\n{\n", f"namespace DirectUI\n{{\n    class {name};\n", count)    # MSVC knows a class from "friend class X" on

FIXES = [
    # L#x is two tokens for everybody else
    ("*", re.compile(r'(?<![\w"#])L#(?=\w)'), 'L"" #', None),
    # a comma that comes out of a macro parts arguments again
    (P + "components/com/inc/ComMacros.h", "#define INTERFACE_ENTRY(CURRENT, i)             &__uuidof(i),", "#define INTERFACE_ENTRY(CURRENT, ...)           &__uuidof(__VA_ARGS__),", 2),
    # the key of a map is const, and the allocator has to say so
    (P + "components/dependencyLocator/inc/DependencyLocator.h", "typedef std::pair<GUID, std::", "typedef std::pair<const GUID, std::", 2),
    # a vector of a class needs the class
    (P + "core/inc/ObjectWriterStack.h", "class ObjectWriterFrame;\n", '#include "ObjectWriterFrame.h"\n', 1),
    friend("GroupItem", "ItemContainerGenerator_Partial.h"), friend("MenuFlyoutPresenter", "MenuFlyoutItemBase_Partial.h"), friend("Selector", "SelectorItem_Partial.h"), friend("MenuFlyout", "MenuFlyoutPresenter_Partial.h"),
    friend("ListBoxItem", "ListBox_Partial.h"), friend("ItemsControl", "GroupItem_Partial.h"),
    (P + "core/core/elements/Template.cpp", "Connector->Resolve<", "Connector->template Resolve<", 2),
    (P + "dxaml/lib/DatePicker_Partial.cpp", "spLanguages.AsOrNull<", "spLanguages.template AsOrNull<", 2),
    (P + "components/dependencyLocator/inc/ExternalDependency.h", "std::pair<wrl_wrappers::HString,", "std::pair<const wrl_wrappers::HString,", 1),
    (P + "components/animation/ConnectedAnimation.cpp", re.compile(r"(?<![\w:])max\(m_source"), "std::max(m_source", 4),
    (P + "components/dependencyLocator/inc/DependencyLocator.h", ", \\\n         __VA_ARGS__)", " __VA_OPT__(,) __VA_ARGS__)", 2),
    (P + "components/Telemetry/XamlTraceSession.cpp", "uniqueId = guidstr;", "uniqueId = reinterpret_cast<const wchar_t *>(guidstr);", 1),
    # islands have their own word for the state of a key
    (P + "plat/win/browserdesktop/PlatformServices.cpp", re.compile(r"\bwuc::CoreVirtualKeyStates"), "ixp::VirtualKeyStates", None),
    (P + "components/comptree/HWCompNodeWinRT.cpp", re.compile(r"(put_Size|put_Offset)\((roundedRectSizeSmaller|containerSize|size|offset)\)"), r"\1(NisseVector(\2))", None),
    (P + "components/comptree/HWCompNodeWinRT.cpp", "wfn_::float2{0.17f, 0.8f}, wfn_::float2{0.33f, 0.99f}", "{0.17f, 0.8f}, {0.33f, 0.99f}", 1),
    # the queue of Windows.System says the same under its public name
    (P + "dxaml/lib/WindowsXamlManager_Partial.h", "msy::IDispatcherQueue3", "msy::IDispatcherQueue", 1), (P + "dxaml/lib/WindowsXamlManager_Partial.cpp", "add_FrameworkShutdownStarting(", "add_ShutdownStarting(", 1),
    (P + "dxaml/lib/WindowsXamlManager_Partial.cpp", "remove_FrameworkShutdownStarting(", "remove_ShutdownStarting(", 1),
    # an island tells it as a typed event
    (P + "dxaml/lib/XamlIsland_Partial.cpp", "WRLHelper::MakeAgileCallback<wf::IEventHandler<ixp::ContentIsland *>>(\n            [wrThis](IInspectable *, ixp::IContentIsland * /* content */)", "WRLHelper::MakeAgileCallback<wf::ITypedEventHandler<ixp::ContentIsland *, IInspectable *>>(\n            [wrThis](ixp::IContentIsland * /* content */, IInspectable *)", 2),
    # the standard no longer lets a function bring its own memory
    (P + "components/dependencyLocator/inc/DependencyLocator.h", "(std::allocator_arg, Internal::raw_allocator<void>(),", "(", 2),
    # kept in files as 32 bits with a sign
    (P + "dxaml/lib/ListViewBase_Partial.h", "enum ElementType\n", "enum ElementType : INT32\n", 1), (P + "dxaml/lib/ListViewBase_Partial.h", "enum ListSerializationFormatVersions\n", "enum ListSerializationFormatVersions : INT32\n", 1),
    (P + "components/ExtMetadataProvider/XamlTypeInfoProvider.h", "#if _MSC_VER >= 1900", "#if 1", 1),
    (P + "win/shared/UIAWrapper.cpp", "ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading", "static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading)", 1),
    friend("LoadMoreItemsOperation", "ListViewBase_Partial.h"),
    # the numbers of the text attributes are fixed and public; their long names are not in any free header
    (P + "win/shared/UIAWindow.cpp", re.compile(r"UiaLookupId\(AutomationIdentifierType_TextAttribute, &Text_(\w+)_Attribute_GUID\)"), r"UIA_\1AttributeId", None),
    # Windows.UI.Input says the same with other words
    (P + "dxaml/lib/PointerPointTransform.h", "IFACEMETHOD(TryTransformBounds)(\n            wf::Rect inRect,\n            wf::Rect * outRect,\n            BOOLEAN * returnValue) override;",
     "IFACEMETHOD(TransformBounds)(\n            wf::Rect inRect,\n            wf::Rect * outRect) override;", 1),
    (P + "dxaml/lib/PointerPointTransform.cpp", "PointerPointTransform::TryTransformBounds(\n    wf::Rect inRect,\n    wf::Rect *pOutRect,\n    BOOLEAN *pReturnValue)\n{\n    HRESULT hr = S_OK;\n    *pReturnValue = FALSE;\n",
     "PointerPointTransform::TransformBounds(\n    wf::Rect inRect,\n    wf::Rect *pOutRect)\n{\n    HRESULT hr = S_OK;\n    BOOLEAN returned = FALSE, *pReturnValue = &returned;\n", 1),
]


def fixed(path, text, fixes=FIXES):
    path = path.replace("\\", "/"); crlf = "\r\n" in text; t = text.replace("\r\n", "\n") if crlf else text; before = t
    for file, old, new, count in fixes:
        if file != "*" and file != path: continue
        if isinstance(old, str): n = t.count(old); t = t.replace(old, new)
        else: t, n = old.subn(new, t)
        if count is not None and n != count: raise SystemExit(f"{path}: found {n} times, not {count}: {str(old)[:90]!r}")
    return text if t == before else t.replace("\n", "\r\n") if crlf else t


def test():
    some = [("*", FIXES[0][1], FIXES[0][2], None), ("a.h", "one", "two", 1)]
    assert fixed("b.h", "#define X(n) { L#n, a::n }\r\n", some) == '#define X(n) { L"" #n, a::n }\r\n'
    assert fixed("a.h", "one", some) == "two" and fixed("b.h", "one", some) == "one" and fixed("b.h", 'L"#n" ##n XL#n', some) == 'L"#n" ##n XL#n'
    try: fixed("a.h", "one one", some)
    except SystemExit: return
    raise AssertionError("a count that is off went through")
