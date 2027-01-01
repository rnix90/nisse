// SPDX-License-Identifier: MIT
// SelectionBehavior.h: how a finger drags the end of a selection (N-927t). Not open, but its one class is: the core has it in InputProcessor.cpp.
#pragma once
#include <windows.h>
class IHandleInputProcessor {
public:
    virtual HRESULT SetHimetricsPerPixel(float scale) = 0;
    virtual void SetGripperDisplayLocation(POINT anchor, POINT offset, unsigned int diameter) = 0;
    virtual HRESULT OnStartGripperDrag(POINT point, unsigned int lineHeight) = 0;
    virtual HRESULT OnGripperDrag(POINT point, unsigned int lineHeight, POINT *result) = 0;
    virtual HRESULT OnEndGripperDrag() = 0;
    virtual ~IHandleInputProcessor() {}
    static IHandleInputProcessor *s_CreateInstance();
};
