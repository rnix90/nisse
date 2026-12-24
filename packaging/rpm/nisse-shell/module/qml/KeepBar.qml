// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Layouts

// The bar of "Change This" (N-940): while the AI works it says so; while the new version is live it asks Keep? with Yes and No and the seconds left (no answer undoes it);
// afterwards it says in words what happened when the old version came back.
Rectangle {
    id: root
    property var change
    // the sections whose changes this bar speaks for; empty means all. One controller serves the whole shell, and each column answers only for its own.
    property var sections: []
    readonly property bool shown: change && (sections.length === 0 || sections.indexOf(change.section) >= 0) && (change.state !== "idle" || change.message !== "")

    visible: shown
    color: Theme.surface2
    radius: 8
    implicitHeight: row.implicitHeight + Theme.gap

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Theme.gap / 2
        spacing: Theme.gap / 2
        Text {
            Layout.fillWidth: true
            text: !root.change ? "" : root.change.state === "working" ? "Working on your change." : root.change.state === "keep" ? "Keep this change? The old version returns in " + root.change.secondsLeft + " seconds." : root.change.message
            color: Theme.text
            font.pixelSize: Theme.bodySize
            wrapMode: Text.WordWrap
            Accessible.role: Accessible.StaticText
        }
        NisseButton {
            text: "Yes"
            primary: true
            visible: root.shown && root.change.state === "keep"
            onClicked: root.change.keep(true)
        }
        NisseButton {
            text: "No"
            visible: root.shown && root.change.state === "keep"
            onClicked: root.change.keep(false)
        }
        NisseButton {
            text: "Dismiss"
            visible: root.shown && root.change.state === "idle" && root.change.message !== ""
            onClicked: root.change.dismissMessage()
        }
    }
}
