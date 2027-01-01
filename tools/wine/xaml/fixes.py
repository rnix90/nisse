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
    friend("ItemsControl", "ItemCollection_Partial.h"), friend("ListViewBase", "incrementalloading.h"),
    (P + "components/xamlDiagnostics/inc/RuntimeObjectCache.h", "    class RuntimeApplication;\n", "    class RuntimeApplication;\n    class RuntimeElement;\n", 1),
    (P + "core/inc/rendertargetbitmapmgr.h", "class CRenderTargetBitmap;\n", "class CRenderTargetBitmap;\nclass HWWalk;\n", 1),
    (P + "core/text/RichTextServices/TextFormatter/TextCollapsingCharacters.cpp", "using namespace RichTextServices::Internal;\n", "", 1),
    # only the library of Microsoft's compiler has this
    (P + "common/stdlib.cpp", "    _Prhand _Raise_handler = 0;", "", 1),
    (P + "components/imaging/ImageCache.cpp", "GetBuffer(), m_State);", "GetBuffer(), static_cast<uint32_t>(m_State));", None),
    (P + "components/transforms/XamlLocalTransformBuilder.cpp", "normalize(rotationAxis)", "normalize(reinterpret_cast<const wfn_::float3 &>(rotationAxis))", 1),
    (P + "components/inputpane/FrameworkInputPaneOneCore.cpp", "ABI::Windows::UI::ViewManagement::IID_IInputPane", "__uuidof(ABI::Windows::UI::ViewManagement::IInputPane)", None),
    (P + "core/native/text/Controls/TextContextMenuCommandHandler.cpp", "wup::IID_IUICommandInvokedHandler", "__uuidof(wup::IUICommandInvokedHandler)", None),
    (P + "core/text/common/textrangeadapter.cpp", re.compile(r"SetEnum\(TextDecorationLineStyle_"), "SetEnum(UIAXcp::TextDecorationLineStyle_", 2),
    (P + "win/shared/UIAWindow.cpp", "= ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;", "= static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);", 1),
    # all classes in one file: what the words of the screen readers mean has to be known before UIAXcp has the same ones
    (P + "dxaml/lib/winrtgeneratedclasses/Aggregate.g.cpp", '#include "precomp.h"\n', '#include "precomp.h"\n#include <uiautomation.h>\n', 1),
    # a struct comes back by way of a pointer the caller gives, and mingw-w64's headers say so
    *[(P + "core/native/text/Controls/" + f, re.compile(r"virtual (D2D1_\w+) __stdcall (GetSize|GetPixelSize|GetPixelFormat|GetColor)\(\) const;"), r"virtual \1 *__stdcall \2(\1 *to) const { *to = \2(); return to; }\n    \1 __stdcall \2() const;", n)
      for f, n in (("HWRenderTarget.h", 3), ("HwTextBitmap.h", 3), ("HWSolidColorBrush.h", 1))],
    # Windows 11 24H2 can make keys of what a gamepad sends; Wine cannot, and the core says itself that a refusal is no error
    (P + "dxaml/lib/DXamlCoreLightup.cpp", re.compile(r"static_assert\(\n    WINDOWS_FOUNDATION_UNIVERSALAPICONTRACT_VERSION >= 0x130000,.*?\);\n", re.S), "", 1),
    (P + "dxaml/lib/DXamlCoreLightup.cpp", re.compile(r"(DirectUI::EnableGamepadKeyRouting\(\)\n)\{.*?\n\}", re.S), r"\1{\n    return S_OK;\n}", 1),
    # mingw-w64 has the newer factory already
    (P + "inc/platformsdk-uplevel/dwrite_colr_paint_tree.h", re.compile(r"enum DWRITE_PAINT_FEATURE_LEVEL : INT32;\n(.*?)\nDWRITE_BEGIN_INTERFACE\(IDWriteFactory8.*?\n\};\n", re.S), "", 1),
    (P + "inc/platformsdk-uplevel/dwrite_colr_paint_tree.h", "}; // interface ID2D1DeviceContext7", "}; // interface ID2D1DeviceContext7\n__CRT_UUID_DECL(ID2D1DeviceContext7, 0xec891cf7, 0x9b69, 0x4851, 0x9d, 0xef, 0x4e, 0x09, 0x15, 0x77, 0x1e, 0x62)", 1),
    # a queue on this thread comes from a function in Windows, and ends by itself while the thread goes on reading its messages
    (P + "dxaml/lib/DXamlCore.cpp", "dispatcherQueueControllerStatics->CreateOnCurrentThread(", "NisseQueueOnThisThread(", 1),
    (P + "dxaml/lib/FrameworkApplication_Partial.cpp", "dispatcherQueueControllerStatics->CreateOnCurrentThread(", "NisseQueueOnThisThread(", 1),
    (P + "dxaml/lib/FrameworkApplication_Partial.cpp", "msy::IDispatcherQueueController2>", "msy::IDispatcherQueueController>", 1),
    (P + "dxaml/lib/FrameworkApplication_Partial.cpp", "dispatcherQueueController2->ShutdownQueue()", "NisseShutDownQueue(dispatcherQueueController2.Get())", 1),
    # the numbers of the text attributes are fixed and public; their long names are not in any free header
    (P + "win/shared/UIAWindow.cpp", re.compile(r"UiaLookupId\(AutomationIdentifierType_TextAttribute, &Text_(\w+)_Attribute_GUID\)"), r"UIA_\1AttributeId", None),
    # tom.h has the same number
    (P + "core/native/text/Controls/TextBoxBase.cpp", re.compile(r"(?m)^constexpr IID IID_ITextDocument2 = .*?;[^\n]*\n", re.S), "", 1),
    # these are never there by themselves; Microsoft's linker does not ask, as the class has no table of its own
    (P + "dxaml/lib/ITimedTextSourcePresenter.h", re.compile(r"(IFACEMETHOD\(\w+\)\([^;]*\));"), r"\1 = 0;", 6),
    (P + "dxaml/lib/winrtgeneratedclasses/FrameworkApplication.g.h", re.compile(r"(virtual _Check_return_ HRESULT STDMETHODCALLTYPE (?:add|remove)_ResourceManagerRequested\([^;]*\));"), r"\1 = 0;", 2),
    # the startup code of mingw-w64 has done this already
    (P + "dxaml/dllsrv/winrt/dllentry.cpp", "            __security_init_cookie();\n", "", 1),
    (P + "dxaml/dllsrv/winrt/dllentry.cpp", 'extern "C" HRESULT WINAPI DllGetActivationFactory(', 'extern "C" HRESULT WINAPI NisseOtherFactory(HSTRING name, IActivationFactory** factory); // compat/content/colors.cpp\nextern "C" HRESULT WINAPI NisseControlsFactory(HSTRING name, IActivationFactory** factory); // compat/content/controls.cpp\nextern "C" HRESULT WINAPI DllGetActivationFactory(', 1),
    (P + "dxaml/dllsrv/winrt/dllentry.cpp", "    if (*factory == NULL)\n    {\n", "    if (*factory == NULL && (SUCCEEDED(NisseOtherFactory(hstrAcid, factory)) || SUCCEEDED(NisseControlsFactory(hstrAcid, factory)))) return S_OK;\n    if (*factory == NULL)\n    {\n", 1),
    # this build writes no traces
    (P + "dxaml/dllsrv/winrt/dllentry.cpp", "    EventRegisterMicrosoft_Windows_XAML_Diagnostics();\n", "", 1), (P + "dxaml/dllsrv/winrt/dllentry.cpp", "    EventUnregisterMicrosoft_Windows_XAML_Diagnostics();\n", "", 1),
    (P + "dxaml/dllsrv/winrt/dllentry.cpp", "&XamlFallbackLogging::FallbackTelemetryCallback", "nullptr", 1),
    # Windows.UI.Input says the same with other words
    (P + "dxaml/lib/PointerPointTransform.h", "IFACEMETHOD(TryTransformBounds)(\n            wf::Rect inRect,\n            wf::Rect * outRect,\n            BOOLEAN * returnValue) override;",
     "IFACEMETHOD(TransformBounds)(\n            wf::Rect inRect,\n            wf::Rect * outRect) override;", 1),
    (P + "dxaml/lib/PointerPointTransform.cpp", "PointerPointTransform::TryTransformBounds(\n    wf::Rect inRect,\n    wf::Rect *pOutRect,\n    BOOLEAN *pReturnValue)\n{\n    HRESULT hr = S_OK;\n    *pReturnValue = FALSE;\n",
     "PointerPointTransform::TransformBounds(\n    wf::Rect inRect,\n    wf::Rect *pOutRect)\n{\n    HRESULT hr = S_OK;\n    BOOLEAN returned = FALSE, *pReturnValue = &returned;\n", 1),
    # Windows has these in later versions of the interface, which a program need not have (forward.py)
    (P + "components/focus/FocusProperties/FocusProperties.cpp", "xaml::IUIElementOverrides>", "xaml::IUIElementOverrides7>", 2),
    (P + "components/metadata/MetadataAPI.cpp", "    IFC(spXamlType->get_BoxedType(&spBoxedType));\n", "    if (auto later = spXamlType.AsOrNull<xaml_markup::IXamlType2>())\n    {\n        IFC(later->get_BoxedType(&spBoxedType));\n    }\n", 1),
    (P + "core/core/elements/Template.cpp", "wrl::ComPtr<xaml_markup::IComponentConnector> connectorGetter;", "wrl::ComPtr<xaml_markup::IComponentConnector2> connectorGetter;", 1),
    (P + "dxaml/lib/XamlParserCallbacks.cpp", re.compile(r"IComponentConnector(> spComponentConnector = .*<xaml_markup::IComponentConnector)(>\(\);\n\n    if \(spComponentConnector\)\n    \{\n        ctl::ComPtr<xaml_markup::IComponentConnector> spReturn)"), r"IComponentConnector2\g<1>2\g<2>", 1),
    (P + "dxaml/lib/CommandBar_Partial.cpp", re.compile(r"IFC_RETURN\((\w+)->get_DynamicOverflowOrder\(&dynamicOverflowOrder\)\);"),
     r"dynamicOverflowOrder = 0;\n                if (auto later = \1.AsOrNull<xaml_controls::ICommandBarElement2>()) { IFC_RETURN(later->get_DynamicOverflowOrder(&dynamicOverflowOrder)); }", 5),
    (P + "dxaml/lib/XBFXamlTypeWrapper.h", "class XBFXamlTypeWrapper: public xaml_markup::IXamlType,", "class XBFXamlTypeWrapper: public xaml_markup::IXamlType, public xaml_markup::IXamlType2,", 1),
    (P + "dxaml/lib/XBFXamlTypeWrapper.h", "INTERFACE_ENTRY(XBFXamlTypeWrapper, xaml_markup::IXamlType)\n", "INTERFACE_ENTRY(XBFXamlTypeWrapper, xaml_markup::IXamlType)\n            INTERFACE_ENTRY(XBFXamlTypeWrapper, xaml_markup::IXamlType2)\n", 1),
    (P + "dxaml/lib/xbfxamltypewrapper.cpp", "        *ppObject = static_cast<xaml_markup::IXamlType*>(this);\n    }\n",
     "        *ppObject = static_cast<xaml_markup::IXamlType*>(this);\n    }\n    else if (InlineIsEqualGUID(riid, __uuidof(xaml_markup::IXamlType2)))\n    {\n        *ppObject = static_cast<xaml_markup::IXamlType2*>(this);\n    }\n", 1),
    (P + "dxaml/lib/xbfxamltypewrapper.cpp", "    IFC(m_pXamlType->get_BoxedType(&pInXamlType));\n    IFC(XBFXamlTypeWrapper::CreateXBFXamlTypeWrapper(pInXamlType, value));\n",
     "    *value = NULL;\n    if (auto later = ctl::ComPtr<xaml_markup::IXamlType>(m_pXamlType).AsOrNull<xaml_markup::IXamlType2>())\n    {\n        IFC(later->get_BoxedType(&pInXamlType));\n        if (pInXamlType) IFC(XBFXamlTypeWrapper::CreateXBFXamlTypeWrapper(pInXamlType, value));\n    }\n", 1),
    # the toolkit's texts, without what Microsoft's event tool writes
    (P + "dxaml/dllsrv/winrt/windows.ui.Xaml.Common.rc", re.compile(r"^1 (11|WEVT_TEMPLATE) .*\n", re.M), "", 2),
    (P + "dxaml/dllsrv/winrt/windows.ui.Xaml.Common.rc", "#include <WinUIrc.ver>\n", "#include <windows.h>\n", 1),
    # asking for the maker of something that cannot be made is no reason to end the program
    (P + "components/UIBridgeFocus/NavigationFocusEventArgs.cpp", "        IFCFAILFAST(E_NOTIMPL);\n", "", 2),
    # in Windows the toolkit gives the thread its queue
    (P + "dxaml/lib/WindowsXamlManager_Partial.cpp", "    IFC_RETURN(dispatcherQueueStatics->GetForCurrentThread(&m_dispatcherQueue));\n    if (!m_dispatcherQueue)\n    {\n",
     "    IFC_RETURN(dispatcherQueueStatics->GetForCurrentThread(&m_dispatcherQueue));\n    if (!m_dispatcherQueue)\n    {\n        static thread_local wrl::ComPtr<ABI::Windows::System::IDispatcherQueueController> ours;    // until the thread ends\n"
     "        IFC_RETURN(NisseQueueOnThisThread(ours.ReleaseAndGetAddressOf()));\n        IFC_RETURN(dispatcherQueueStatics->GetForCurrentThread(&m_dispatcherQueue));\n    }\n    if (!m_dispatcherQueue)\n    {\n", 1),
    # in Windows a desktop program's thread gets a CoreWindow with the toolkit, and its controls hand out that window's dispatcher
    (P + "dxaml/lib/DXamlCore.cpp", "    IFC(RegisterVisualDiagnosticsPort());\n\n    m_state = DXamlCore::Initialized;\n",
     "    IFC(RegisterVisualDiagnosticsPort());\n\n    if (wrl::ComPtr<IInspectable> window; SUCCEEDED(NisseWindowOfThread(window.GetAddressOf())))\n    {\n"
     "        wrl::ComPtr<wuc::ICoreWindow> coreWindow;\n        IFC(window.As(&coreWindow));\n        ReleaseInterface(m_pDispatcher);\n"
     "        IFC(coreWindow->get_Dispatcher(&m_pDispatcher));\n    }\n\n    m_state = DXamlCore::Initialized;\n", 1),
    (P + "dxaml/lib/DXamlCore.cpp", "    ReleaseInterface(m_pControl);\n\n    RemoveAutoHideScrollBarsChangedHandler();\n",
     "    ReleaseInterface(m_pControl);\n    ReleaseInterface(m_pDispatcher);\n\n    RemoveAutoHideScrollBarsChangedHandler();\n", 1),
    # nisse's own islands and input are in the toolkit itself (compat/content)
    *[(P + f, re.compile(r"inputModule\.reset\(LoadLibraryExWAbs\(L\"Windows\.UI\.Input\.dll\".*?\);\n", re.S), "", 1) for f in ("core/core/elements/SwapChainPanel.cpp", "dxaml/lib/InputSiteAdapter.cpp")],
    *[(P + f, re.compile(r"ASSERT\(inputModule != nullptr.*?\);\n", re.S), "", 1) for f in ("core/core/elements/SwapChainPanel.cpp", "dxaml/lib/InputSiteAdapter.cpp")],
    *[(P + f, '(PFN_GetActivationFactory)GetProcAddress(inputModule.get(), "DllGetActivationFactory")', "&NisseSeamFactory", 1) for f in ("core/core/elements/SwapChainPanel.cpp", "dxaml/lib/InputSiteAdapter.cpp")],
    # Windows' toolkit lets a program without the newer kind of window number in by these two interfaces; WinUI has them no more
    (P + "dxaml/lib/DesktopWindowXamlSource_Partial.h", "#include \"XamlIsland_Partial.h\"\n", "#include \"XamlIsland_Partial.h\"\n#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>\n", 1),
    (P + "dxaml/lib/DesktopWindowXamlSource_Partial.h", "        bool m_bClosed = false;\n        bool m_initializedCalled = false;\n", """        struct Native final : IDesktopWindowXamlSourceNative2
        {
            DesktopWindowXamlSource* m_owner;
            explicit Native(DesktopWindowXamlSource* owner) : m_owner(owner) {}
            STDMETHOD(QueryInterface)(REFIID iid, void** out) override { return ctl::iinspectable_cast(m_owner)->QueryInterface(iid, out); }
            STDMETHOD_(ULONG, AddRef)() override { return ctl::iinspectable_cast(m_owner)->AddRef(); }
            STDMETHOD_(ULONG, Release)() override { return ctl::iinspectable_cast(m_owner)->Release(); }
            STDMETHOD(AttachToWindow)(HWND parent) override { return ::IsWindow(parent) ? m_owner->AttachToWindow(parent) : E_INVALIDARG; }
            STDMETHOD(get_WindowHandle)(HWND* window) override { *window = m_owner->GetChildHwnd(); return S_OK; }
            STDMETHOD(PreTranslateMessage)(const MSG* message, WINBOOL* result) override { *result = NisseSeesFirst(message); return S_OK; }
        } m_native{this};
        bool m_bClosed = false;
        bool m_initializedCalled = false;
""", 1),
    (P + "dxaml/lib/DesktopWindowXamlSource_Partial.cpp", "    return __super::QueryInterfaceImpl(iid, ppObject);\n", "    if (iid != __uuidof(IDesktopWindowXamlSourceNative) && iid != __uuidof(IDesktopWindowXamlSourceNative2)) return __super::QueryInterfaceImpl(iid, ppObject);\n    *ppObject = static_cast<IDesktopWindowXamlSourceNative2*>(&m_native);\n    AddRefOuter();\n    return S_OK;\n", 1),
    # DirectManipulation (panning by touch) is the engine's; one that cannot do what the core needs is a Windows without it, which the core knows how to live with
    (P + "plat/win/browserdesktop/xcpwin.cpp", '        HMODULE hmodDManip = LoadLibraryExWAbs(L"Microsoft.DirectManipulation.dll", nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);\n        IFCW32_RETURN(hmodDManip);\n', "        HMODULE hmodDManip = nullptr;\n", 1),
    (P + "plat/win/browserdesktop/xcpwin.cpp", "        IDirectManipulationManager *pDMManager = NULL;\n", "        IDirectManipulationManager3 *pDMManager = NULL;\n", 1),
    (P + "plat/win/browserdesktop/xcpwin.cpp", "IFCFAILFAST(DirectManipulationHelper::GetDirectManipulationManagerFactory(hmodDManip, &directManipulationFactory));", "(void)DirectManipulationHelper::GetDirectManipulationManagerFactory(hmodDManip, &directManipulationFactory);", 1),
    (P + "plat/win/browserdesktop/xcpwin.cpp", "if (FAILED(directManipulationFactory->CreateInstance(nullptr, IID_PPV_ARGS(&pDMManager))))", "if (!directManipulationFactory || FAILED(directManipulationFactory->CreateInstance(nullptr, IID_PPV_ARGS(&pDMManager))))", 1),
    (P + "plat/win/browserdesktop/DirectManipulationService.cpp", 'LoadLibraryExWAbs(L"Microsoft.DirectManipulation.dll", nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);\n    ASSERT(hmodDManip != nullptr);', "nullptr;", 1),
    (P + "core/input/DirectManipulationServiceSharedState.cpp", 'LoadLibraryExWAbs(L"Microsoft.DirectManipulation.dll", nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);\n        IFCW32_RETURN(hmodDManip != nullptr);', "nullptr;", 1),
    # the controls that are in a library of their own: what the core does not know of a type it asks there
    (P + "components/ExtMetadataProvider/XamlLibMetadataProvider.cpp", "XAML_ABI_NAMESPACE_BEGIN namespace", 'extern "C" HRESULT WINAPI NisseControlsType(HSTRING name, ABI::Windows::UI::Xaml::Markup::IXamlType** type); // compat/content/controls.cpp\n\nXAML_ABI_NAMESPACE_BEGIN namespace', 1),
    (P + "components/ExtMetadataProvider/XamlLibMetadataProvider.cpp", "        *value = xamlType.Detach();\n\n        return S_OK;\n", "        if (!xamlType) IFC_RETURN(NisseControlsType(fullName, &xamlType));\n        *value = xamlType.Detach();\n\n        return S_OK;\n", 1),
    # a page that cannot be read says so to whoever watches the program (Windows gives the same words to RoOriginateError): the page, and what is wrong with it
    (P + "dxaml/lib/XamlReader.cpp", "    if (FAILED(hr))\n    {\n", "    if (FAILED(hr))\n    {\n        NisseReportPage(pszStrXaml);\n", 2),
    (P + "dxaml/lib/XamlReader.cpp", "using namespace DirectUI;\n", "using namespace DirectUI;\nextern \"C\" void NisseReportPage(const WCHAR* page); // compat/rest.cpp\n", 1),
    (P + "core/error/ErrorService.cpp", "    IFC_RETURN(AddError(hrToOriginate, pParserError));\n", "    { xstring_ptr words; WCHAR line[600]; (void)pParserError->GetErrorMessage(&words); swprintf_s(line, 600, L\"XAML, line %u, character %u: error %u %ls (%ls %ls)\", uLineNumber, uCharPosition, iErrorCode, words.GetBuffer(), strXmlElement.GetBuffer(), strXmlAttribute.GetBuffer()); OutputDebugStringW(line); }\n    IFC_RETURN(AddError(hrToOriginate, pParserError));\n", 1),
    # in Windows the program places the island and shows it; until then it is hidden and has no size, and no dialog tabs into it by itself
    (P + "dxaml/lib/DesktopWindowXamlSource_Partial.cpp", re.compile(r"    // Show and resize the bridge to fill the main window\.\n    RECT rcClient;.*?\n    }\n.*?\n    }\n", re.S), "", 1),
    (P + "dxaml/lib/DesktopWindowXamlSource_Partial.cpp", "\n    InstallBridgeDialogSupport();\n", "\n", 1),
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
