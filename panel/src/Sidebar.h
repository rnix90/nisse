// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantAnimation>
#include <functional>

// The rules of the panel as a docked sidebar (N-415a). The sidebar is a layer-shell surface on the right screen edge, mapped before it
// slides in and unmapped once it has slid out; sliding it is a change of its margin: 0 is fully shown, minus its width is out of sight. This class owns
// WHEN it is open and how it slides; a function given to it does the real margin change (layer-shell in the app, a fake in the
// test), so the rules are tested without a compositor.
//
// Decided with Bert (2026-11-19): right edge; opened by the tray click (N-415b), a shortcut, a click on an approval notice and the
// pointer pushing against the right screen edge; STAYS OPEN until closed (losing focus does not close it); floats over windows.
// Changed 2026-12-21 (N-415c): opened by the pointer at the edge ONLY, it slides away when the pointer leaves it (see pointerLeft).
class Sidebar : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    // N-940: in the AI Native shell the panel is the third column, pinned: always out, and it reserves its width so the columns beside it shrink
    Q_PROPERTY(bool pinned READ isPinned NOTIFY pinnedChanged)
    // the Ask box holds text that was not sent: the panel the pointer opened stays (N-415c); bound from the QML
    Q_PROPERTY(bool typing READ isTyping WRITE setTyping)
public:
    using MarginSink = std::function<void(int margin)>;
    Sidebar(int width, MarginSink sink, QObject *parent = nullptr);

    bool isOpen() const { return m_open; }
    bool isTyping() const { return m_typing; }
    bool isPinned() const { return m_pinned; }
    // The width the layer surface reserves at the screen edge: its own width when pinned (windows and the other columns keep out of it), else 0 (it floats over them).
    int exclusiveZone() const { return m_pinned ? m_width : 0; }
    int margin() const { return m_margin; }
    int width() const { return m_width; }
    // The width the panel takes while pinned (the AI Native shell's third column is a third of the screen); 0 keeps its own width. Applied on the next pin.
    void setPinnedWidth(int width); // a third of the screen; at once when it is pinned
    void setAnimationMs(int ms) { m_animationMs = ms; }
    void setDwellMs(int ms) { m_dwellMs = ms; }
    void setLeaveMs(int ms) { m_leaveMs = ms; }

    // The desktop notice for an approval is held back only when the person can already see the panel: open and focused (N-205).
    bool isViewing(bool windowActive) const { return m_open && windowActive; }

public slots:
    void setPinned(bool pinned); // pinned: opens it if it is not out, and nothing closes it (hide, toggle, Escape, the pointer leaving) until it is unpinned; unpinned it stays out like one opened on purpose
    void show();      // open it AND take focus (a notice click, the tray, the shortcut); when already open it only asks for focus
    void reveal();    // open it without taking focus (the pointer at the edge must not steal what you are typing)
    void hide();
    void toggle();
    void edgeEntered();   // the pointer is against the screen edge: open after a short dwell
    void edgeLeft();
    // A sidebar the pointer opened at the edge slides away again when the pointer has left both the edge and the panel for a short time,
    // unless it is being used (N-415c, Bert 2026-12-21): text typed in the Ask box, or the keyboard focus a click inside it gave it (KWin
    // also hands the keyboard to a panel that merely appears under the pointer: that is not use). A click inside does not pin it. A panel opened any other way (tray, shortcut, notice, launcher) never slides away by itself, and opening an edge-opened one
    // on purpose makes it one of those.
    void pointerEntered(); // the pointer is over the panel
    void pointerLeft();
    void setTyping(bool typing);   // the Ask box holds text that was not sent
    void panelPressed();           // a mouse press inside the panel
    void setFocused(bool focused); // the panel has the keyboard
    void escapePressed(); // closes an open sidebar
    void focusLost();     // does nothing: it stays open until closed

signals:
    void openChanged();
    void pinnedChanged();
    void widthChanged(); // the layer surface must be resized (pinned and unpinned differ in width)
    void activateRequested(); // the window should take keyboard focus
    void mapRequested();      // the surface must be shown now (before the slide in)
    void unmapRequested();    // the slide out has finished: the surface can be hidden

private:
    void slideTo(int target);
    void applyWidth(int width);
    void settle();
    void setMargin(int m);
    void openNow(bool fromEdge);
    void updateAutoClose();

    int m_width;
    int m_baseWidth;
    int m_pinnedWidth = 0;
    MarginSink m_sink;
    bool m_open = false;
    bool m_pinned = false;
    int m_margin;
    int m_animationMs = 220;
    int m_dwellMs = 300;
    bool m_mapped = false;
    QVariantAnimation m_animation;
    QTimer m_dwell;
    QTimer m_leave;
    int m_leaveMs = 500;
    bool m_edgeOpened = false;
    bool m_onEdge = false;
    bool m_inPanel = false;
    bool m_typing = false;
    bool m_focused = false;
    bool m_clicked = false; // a press inside the panel gave it the keyboard: that, not the keyboard alone, is use (see panelPressed)
};
