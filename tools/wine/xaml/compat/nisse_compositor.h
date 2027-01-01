// SPDX-License-Identifier: MIT
// nisse_compositor.h: the device that the toolkit draws and shows with, made of the public parts of Windows.UI.Composition (N-927t). Not open in WinUI; made for the calls of its core.
// Made in content/device.cpp. It runs on Windows as well, so that nisse's toolkit can be compared there.
#pragma once
#include <windows.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>

// who is told that something was changed and waits to be shown
struct INotifyCompositionDirty { virtual HRESULT NotifyCompositionDirty() = 0; };

namespace nisse {
// a compositor of this thread that answers as a device too: it commits by itself, makes surfaces, and knows how often the screen is drawn
HRESULT MakeDevice(IDCompositionDevice2 **device) noexcept;
// the picture as the compositor knows it; of none, one that gets its picture later
HRESULT WrapSurface(IDCompositionDevice2 *device, IDCompositionSurface *inner, ABI::Windows::UI::Composition::ICompositionSurface **surface) noexcept;
HRESULT SetWrappedSurface(ABI::Windows::UI::Composition::ICompositionSurface *surface, IDCompositionSurface *inner) noexcept;
HRESULT ResizeSurface(IDCompositionSurface *surface, UINT width, UINT height) noexcept;
// off: the object changes at once, without the animations it has for its changes; on: they are back
HRESULT EnableImplicitAnimations(ABI::Windows::UI::Composition::ICompositionObject *object, bool on) noexcept;
}
