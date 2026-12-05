// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// A drop-down on a page that scrolls (N-306h): the wheel scrolls the page and never changes the choice. Plasma's Breeze
// style adds a wheel handler of its own to every drop-down, which wheelEnabled does not govern, so it is switched off.
// For the same reason a key on a closed drop-down opens it instead of choosing: here a choice takes effect at once.
ComboBox {
    id: root
    wheelEnabled: false
    Keys.onPressed: function (event) {
        if (root.popup.visible)
            return
        const moves = [Qt.Key_Up, Qt.Key_Down, Qt.Key_Home, Qt.Key_End]
        const code = event.text.length === 1 ? event.text.charCodeAt(0) : 0
        const typed = code > 32 && code !== 127 && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))
        if (moves.indexOf(event.key) >= 0 || typed) {
            root.popup.open()
            event.accepted = true
        }
    }
    Component.onCompleted: {
        for (let i = 0; i < root.data.length; ++i) {
            if (String(root.data[i]).startsWith("QQuickWheelHandler"))
                root.data[i].enabled = false
        }
    }
}
