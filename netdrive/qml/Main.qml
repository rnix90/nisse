// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// The Map Network Drive window (N-901q part 2).
ApplicationWindow {
    id: win
    width: 560
    height: 560
    visible: true
    title: "Map Network Drive"
    color: "#1b2330"

    MapDriveView {
        anchors.fill: parent
        store: mountStore
    }

    Component.onCompleted: mountStore.refresh()
}
