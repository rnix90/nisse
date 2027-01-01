// SPDX-License-Identifier: MIT
// CompositionImplicitAnimationHelper.h: to hold the animations of an object back (N-927t). Not open; made for the calls of WinUI's core.
#pragma once
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.h>
#include <nisse_compositor.h>

class CompositionImplicitAnimationHelper {
public:
    HRESULT EnableImplicitAnimations(ABI::Windows::UI::Composition::ICompositionObject *object, BOOL on) noexcept { Microsoft::WRL::ComPtr<INisseCompositor> by; HRESULT hr = nisse::CompositorOf(object, &by); return FAILED(hr) ? hr : by->EnableImplicitAnimations(object, on); }
};
