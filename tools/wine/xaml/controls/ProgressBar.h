// Copyright (c) Microsoft Corporation. All rights reserved.
// SPDX-License-Identifier: MIT
// ProgressBar.h: from WinUI 2, made to do what the ProgressBar of Windows itself does (N-927t; measured with tests/controls.cpp)
#pragma once
#include "ProgressBarTemplateSettings.h"
#include "ProgressBar.g.h"
#include "ProgressBar.properties.h"

class ProgressBar : public ReferenceTracker<ProgressBar, winrt::implementation::ProgressBarT>, public ProgressBarProperties
{
public:
    ProgressBar();
    winrt::AutomationPeer OnCreateAutomationPeer();
    void OnApplyTemplate();
    void OnIsIndeterminatePropertyChanged(const winrt::DependencyPropertyChangedEventArgs &) { UpdateStates(); }
    void OnShowErrorPropertyChanged(const winrt::DependencyPropertyChangedEventArgs &) { UpdateStates(); }
    void OnShowPausedPropertyChanged(const winrt::DependencyPropertyChangedEventArgs &) { UpdateStates(); }

private:
    void OnValuePropertyChanged(const winrt::DependencyObject &, const winrt::DependencyProperty &);
    void OnRangePropertyChanged(const winrt::DependencyObject &, const winrt::DependencyProperty &);
    void OnSizeChanged(const winrt::IInspectable &, const winrt::IInspectable &);
    double UpdateLength();
    void UpdateStates();

    double m_value{ 0 };
    tracker_ref<winrt::FrameworkElement> m_root{ this };
    tracker_ref<winrt::FrameworkElement> m_indicator{ this };
};
