// Copyright (c) Microsoft Corporation. All rights reserved.
// SPDX-License-Identifier: MIT
// ProgressBar.cpp: from WinUI 2, made to do what the ProgressBar of Windows itself does (N-927t; measured with tests/controls.cpp): its states, its parts and its numbers
#include "pch.h"
#include "common.h"
#include "ProgressBar.h"
#include "ProgressBarAutomationPeer.h"
#include "ProgressBar.properties.cpp"

ProgressBar::ProgressBar()
{
    SetDefaultStyleKey(this);
    SizeChanged({ this, &ProgressBar::OnSizeChanged });
    RegisterPropertyChangedCallback(winrt::RangeBase::ValueProperty(), { this, &ProgressBar::OnValuePropertyChanged });
    RegisterPropertyChangedCallback(winrt::RangeBase::MinimumProperty(), { this, &ProgressBar::OnRangePropertyChanged });
    RegisterPropertyChangedCallback(winrt::RangeBase::MaximumProperty(), { this, &ProgressBar::OnRangePropertyChanged });
    SetValue(s_TemplateSettingsProperty, winrt::make<::ProgressBarTemplateSettings>());
}

winrt::AutomationPeer ProgressBar::OnCreateAutomationPeer() { return winrt::make<ProgressBarAutomationPeer>(*this); }

void ProgressBar::OnApplyTemplate()
{
    winrt::IControlProtected controlProtected{ *this };
    m_root.set(winrt::VisualTreeHelper::GetChildrenCount(*this) ? winrt::VisualTreeHelper::GetChild(*this, 0).try_as<winrt::FrameworkElement>() : nullptr);
    m_indicator.set(GetTemplateChildT<winrt::FrameworkElement>(L"ProgressBarIndicator", controlProtected));
    UpdateLength(); UpdateStates();
}

// the length of the whole bar for one step of the value; an empty range counts as full. Padding is looked at only when something else changes, as on Windows.
double ProgressBar::UpdateLength()
{
    const auto padding = Padding(); const double range = Maximum() - Minimum(), all = std::max(0.0, ActualWidth() - padding.Left - padding.Right), step = std::abs(range) > DBL_EPSILON ? all / range : 0;
    if (auto &&indicator = m_indicator.get()) indicator.Width(step ? std::max(0.0, step * (Value() - Minimum())) : all);
    return step;
}

void ProgressBar::OnValuePropertyChanged(const winrt::DependencyObject &, const winrt::DependencyProperty &)
{
    const double now = Value(), before = std::exchange(m_value, now), step = UpdateLength();
    // the part that is new slides in: how far is told to the animation first. Nothing slides when the bar gets shorter.
    winrt::get_self<::ProgressBarTemplateSettings>(TemplateSettings())->IndicatorLengthDelta(now > before ? -(now - before) * step : 0.0);
    if (!IsIndeterminate() && !ShowError() && !ShowPaused()) { winrt::VisualStateManager::GoToState(*this, L"Updating", true); UpdateStates(); }
}

void ProgressBar::OnRangePropertyChanged(const winrt::DependencyObject &, const winrt::DependencyProperty &)
{
    winrt::get_self<::ProgressBarTemplateSettings>(TemplateSettings())->IndicatorLengthDelta(-Value() * UpdateLength());
}

void ProgressBar::OnSizeChanged(const winrt::IInspectable &, const winrt::IInspectable &)
{
    const auto settings = winrt::get_self<::ProgressBarTemplateSettings>(TemplateSettings()); const double width = ActualWidth();
    settings->EllipseDiameter(4); settings->EllipseOffset(4);
    settings->EllipseAnimationWellPosition(width / 3); settings->EllipseAnimationEndPosition(width * 2 / 3);
    settings->ContainerAnimationStartPosition(-34); settings->ContainerAnimationEndPosition(0.43522 * width - 34);
    settings->IndicatorLengthDelta(-Value() * UpdateLength());
    // an animation takes its numbers when it starts
    if (IsIndeterminate() && !ShowError() && !ShowPaused()) { winrt::VisualStateManager::GoToState(*this, L"Determinate", false); UpdateStates(); }
}

void ProgressBar::UpdateStates() { winrt::VisualStateManager::GoToState(*this, ShowError() ? L"Error" : ShowPaused() ? L"Paused" : IsIndeterminate() ? L"Indeterminate" : L"Determinate", true); }
