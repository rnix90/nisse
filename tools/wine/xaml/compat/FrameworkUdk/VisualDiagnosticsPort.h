// SPDX-License-Identifier: MIT
// VisualDiagnosticsPort.h: the door for Visual Studio; it stays shut (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
typedef HRESULT (CALLBACK *VisualDiagnosticsPort_Callback)(void *context, const void *message, int size);
inline HRESULT VisualDiagnosticsPort_Register(const WCHAR *, VisualDiagnosticsPort_Callback, void *) noexcept { return S_OK; }
inline void VisualDiagnosticsPort_Unregister() noexcept {}
