// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls

// The Installed Programs window (N-925h).
ApplicationWindow {
    id: win
    width: 560
    height: 640
    visible: true
    title: "Installed Programs"
    color: "#1b2330"

    ProgramsView {
        anchors.fill: parent
        store: programStore
    }

    Component.onCompleted: programStore.refresh()
}
