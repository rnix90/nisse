// SPDX-License-Identifier: GPL-2.0-or-later
// The three columns (N-940). This is the frame: the content of each column arrives with the tasks that follow it in the plan.
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid

ContainmentItem {
    id: root

    Rectangle {
        anchors.fill: parent
        color: "#1b2330"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: "#222c3b"
                Text { x: 12; y: 10; text: "Applications"; color: "#f6f2e9"; font.pixelSize: 18 }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#222c3b"
                Text { x: 12; y: 10; text: "Actions"; color: "#f6f2e9"; font.pixelSize: 18 }
            }
            Rectangle {
                Layout.preferredWidth: 420
                Layout.fillHeight: true
                color: "#222c3b"
                Text { x: 12; y: 10; text: "Activations"; color: "#f6f2e9"; font.pixelSize: 18 }
            }
        }
    }
}
