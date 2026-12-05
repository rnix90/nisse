// SPDX-FileCopyrightText: 2026 nisse
// SPDX-License-Identifier: GPL-2.0-or-later

// Scrolls `view`, a ScrollView, so that whatever has the keyboard focus is inside it (N-306h): Tab alone moves the focus,
// not the page. The pages of other modules use it by its relative path.
import QtQuick
import QtQuick.Window

Item {
    id: follower

    property Item view
    readonly property Item focused: Window.activeFocusItem

    onFocusedChanged: follow()

    function follow(): void {
        const flick = follower.view ? follower.view.contentItem as Flickable : null;
        if (!flick || !follower.focused) {
            return;
        }
        let at = follower.focused;
        while (at && at !== flick.contentItem) {
            at = at.parent;
        }
        if (!at) {
            return;
        }
        const margin = 8;
        const top = follower.focused.mapToItem(flick.contentItem, 0, 0).y;
        const bottom = top + follower.focused.height;
        if (top < flick.contentY + margin) {
            flick.contentY = Math.max(0, top - margin);
        } else if (bottom > flick.contentY + flick.height - margin) {
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, bottom + margin - flick.height));
        }
    }
}
