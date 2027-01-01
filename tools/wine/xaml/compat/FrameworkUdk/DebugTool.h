// SPDX-License-Identifier: MIT
// DebugTool.h: what Visual Studio sends through its door (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
namespace DebugTool {
static LPCWSTR g_wszInitializationData = L"XAML_DM_INITIALIZATIONDATA";
struct Msg_ConnectToVisualTree {
    WCHAR wszTAPDllName[MAX_PATH]; WCHAR wszInitializationData[MAX_PATH]; CLSID tapClsid;
    static const Msg_ConnectToVisualTree *SafeCast(const void *data, int size) noexcept { return size == sizeof(Msg_ConnectToVisualTree) ? static_cast<const Msg_ConnectToVisualTree *>(data) : nullptr; }
};
}
