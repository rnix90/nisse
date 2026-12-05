// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// A drop-down on a page that scrolls (N-306h): the wheel scrolls the page and never changes the choice. Plasma's Breeze
// style adds a wheel handler of its own to every drop-down, which wheelEnabled does not govern, so it is switched off.
ComboBox {
    id: root
    wheelEnabled: false
    Component.onCompleted: {
        for (let i = 0; i < root.data.length; ++i) {
            if (String(root.data[i]).startsWith("QQuickWheelHandler"))
                root.data[i].enabled = false
        }
    }
}
