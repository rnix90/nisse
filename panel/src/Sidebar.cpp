// SPDX-License-Identifier: GPL-2.0-or-later
#include "Sidebar.h"

#include <QEasingCurve>
#include <QSignalBlocker>

Sidebar::Sidebar(int width, MarginSink sink, QObject *parent)
    : QObject(parent)
    , m_width(width)
    , m_baseWidth(width)
    , m_sink(std::move(sink))
    , m_margin(-width)
{
    m_animation.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { setMargin(v.toInt()); });
    connect(&m_animation, &QVariantAnimation::finished, this, [this] { settle(); });
    m_dwell.setSingleShot(true);
    connect(&m_dwell, &QTimer::timeout, this, [this] { openNow(true); });
    m_leave.setSingleShot(true);
    connect(&m_leave, &QTimer::timeout, this, [this] {
        // checked again: it may have been used or reached since the clock started
        if (m_open && m_edgeOpened && !m_onEdge && !m_inPanel && !m_typing && !(m_focused && m_clicked))
            hide();
    });
    if (m_sink)
        m_sink(m_margin); // start fully out of sight
}

void Sidebar::setMargin(int m)
{
    m_margin = m;
    if (m_sink)
        m_sink(m);
}

void Sidebar::settle()
{
    // a finished slide out of an open-then-closed sidebar: the surface is no longer needed
    if (!m_open && m_mapped && m_margin == -m_width) {
        m_mapped = false;
        emit unmapRequested();
    }
}

void Sidebar::slideTo(int target)
{
    m_animation.stop();
    if (m_animationMs <= 0 || m_margin == target) {
        setMargin(target);
        settle();
        return;
    }
    // Start from where the surface is now, so reversing halfway does not jump. Changing the start, end and duration of a stopped
    // animation makes QVariantAnimation emit values for the OLD progress on the NEW range (found by the unit test: -80 and -316
    // before the real start of -184, a visible flicker), so reconfigure with the signals blocked.
    m_animation.stop();
    {
        QSignalBlocker block(&m_animation);
        m_animation.setStartValue(m_margin);
        m_animation.setEndValue(target);
        m_animation.setDuration(m_animationMs);
    }
    m_animation.start();
}

void Sidebar::reveal()
{
    openNow(false);
}

void Sidebar::openNow(bool fromEdge)
{
    m_dwell.stop();
    if (m_open) {
        if (!fromEdge) {
            m_edgeOpened = false; // opened on purpose now: it stays
            m_leave.stop();
        }
        return;
    }
    m_open = true;
    m_edgeOpened = fromEdge;
    if (!m_mapped) {
        m_mapped = true;
        emit mapRequested(); // map first: KWin activates a layer surface when it is shown
    }
    slideTo(0);
    emit openChanged();
    updateAutoClose();
}

void Sidebar::show()
{
    reveal();
    emit activateRequested();
}

void Sidebar::applyWidth(int width)
{
    if (width == m_width)
        return;
    const bool hidden = m_margin == -m_width; // out of sight stays out of sight at the new width
    m_width = width;
    if (hidden)
        setMargin(-m_width);
    emit widthChanged();
}

void Sidebar::setPinnedWidth(int width)
{
    m_pinnedWidth = width;
    if (m_pinned && width > 0)
        applyWidth(width);
}

void Sidebar::setPinned(bool pinned)
{
    if (m_pinned == pinned)
        return;
    m_pinned = pinned;
    applyWidth(pinned && m_pinnedWidth > 0 ? m_pinnedWidth : m_baseWidth);
    if (pinned) {
        m_edgeOpened = false; // a pointer-opened one that is waiting to slide away is out to stay now
        m_leave.stop();
        reveal();
    }
    emit pinnedChanged();
}

void Sidebar::hide()
{
    if (m_pinned)
        return; // the third column does not go away
    m_dwell.stop();
    m_leave.stop();
    m_edgeOpened = false;
    // the surface is unmapped when it has slid out and no leave event comes for a pointer that was over it; the next open starts clean
    m_inPanel = false;
    m_focused = false;
    m_clicked = false;
    if (!m_open)
        return;
    m_open = false;
    slideTo(-m_width);
    emit openChanged();
}

void Sidebar::toggle()
{
    if (m_open)
        hide();
    else
        show();
}

void Sidebar::edgeEntered()
{
    m_onEdge = true;
    if (m_open) {
        updateAutoClose();
        return;
    }
    m_dwell.start(m_dwellMs);
}

void Sidebar::edgeLeft()
{
    m_onEdge = false;
    m_dwell.stop();
    updateAutoClose();
}

void Sidebar::pointerEntered()
{
    m_inPanel = true;
    updateAutoClose();
}

void Sidebar::pointerLeft()
{
    m_inPanel = false;
    updateAutoClose();
}

void Sidebar::setTyping(bool typing)
{
    m_typing = typing;
    updateAutoClose();
}

void Sidebar::panelPressed()
{
    m_clicked = true;
    updateAutoClose();
}

void Sidebar::setFocused(bool focused)
{
    m_focused = focused;
    if (!focused)
        m_clicked = false; // the next time it has the keyboard, it must be by a click again
    updateAutoClose();
}

// The clock for an edge-opened sidebar runs while the pointer is away from the edge and the panel and nothing is being typed or focused.
void Sidebar::updateAutoClose()
{
    const bool away = m_open && m_edgeOpened && !m_onEdge && !m_inPanel && !m_typing && !(m_focused && m_clicked);
    if (!away)
        m_leave.stop();
    else if (!m_leave.isActive())
        m_leave.start(m_leaveMs);
}

void Sidebar::escapePressed()
{
    hide();
}

void Sidebar::focusLost()
{
    // Losing focus never closes it by itself: Bert chose "stay open until closed" (2026-11-19). For an edge-opened one the pointer decides
    // (N-415c): it only stops counting as being used.
    setFocused(false);
}
