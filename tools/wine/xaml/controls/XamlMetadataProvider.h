// SPDX-License-Identifier: MIT
// XamlMetadataProvider.h: what the toolkit asks the controls library about its types (N-927t). In place of the file of this name in WinUI, which offers itself to programs; here only the toolkit asks.
#pragma once
#include "XamlType.h"
struct XamlMetadataProvider : winrt::implements<XamlMetadataProvider, winrt::IXamlMetadataProvider>
{
    static void Initialize();
    static bool RegisterXamlType(PCWSTR name, std::function<winrt::IXamlType()> make);
    static winrt::IXamlType GetXamlType(wstring_view const &name);
    winrt::IXamlType GetXamlType(winrt::TypeName const &type) { return GetXamlType(wstring_view(type.Name)); }
    winrt::IXamlType GetXamlTypeByFullName(winrt::hstring const &name) { return GetXamlType(wstring_view(name)); }
    winrt::com_array<winrt::XmlnsDefinition> GetXmlnsDefinitions() { return {}; }
};
