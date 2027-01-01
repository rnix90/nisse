// SPDX-License-Identifier: MIT
// directmanipulation.h: the engine's description, and what Microsoft's reference documents beyond it (N-927t). The numbers
// of the added interfaces are nisse's own: the toolkit asks only nisse's engine for them.
#pragma once
// who touches when nobody does: the keys, and the mouse
#define DIRECTMANIPULATION_KEYBOARDFOCUS 0xfffffffe
#define DIRECTMANIPULATION_MOUSEFOCUS 0xfffffffd
#include_next <directmanipulation.h>

typedef enum DIRECTMANIPULATION_DRAG_DROP_STATUS {
    DIRECTMANIPULATION_DRAG_DROP_READY = 0, DIRECTMANIPULATION_DRAG_DROP_PRESELECT = 1, DIRECTMANIPULATION_DRAG_DROP_SELECTING = 2,
    DIRECTMANIPULATION_DRAG_DROP_DRAGGING = 3, DIRECTMANIPULATION_DRAG_DROP_CANCELLED = 4, DIRECTMANIPULATION_DRAG_DROP_COMMITTED = 5
} DIRECTMANIPULATION_DRAG_DROP_STATUS;
typedef enum DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION {
    DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION_VERTICAL = 0x1, DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION_HORIZONTAL = 0x2,
    DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION_SELECT_ONLY = 0x10, DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION_SELECT_DRAG = 0x20,
    DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION_HOLD_DRAG = 0x40
} DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION;
DEFINE_ENUM_FLAG_OPERATORS(DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION)
typedef enum DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION {
    DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION_STOP = 0, DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION_FORWARD = 1, DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION_REVERSE = 2
} DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION;

MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a50") IDirectManipulationDragDropEventHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnDragDropStatusChange(IDirectManipulationViewport2 *viewport, DIRECTMANIPULATION_DRAG_DROP_STATUS current, DIRECTMANIPULATION_DRAG_DROP_STATUS previous) = 0;
};
__CRT_UUID_DECL(IDirectManipulationDragDropEventHandler, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x50)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a51") IDirectManipulationDragDropBehavior : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetConfiguration(DIRECTMANIPULATION_DRAG_DROP_CONFIGURATION configuration) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetStatus(DIRECTMANIPULATION_DRAG_DROP_STATUS *status) = 0;
};
__CRT_UUID_DECL(IDirectManipulationDragDropBehavior, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x51)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a52") IDirectManipulationAutoScrollBehavior : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetConfiguration(DIRECTMANIPULATION_MOTION_TYPES motion, DIRECTMANIPULATION_AUTOSCROLL_CONFIGURATION scroll) = 0;
};
__CRT_UUID_DECL(IDirectManipulationAutoScrollBehavior, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x52)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a53") IDirectManipulationManager3 : public IDirectManipulationManager2 {
    virtual HRESULT STDMETHODCALLTYPE GetService(REFCLSID what, REFIID iid, void **out) = 0;
};
__CRT_UUID_DECL(IDirectManipulationManager3, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x53)
MIDL_INTERFACE("6a5d2f0e-7f0c-4a55-9b42-2f3c1f6d9a54") IDirectManipulationDeferContactService : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE DeferContact(UINT32 pointer, UINT32 timeout) = 0;
    virtual HRESULT STDMETHODCALLTYPE CancelContact(UINT32 pointer) = 0;
    virtual HRESULT STDMETHODCALLTYPE CancelDeferral(UINT32 pointer) = 0;
};
__CRT_UUID_DECL(IDirectManipulationDeferContactService, 0x6a5d2f0e, 0x7f0c, 0x4a55, 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x54)
#ifndef CLSID_Microsoft_ParametricMotionBehavior
static const CLSID CLSID_Microsoft_ParametricMotionBehavior = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x58 } };
#endif
static const CLSID CLSID_Microsoft_AutoScrollBehavior = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x59 } };
static const CLSID CLSID_Microsoft_DragDropConfigurationBehavior = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x5a } };
static const CLSID CLSID_Microsoft_DeferContactService = { 0x6a5d2f0e, 0x7f0c, 0x4a55, { 0x9b, 0x42, 0x2f, 0x3c, 0x1f, 0x6d, 0x9a, 0x5b } };
